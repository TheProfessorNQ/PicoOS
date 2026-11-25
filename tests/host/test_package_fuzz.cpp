#include "fixture_writer.hpp"
#include "capp_reader.hpp"

#include <calc/api.h>
#include <calc/package_validator.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <vector>

namespace {

bool read_bytes(void* context, std::uint32_t offset, std::span<std::uint8_t> output) {
    const auto& bytes = *static_cast<const std::vector<std::uint8_t>*>(context);
    if (offset > bytes.size() || output.size() > bytes.size() - offset) return false;
    std::copy_n(bytes.begin() + offset, output.size(), output.begin());
    return true;
}

std::uint32_t random(std::uint32_t& state) {
    state ^= state << 13U;
    state ^= state >> 17U;
    state ^= state << 5U;
    return state;
}

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    const auto fixture_array = calc::capp::create_loader_fixture();
    const std::vector<std::uint8_t> fixture(fixture_array.begin(), fixture_array.end());
    require(calc::capp::parse_package(fixture).valid, "fuzz seed parses");
    require(calc::capp::validate_package_stream(
                {const_cast<std::vector<std::uint8_t>*>(&fixture),
                 static_cast<std::uint32_t>(fixture.size()), read_bytes},
                CALC_ABI_VERSION).valid(),
            "fuzz seed streams");

    std::uint32_t state = 0x7069636fU;
    for (std::size_t iteration = 0U; iteration < 2'000U; ++iteration) {
        auto mutated = fixture;
        const std::size_t offset = random(state) % mutated.size();
        mutated[offset] ^= static_cast<std::uint8_t>(1U << (random(state) % 8U));
        const auto parsed = calc::capp::parse_package(mutated);
        const auto validation = calc::capp::validate_package_stream(
            {&mutated, static_cast<std::uint32_t>(mutated.size()), read_bytes},
            CALC_ABI_VERSION);
        require(!parsed.valid && !validation.valid(),
                "unsealed mutations rejected by both validators");
    }
    for (std::size_t size = 0U; size < fixture.size(); size += 17U) {
        std::vector<std::uint8_t> truncated(fixture.begin(), fixture.begin() +
                                            static_cast<std::ptrdiff_t>(size));
        require(!calc::capp::parse_package(truncated).valid &&
                    !calc::capp::validate_package_stream(
                        {&truncated, static_cast<std::uint32_t>(truncated.size()), read_bytes},
                        CALC_ABI_VERSION).valid(),
                "truncation rejected");
    }
    std::cout << "package mutation tests passed\n";
    return 0;
}
