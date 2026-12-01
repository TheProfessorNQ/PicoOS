#include <calc/mdns.hpp>

#include <algorithm>

namespace calc::mdns {
namespace {

std::uint16_t read_u16(const std::span<const std::uint8_t> packet,
                       const std::size_t offset) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(packet[offset]) << 8U |
        static_cast<std::uint16_t>(packet[offset + 1U]));
}

std::uint32_t read_u32(const std::span<const std::uint8_t> packet,
                       const std::size_t offset) {
    return static_cast<std::uint32_t>(packet[offset]) << 24U |
           static_cast<std::uint32_t>(packet[offset + 1U]) << 16U |
           static_cast<std::uint32_t>(packet[offset + 2U]) << 8U |
           static_cast<std::uint32_t>(packet[offset + 3U]);
}

bool decode_name(const std::span<const std::uint8_t> packet, std::size_t& offset,
                 std::array<char, maximum_name_bytes + 1U>& output) {
    output.fill('\0');
    if (offset >= packet.size()) return false;
    std::size_t cursor = offset;
    std::size_t output_size{};
    std::size_t pointer_hops{};
    bool jumped{};
    for (;;) {
        if (cursor >= packet.size()) return false;
        const std::uint8_t length = packet[cursor];
        if ((length & 0xc0U) == 0xc0U) {
            if (cursor + 1U >= packet.size() || ++pointer_hops > 32U) return false;
            const std::size_t pointer =
                static_cast<std::size_t>(length & 0x3fU) << 8U | packet[cursor + 1U];
            if (pointer >= packet.size()) return false;
            if (!jumped) offset = cursor + 2U;
            cursor = pointer;
            jumped = true;
            continue;
        }
        if ((length & 0xc0U) != 0U) return false;
        ++cursor;
        if (length == 0U) {
            if (!jumped) offset = cursor;
            return true;
        }
        if (length > 63U || cursor + length > packet.size()) return false;
        if (output_size != 0U) {
            if (output_size == maximum_name_bytes) return false;
            output[output_size++] = '.';
        }
        if (output_size + length > maximum_name_bytes) return false;
        for (std::size_t index = 0U; index < length; ++index) {
            const std::uint8_t character = packet[cursor + index];
            if (character == 0U || character < 0x20U || character == 0x7fU)
                return false;
            output[output_size++] = static_cast<char>(character);
        }
        cursor += length;
        if (!jumped) offset = cursor;
    }
}

bool skip_question(const std::span<const std::uint8_t> packet, std::size_t& offset) {
    std::array<char, maximum_name_bytes + 1U> ignored{};
    if (!decode_name(packet, offset, ignored) || offset + 4U > packet.size()) return false;
    offset += 4U;
    return true;
}

bool same_record(const Record& left, const Record& right) {
    if (left.type != right.type || !equal_name(left.owner_text(), right.owner_text()))
        return false;
    switch (left.type) {
        case RecordType::address_v4: return left.address == right.address;
        case RecordType::pointer: return equal_name(left.target_text(), right.target_text());
        case RecordType::service:
            return left.port == right.port &&
                   equal_name(left.target_text(), right.target_text());
        case RecordType::text:
            return left.text_size == right.text_size &&
                   std::equal(left.text.begin(), left.text.begin() +
                              static_cast<std::ptrdiff_t>(left.text_size),
                              right.text.begin());
    }
    return false;
}

char ascii_lower(const char value) {
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value - 'A' + 'a') : value;
}

}  // namespace

std::string_view Record::owner_text() const {
    const auto end = std::find(owner.begin(), owner.end(), '\0');
    return {owner.data(), static_cast<std::size_t>(end - owner.begin())};
}

std::string_view Record::target_text() const {
    const auto end = std::find(target.begin(), target.end(), '\0');
    return {target.data(), static_cast<std::size_t>(end - target.begin())};
}

void RecordSet::clear() {
    records_ = {};
    count_ = 0U;
}

const Record* RecordSet::record(const std::size_t index) const {
    return index < count_ ? &records_[index] : nullptr;
}

DecodeError RecordSet::append(const Record& value) {
    for (std::size_t index = 0U; index < count_; ++index)
        if (same_record(records_[index], value)) return DecodeError::none;
    if (count_ == records_.size()) return DecodeError::capacity;
    records_[count_++] = value;
    return DecodeError::none;
}

DecodeError RecordSet::append_response(const std::span<const std::uint8_t> packet) {
    return visit_response(packet,this,[](void* context,const Record& value) {
        return static_cast<RecordSet*>(context)->append(value);
    });
}

