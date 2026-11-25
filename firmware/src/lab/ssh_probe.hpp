#ifndef PICOOS_LAB_SSH_PROBE_HPP
#define PICOOS_LAB_SSH_PROBE_HPP

#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::lab {

struct SshProbeReport {
    CalcResult result{CALC_ERROR_INVALID_STATE};
    int library_result{};
    bool host_key_verified{};
    bool authenticated{};
    bool pty_allocated{};
    bool command_verified{};
    std::array<char, 40U> key_exchange{};
    std::array<char, 40U> host_key{};
    std::array<char, 40U> cipher{};
};

[[nodiscard]] SshProbeReport run_ssh_probe(
    const CalcTcpStreamApi& stream, std::span<const std::uint8_t, 4U> address,
    std::string_view username, std::string_view password,
    std::span<const std::uint8_t, 32U> expected_host_fingerprint);

}  // namespace calc::lab

#endif

