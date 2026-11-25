#include <calc/lab_test_protocol.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    using namespace calc::lab;
    require(pattern_byte(0U) == 0x5aU && pattern_byte(1U) == 0xddU,
            "deterministic payload pattern has stable initial bytes");
    require(pattern_crc32(0U) == 0U && pattern_crc32(4096U) == 0xf69e'59ccU,
            "deterministic payload checksum is stable");

    std::array<char, maximum_password_bytes + 1U> decoded{};
    std::size_t size{};
    require(decode_hex_text("5069636f4f53206c6162", decoded, size) &&
                std::string_view(decoded.data(), size) == "PicoOS lab",
            "hex credentials preserve spaces without protocol separators");
    require(decode_hex_text("-", decoded, size) && size == 0U && decoded[0] == '\0',
            "dash represents an empty password for open networks");
    require(!decode_hex_text("abc", decoded, size) &&
                !decode_hex_text("00", decoded, size) &&
                !decode_hex_text("zz", decoded, size),
            "malformed or embedded-NUL credential fields are rejected");
    require(validate_ssh_identification("SSH-2.0-OpenSSH_10.0p2 Debian-7") &&
                validate_ssh_identification("SSH-1.99-compatible") &&
                !validate_ssh_identification("SSH-1.5-obsolete") &&
                !validate_ssh_identification("SSH-2.0-") &&
                !validate_ssh_identification("SSH-2.0-bad|field") &&
                !validate_ssh_identification("SSH-2.0-bad\rtext"),
            "SSH identification validation accepts only safe SSH-2 lines");
    std::cout << "lab protocol tests passed\n";
    return 0;
}
