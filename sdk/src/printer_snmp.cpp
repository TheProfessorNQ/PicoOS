#include <calc/printer_snmp.hpp>
#include <algorithm>
#include <limits>

namespace calc::print::snmp {
namespace {
using Bytes = std::span<const std::uint8_t>;
bool field(Bytes& bytes, std::uint8_t expected, Bytes& value) {
    if (bytes.size() < 2 || bytes[0] != expected) return false;
    std::size_t header = 2, length = bytes[1];
    if (length >= 128) {
        const std::size_t count = length & 127U;
        if (count == 0 || count > 2 || bytes.size() < 2 + count) return false;
        length = 0;
        for (std::size_t i = 0; i < count; ++i) length = length * 256 + bytes[header++];
    }
    if (length > bytes.size() - header) return false;
    value = bytes.subspan(header, length);
    bytes = bytes.subspan(header + length);
    return true;
}
bool integer(Bytes& bytes, std::uint32_t& value) {
    Bytes data;
    if (!field(bytes, 2, data) || data.empty() || data.size() > 5 || (data[0] & 128U)) return false;
    value = 0;
    for (const auto byte : data) {
        if (value > (std::numeric_limits<std::uint32_t>::max() - byte) / 256U) return false;
        value = value * 256U + byte;
    }
    return true;
}
bool decode_oid(Bytes bytes, Oid& oid) {
    if (bytes.empty() || bytes.front() != 43) return false; // This MIB is under 1.3.
    oid = {{1,3},2};
    std::uint32_t arc = 0;
    bool continued = false;
    for (const auto byte : bytes.subspan(1)) {
        if ((!continued && byte == 128) || arc >
            (std::numeric_limits<std::uint32_t>::max() - (byte & 127U)) / 128U) return false;
        arc = arc * 128U + (byte & 127U);
        continued = (byte & 128U) != 0;
        if (!continued) {
            if (oid.size == oid.arcs.size()) return false;
            oid.arcs[oid.size++] = arc; arc = 0;
        }
    }
    return !continued;
}
bool inside(const Oid& oid) {
    return oid.size >= family_root.size && oid.size <= oid.arcs.size() &&
        std::equal(family_root.arcs.begin(), family_root.arcs.begin() + family_root.size,
                   oid.arcs.begin());
}
}

bool build_next(std::uint32_t id, const Oid& after,
                std::span<std::uint8_t> out, std::size_t& size) {
    size = 0;
    if (id == 0 || id > 0x7fffffffU || !inside(after) || out.size() < 128) return false;
    const auto begin = [&](std::uint8_t tag) {
        out[size++] = tag; out[size++] = 0; return size - 1;
    };
    const auto end = [&](std::size_t marker) { out[marker] = static_cast<std::uint8_t>(size - marker - 1); };
    const auto number = [&](std::uint32_t value) {
        const auto mark = begin(2);
        int shift = 24;
        while (shift > 0 && ((value >> shift) & 255U) == 0) shift -= 8;
        if (((value >> shift) & 128U) != 0) out[size++] = 0;
        for (; shift >= 0; shift -= 8) out[size++] = static_cast<std::uint8_t>(value >> shift);
        end(mark);
    };
    const auto message = begin(0x30); number(0);
    const auto community = begin(4);
    for (const char c : std::string_view("public")) out[size++] = static_cast<std::uint8_t>(c);
    end(community);
    const auto pdu = begin(0xa1); number(id); number(0); number(0);
    const auto list = begin(0x30), binding = begin(0x30), oid = begin(6);
    out[size++] = 43;
    for (std::size_t i = 2; i < after.size; ++i) {
        const std::uint32_t arc = after.arcs[i];
        int shift = 28;
        while (shift > 0 && (arc >> shift) == 0) shift -= 7;
        for (; shift >= 0; shift -= 7)
            out[size++] = static_cast<std::uint8_t>(((arc >> shift) & 127U) | (shift ? 128U : 0U));
    }
    end(oid); out[size++] = 5; out[size++] = 0;
    end(binding); end(list); end(pdu); end(message);
    return true;
}

Result parse_next(Bytes packet, std::uint32_t id, const Oid& after, Entry& entry) {
    entry = {};
    if (packet.size() > maximum_packet || id == 0 || !inside(after)) return Result::invalid;
    Bytes message, community, pdu, list, binding, encoded_oid;
    std::uint32_t version{}, response_id{}, error{}, error_index{};
    if (!field(packet, 0x30, message) || !packet.empty() ||
        !integer(message, version) || version != 0 || !field(message, 4, community) ||
        std::string_view(reinterpret_cast<const char*>(community.data()), community.size()) != "public" ||
        !field(message, 0xa2, pdu) || !message.empty() || !integer(pdu, response_id) || response_id != id ||
        !integer(pdu, error) || !integer(pdu, error_index)) return Result::invalid;
    if (error != 0) return Result::printer_error;
    if (error_index != 0 || !field(pdu, 0x30, list) || !pdu.empty() ||
        !field(list, 0x30, binding) || !list.empty() || !field(binding, 6, encoded_oid)) return Result::invalid;
    Entry candidate;
    if (!decode_oid(encoded_oid, candidate.oid) ||
        !std::lexicographical_compare(after.arcs.begin(), after.arcs.begin() + after.size,
                                      candidate.oid.arcs.begin(), candidate.oid.arcs.begin() + candidate.oid.size))
        return Result::invalid;
    if (!inside(candidate.oid)) return Result::end;
    // The Printer-MIB index is hrDeviceIndex + prtInterpreterIndex.
    if (candidate.oid.size != family_root.size + 2 ||
        !integer(binding, candidate.family) || !binding.empty()) return Result::invalid;
    entry = candidate;
    return Result::entry;
}

std::uint32_t language_bits(std::uint32_t family) {
    switch (family) {
        case 6: case 78: case 79: return language_bit(Language::postscript);
        // The resident writer emits PDF 1.4, so PDF 1.3 / PDF-is alone is
        // insufficient evidence. Generic PDF follows existing IPP policy.
        case 54: case 74: case 75: case 76: case 77:
            return language_bit(Language::pdf);
        case 82: return language_bit(Language::pcl5e);
        case 30: case 51: return language_bit(Language::plain_text);
        // Generic PCL(3) does not establish PCL5e; PCL XL is a different format.
        default: return 0;
    }
}
} // namespace calc::print::snmp
