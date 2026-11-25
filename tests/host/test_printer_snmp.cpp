#include <calc/printer_snmp.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}
std::vector<std::uint8_t> fixture() {
    // Actual read-only Brother Printer-MIB response: request 2, interpreter 2,
    // langPS(6). No credentials or device-specific identity in this packet.
    constexpr std::string_view hex = "302B02010004067075626C6963A21E02010202010002010030133011060C2B060102012B0F0101020102020106";
    const auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'A' + 10; };
    std::vector<std::uint8_t> bytes;
    for (std::size_t i = 0; i < hex.size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(nibble(hex[i]) * 16 + nibble(hex[i+1])));
    return bytes;
}
}
int main() {
    namespace snmp = calc::print::snmp;
    using Result = snmp::Result;
    snmp::Entry entry;
    const auto good = fixture();
    require(snmp::parse_next(good, 2, snmp::family_root, entry) == Result::entry && entry.family == 6,
            "actual Brother response establishes PostScript");
    const auto previous = entry.oid;
    require(snmp::parse_next(good, 2, previous, entry) == Result::invalid,
            "repeated cursor cannot loop forever");
    for (std::size_t length = 0; length < good.size(); ++length) {
        entry.family = 999;
        require(snmp::parse_next(std::span(good).first(length), 2, snmp::family_root, entry) == Result::invalid &&
                entry.family == 0, "all truncations rejected without stale capabilities");
    }
    require(snmp::parse_next(good, 3, snmp::family_root, entry) == Result::invalid,
            "different request ID rejected");
    for (const std::size_t index : std::array<std::size_t,6>{0, 4, 7, 13, 28, 42}) {
        auto corrupt = good; corrupt[index] ^= 0x40;
        require(snmp::parse_next(corrupt, 2, snmp::family_root, entry) == Result::invalid,
                "wrong envelope/version/community/PDU/OID/value type rejected");
    }
    auto bytes = good; bytes[20] = 2;
    require(snmp::parse_next(bytes, 2, snmp::family_root, entry) == Result::printer_error, "SNMP error is not evidence");
    bytes = good; bytes[39] = 3;
    require(snmp::parse_next(bytes, 2, previous, entry) == Result::end, "walk stops at next column");
    bytes = good; bytes[41] = 1;
    require(snmp::parse_next(bytes, 2, previous, entry) == Result::invalid, "backward cursor rejected");
    bytes = good; bytes[41] = 128;
    require(snmp::parse_next(bytes, 2, snmp::family_root, entry) == Result::invalid, "unfinished OID arc rejected");
    bytes = good; bytes.push_back(0);
    require(snmp::parse_next(bytes, 2, snmp::family_root, entry) == Result::invalid, "trailing packet data rejected");
    bytes = good; bytes[1] = 128;
    require(snmp::parse_next(bytes, 2, snmp::family_root, entry) == Result::invalid, "indefinite BER length rejected");
    bytes = good; bytes.insert(bytes.begin()+1, 0x81);
    require(snmp::parse_next(bytes, 2, snmp::family_root, entry) == Result::entry, "bounded long-form BER length accepted");
    bytes = good; bytes.resize(snmp::maximum_packet+1);
    require(snmp::parse_next(bytes, 2, snmp::family_root, entry) == Result::invalid, "oversized packet rejected");
    require(snmp::language_bits(6) == calc::print::language_bit(calc::print::Language::postscript), "PS mapping");
    require(snmp::language_bits(3) == 0 && snmp::language_bits(47) == 0 && snmp::language_bits(1) == 0,
            "generic PCL, PCL XL and unknown do not imply PCL5e");
    require(snmp::language_bits(54) == calc::print::language_bit(calc::print::Language::pdf), "PDF mapping");
    require(snmp::language_bits(72) == 0 && snmp::language_bits(73) == 0,
            "PDF-is and PDF1.3 alone do not qualify the resident PDF1.4 output");
    require(snmp::language_bits(82) == calc::print::language_bit(calc::print::Language::pcl5e), "explicit PCL5e mapping");
    std::array<std::uint8_t,128> output{};
    std::size_t length = 999;
    require(snmp::build_next(2, snmp::family_root, output, length) && output[13] == 0xa1 &&
            output[17] == 2 && output[length-2] == 5 && output[length-1] == 0 && output[1] == length-2,
            "read-only GETNEXT request has matching ID and definite bounded lengths");
    require(!snmp::build_next(0, snmp::family_root, output, length) && length == 0, "zero request ID rejected");
    require(!snmp::build_next(2, snmp::family_root, std::span(output).first(16), length), "short output rejected");
    auto outside = snmp::family_root; outside.arcs[10] = 3;
    require(!snmp::build_next(2, outside, output, length), "only interpreter family subtree allowed");
    auto maximum = snmp::family_root;
    maximum.size = maximum.arcs.size();
    for (std::size_t i = snmp::family_root.size; i < maximum.size; ++i) maximum.arcs[i] = 0xffffffffU;
    require(snmp::build_next(0x7fffffffU, maximum, output, length) && length < 128,
            "largest allowed cursor and ID fit bounded request");
    std::cout << "Read-only Printer-MIB codec checks passed\n";
}
