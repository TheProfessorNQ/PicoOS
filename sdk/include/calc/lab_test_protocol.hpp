#ifndef CALC_LAB_TEST_PROTOCOL_HPP
#define CALC_LAB_TEST_PROTOCOL_HPP

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::lab {

inline constexpr std::uint32_t protocol_version = 1U;
inline constexpr std::size_t maximum_ssid_bytes = 32U;
inline constexpr std::size_t maximum_password_bytes = 63U;
inline constexpr std::size_t maximum_ssh_username_bytes = 63U;
inline constexpr std::size_t maximum_ssh_password_bytes = 127U;
inline constexpr std::size_t maximum_command_bytes = 511U;
inline constexpr std::size_t maximum_ssh_identification_bytes = 255U;

[[nodiscard]] std::uint8_t pattern_byte(std::uint32_t offset);
[[nodiscard]] std::uint32_t crc32_update(std::uint32_t state,
                                         std::span<const std::uint8_t> bytes);
[[nodiscard]] std::uint32_t pattern_crc32(std::uint32_t size);

// Decodes an even-length ASCII hexadecimal field into a NUL-terminated byte
// string. A single dash represents an empty field. Wi-Fi credentials may
// contain spaces without entering log text.
[[nodiscard]] bool decode_hex_text(std::string_view encoded,
                                   std::span<char> destination,
                                   std::size_t& decoded_size);

// Validates one SSH transport identification line after CR/LF removal. The
// laboratory accepts SSH 2.0 and the historical SSH-1.99 compatibility marker
// but does not perform key exchange or authentication.
[[nodiscard]] bool validate_ssh_identification(std::string_view identification);

}  // namespace calc::lab

#endif
