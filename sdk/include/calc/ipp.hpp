#ifndef CALC_IPP_HPP
#define CALC_IPP_HPP

#include <calc/api.h>
#include <calc/printer.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::ipp {

inline constexpr std::size_t maximum_request_bytes = 1'024U;
inline constexpr std::size_t maximum_response_bytes = 16'384U;

struct Capabilities {
    std::array<char, 65U> display_name{};
    std::array<char, 65U> model{};
    std::uint32_t languages{};
    std::uint32_t paper_sizes{};
    std::uint32_t features{};
    std::uint32_t resolution_dpi{};
    std::uint16_t pwg_dpi{};
    bool pwg_gray{};
};

enum class ParseError {
    none,
    truncated,
    malformed,
    protocol,
    printer_error,
};

[[nodiscard]] CalcResult build_get_printer_attributes(
    std::string_view printer_uri,
    std::span<std::uint8_t> destination,
    std::size_t& size);

// Unframe one bounded HTTP response in place before parsing IPP attributes.
[[nodiscard]] ParseError parse_http_attributes(std::span<std::uint8_t> response,
                                               Capabilities& capabilities);

[[nodiscard]] ParseError parse_get_printer_attributes(
    std::span<const std::uint8_t> body,
    Capabilities& capabilities);

}  // namespace calc::ipp

#endif