DecodeError visit_response(const std::span<const std::uint8_t> packet,void* context,RecordVisitor visitor) {
    if (packet.size() < 12U) return DecodeError::truncated;
    const std::uint16_t flags = read_u16(packet, 2U);
    if ((flags & 0x8000U) == 0U) return DecodeError::not_response;
    const std::size_t questions = read_u16(packet, 4U);
    const std::size_t answers = read_u16(packet, 6U);
    const std::size_t authorities = read_u16(packet, 8U);
    const std::size_t additional = read_u16(packet, 10U);
    if (answers > 65'535U - authorities ||
        answers + authorities > 65'535U - additional) return DecodeError::malformed;
    const std::size_t record_count = answers + authorities + additional;
    std::size_t offset = 12U;
    for (std::size_t index = 0U; index < questions; ++index)
        if (!skip_question(packet, offset)) return DecodeError::truncated;

    for (std::size_t index = 0U; index < record_count; ++index) {
        Record value{};
        if (!decode_name(packet, offset, value.owner) || offset + 10U > packet.size())
            return DecodeError::truncated;
        const std::uint16_t raw_type = read_u16(packet, offset);
        const std::uint16_t record_class = read_u16(packet, offset + 2U) & 0x7fffU;
        const std::uint32_t ttl = read_u32(packet, offset + 4U);
        const std::size_t data_size = read_u16(packet, offset + 8U);
        offset += 10U;
        if (offset + data_size > packet.size()) return DecodeError::truncated;
        const std::size_t data_end = offset + data_size;
        bool retained = record_class == 1U && ttl != 0U;
        if (raw_type == static_cast<std::uint16_t>(RecordType::address_v4)) {
            value.type = RecordType::address_v4;
            retained = retained && data_size == 4U;
            if (retained) std::copy_n(packet.begin() + static_cast<std::ptrdiff_t>(offset),
                                      4U, value.address.begin());
        } else if (raw_type == static_cast<std::uint16_t>(RecordType::pointer)) {
            value.type = RecordType::pointer;
            std::size_t name_offset = offset;
            retained = retained && decode_name(packet, name_offset, value.target) &&
                       name_offset <= data_end;
        } else if (raw_type == static_cast<std::uint16_t>(RecordType::service)) {
            value.type = RecordType::service;
            retained = retained && data_size >= 7U;
            if (retained) {
                value.port = read_u16(packet, offset + 4U);
                std::size_t name_offset = offset + 6U;
                retained = value.port != 0U &&
                           decode_name(packet, name_offset, value.target) &&
                           name_offset <= data_end;
            }
        } else if (raw_type == static_cast<std::uint16_t>(RecordType::text)) {
            value.type = RecordType::text;
            retained = retained && data_size <= value.text.size();
            if (retained) {
                std::size_t cursor = offset;
                while (cursor < data_end) {
                    const std::size_t entry_size = packet[cursor++];
                    if (cursor + entry_size > data_end) {
                        retained = false;
                        break;
                    }
                    cursor += entry_size;
                }
                if (retained) {
                    std::copy_n(packet.begin() + static_cast<std::ptrdiff_t>(offset),
                                data_size, value.text.begin());
                    value.text_size = data_size;
                }
            }
        } else {
            retained = false;
        }
        offset = data_end;
        if (retained && visitor) {
            const DecodeError result = visitor(context,value);
            if (result != DecodeError::none) return result;
        }
    }
    return DecodeError::none;
}

bool equal_name(const std::string_view left, const std::string_view right) {
    if (left.size() != right.size()) return false;
    for (std::size_t index = 0U; index < left.size(); ++index)
        if (ascii_lower(left[index]) != ascii_lower(right[index])) return false;
    return true;
}

std::string_view text_value(const Record& record, const std::string_view key) {
    if (record.type != RecordType::text || key.empty()) return {};
    std::size_t offset{};
    while (offset < record.text_size) {
        const std::size_t entry_size = record.text[offset++];
        if (offset + entry_size > record.text_size) return {};
        const std::string_view entry(
            reinterpret_cast<const char*>(record.text.data() + offset), entry_size);
        const std::size_t separator = entry.find('=');
        const std::string_view entry_key = entry.substr(0U, separator);
        if (equal_name(entry_key, key))
            return separator == std::string_view::npos ? std::string_view{}
                                                       : entry.substr(separator + 1U);
        offset += entry_size;
    }
    return {};
}

}  // namespace calc::mdns
