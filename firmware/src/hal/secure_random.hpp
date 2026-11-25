#ifndef CALC_FIRMWARE_HAL_SECURE_RANDOM_HPP
#define CALC_FIRMWARE_HAL_SECURE_RANDOM_HPP

#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::hal {

// RP2350 hardware entropy exposed through the app ABI. This provider keeps the
// TRNG's Von Neumann, continuous, and autocorrelation checks enabled and never
// substitutes deterministic bytes after a hardware or timeout failure.
class SecureRandom final {
public:
    [[nodiscard]] bool initialize();
    [[nodiscard]] bool available() const { return available_ && !failed_; }
    [[nodiscard]] const CalcSecureRandomApi* api() const {
        return available() ? &api_ : nullptr;
    }
    [[nodiscard]] std::uint32_t accepted_blocks() const { return accepted_blocks_; }

private:
    static constexpr std::size_t block_bytes = 24U;
    using Block = std::array<std::uint8_t, block_bytes>;

    static CalcResult fill_callback(void* context, void* destination,
                                    std::size_t size);
    [[nodiscard]] CalcResult fill(void* destination, std::size_t size);
    [[nodiscard]] CalcResult collect(Block& block);
    void fail();

    CalcSecureRandomApi api_{sizeof(CalcSecureRandomApi), this, fill_callback};
    Block previous_{};
    bool have_previous_{};
    bool available_{};
    bool failed_{};
    bool busy_{};
    std::uint32_t accepted_blocks_{};
};

}  // namespace calc::hal

#endif
