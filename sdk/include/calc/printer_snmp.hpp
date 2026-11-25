#ifndef CALC_PRINTER_SNMP_HPP
#define CALC_PRINTER_SNMP_HPP
#include <calc/printer.hpp>

namespace calc::print::snmp {
// Narrow read-only SNMPv1/public Printer-MIB interpreter-family walk. No SET,
// credentials, arbitrary OID access or general SNMP stack is exposed to apps.
struct Oid {
    std::array<std::uint32_t, 16> arcs{};
    std::size_t size{};
};
inline constexpr Oid family_root{{1,3,6,1,2,1,43,15,1,1,2},11};
inline constexpr std::size_t maximum_packet = 512;
enum class Result { entry, end, invalid, printer_error };
struct Entry { Oid oid{}; std::uint32_t family{}; };
[[nodiscard]] bool build_next(std::uint32_t request_id, const Oid& after,
                              std::span<std::uint8_t> output, std::size_t& size);
[[nodiscard]] Result parse_next(std::span<const std::uint8_t> packet,
                                std::uint32_t request_id, const Oid& after, Entry& entry);
[[nodiscard]] std::uint32_t language_bits(std::uint32_t family);
} // namespace calc::print::snmp
#endif
