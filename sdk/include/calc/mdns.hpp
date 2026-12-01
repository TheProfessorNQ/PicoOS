#ifndef CALC_MDNS_HPP
#define CALC_MDNS_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::mdns {

enum class RecordType : std::uint16_t {
    address_v4 = 1U,
    pointer = 12U,
    text = 16U,
    service = 33U,
};

enum class DecodeError {
    none,
    truncated,
    malformed,
    not_response,
    capacity,
};

inline constexpr std::size_t maximum_records = 48U;
inline constexpr std::size_t maximum_ipv4_udp_payload = 1472U;
inline constexpr std::size_t maximum_name_bytes = 128U;
inline constexpr std::size_t maximum_text_bytes = 384U;

struct Record {
    RecordType type{RecordType::address_v4};
    std::array<char, maximum_name_bytes + 1U> owner{};
    std::array<char, maximum_name_bytes + 1U> target{};
    std::array<std::uint8_t, 4U> address{};
    std::array<std::uint8_t, maximum_text_bytes> text{};
    std::size_t text_size{};
    std::uint16_t port{};

    [[nodiscard]] std::string_view owner_text() const;
    [[nodiscard]] std::string_view target_text() const;
};

// Fixed-capacity set used across several received mDNS datagrams. Only A, PTR,
// TXT, and SRV records in class IN are retained; unrelated records are skipped.
class RecordSet final {
public:
    void clear();
    [[nodiscard]] DecodeError append_response(std::span<const std::uint8_t> packet);
    [[nodiscard]] std::size_t count() const { return count_; }
    [[nodiscard]] const Record* record(std::size_t index) const;

private:
    [[nodiscard]] DecodeError append(const Record& record);

    std::array<Record, maximum_records> records_{};
    std::size_t count_{};
};

using RecordVisitor = DecodeError (*)(void*, const Record&);
// Decode without allocating the printer service's multi-packet RecordSet.
[[nodiscard]] DecodeError visit_response(std::span<const std::uint8_t> packet,
                                         void* context, RecordVisitor visitor);

[[nodiscard]] bool equal_name(std::string_view left, std::string_view right);

// DNS TXT entries are length-prefixed key/value strings. Returns a view into
// the record's fixed buffer; it remains valid while the Record does.
[[nodiscard]] std::string_view text_value(const Record& record,
                                          std::string_view key);

}  // namespace calc::mdns

#endif
