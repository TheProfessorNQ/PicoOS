#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::capp {

using Sha256Digest = std::array<std::uint8_t, 32>;

class Sha256 final {
public:
    Sha256();

    void update(std::span<const std::uint8_t> bytes);
    [[nodiscard]] Sha256Digest finish();

private:
    void process_block(const std::uint8_t* block);

    std::array<std::uint32_t, 8> state_{};
    std::array<std::uint8_t, 64> pending_{};
    std::uint64_t byte_count_{};
    std::size_t pending_size_{};
    bool finished_{};
    Sha256Digest digest_{};
};

[[nodiscard]] Sha256Digest sha256(std::span<const std::uint8_t> bytes);

}  // namespace calc::capp
