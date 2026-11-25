#include "hal/secure_random.hpp"

#include <hardware/regs/resets.h>
#include <hardware/regs/trng.h>
#include <hardware/resets.h>
#include <hardware/structs/trng.h>
#include <pico/stdlib.h>

#include <algorithm>

namespace calc::hal {
namespace {

constexpr std::uint32_t health_error_bits =
    TRNG_RNG_ISR_VN_ERR_BITS | TRNG_RNG_ISR_CRNGT_ERR_BITS |
    TRNG_RNG_ISR_AUTOCORR_ERR_BITS;
constexpr std::uint64_t collection_timeout_us = 2'000'000U;

void erase(void* data, const std::size_t size) {
    auto* bytes = static_cast<volatile std::uint8_t*>(data);
    for (std::size_t index = 0U; index < size; ++index) bytes[index] = 0U;
}

}  // namespace

bool SecureRandom::initialize() {
    available_ = false;
    failed_ = false;
    busy_ = false;
    have_previous_ = false;
    accepted_blocks_ = 0U;
    previous_.fill(0U);

    reset_block(RESETS_RESET_TRNG_BITS);
    unreset_block_wait(RESETS_RESET_TRNG_BITS);
    trng_hw->rng_imr = TRNG_RNG_IMR_BITS;
    trng_hw->trng_debug_control = 0U;
    trng_hw->rng_debug_en_input = 0U;
    trng_hw->rng_icr = TRNG_RNG_ICR_BITS;
    trng_hw->rnd_source_enable = 1U;

    Block first{};
    Block second{};
    const CalcResult first_result = collect(first);
    const CalcResult second_result = first_result == CALC_OK
                                         ? collect(second)
                                         : first_result;
    erase(first.data(), first.size());
    erase(second.data(), second.size());
    if (first_result != CALC_OK || second_result != CALC_OK) {
        fail();
        return false;
    }
    available_ = true;
    return true;
}

CalcResult SecureRandom::fill_callback(void* context, void* destination,
                                       const std::size_t size) {
    if (context == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    return static_cast<SecureRandom*>(context)->fill(destination, size);
}

CalcResult SecureRandom::fill(void* destination, const std::size_t size) {
    if (destination == nullptr || size == 0U ||
        size > CALC_SECURE_RANDOM_MAXIMUM_BYTES)
        return CALC_ERROR_INVALID_ARGUMENT;
    if (!available()) return CALC_ERROR_IO;
    if (busy_) return CALC_ERROR_RESOURCE_BUSY;
    busy_ = true;

    auto* output = static_cast<std::uint8_t*>(destination);
    std::size_t written{};
    CalcResult result = CALC_OK;
    while (written < size) {
        Block block{};
        result = collect(block);
        if (result != CALC_OK) {
            erase(block.data(), block.size());
            break;
        }
        const std::size_t count = std::min(block.size(), size - written);
        std::copy_n(block.begin(), count, output + written);
        written += count;
        erase(block.data(), block.size());
    }
    if (result != CALC_OK) {
        erase(output, written);
        fail();
    }
    busy_ = false;
    return result;
}

CalcResult SecureRandom::collect(Block& block) {
    const std::uint64_t deadline = time_us_64() + collection_timeout_us;
    while ((trng_hw->trng_valid & TRNG_TRNG_VALID_EHR_VALID_BITS) == 0U) {
        if ((trng_hw->rng_isr & health_error_bits) != 0U) return CALC_ERROR_IO;
        if (time_us_64() >= deadline) return CALC_ERROR_TIMEOUT;
        tight_loop_contents();
    }
    if ((trng_hw->rng_isr & health_error_bits) != 0U) return CALC_ERROR_IO;

    bool nonzero = false;
    for (std::size_t word_index = 0U; word_index < 6U; ++word_index) {
        const std::uint32_t word = trng_hw->ehr_data[word_index];
        nonzero = nonzero || word != 0U;
        for (std::size_t byte_index = 0U; byte_index < 4U; ++byte_index) {
            block[word_index * 4U + byte_index] =
                static_cast<std::uint8_t>(word >> (byte_index * 8U));
        }
    }
    trng_hw->rng_icr = TRNG_RNG_ICR_EHR_VALID_BITS;
    if ((trng_hw->rng_isr & health_error_bits) != 0U || !nonzero ||
        (have_previous_ && block == previous_))
        return CALC_ERROR_IO;
    previous_ = block;
    have_previous_ = true;
    ++accepted_blocks_;
    return CALC_OK;
}

void SecureRandom::fail() {
    failed_ = true;
    available_ = false;
    trng_hw->rnd_source_enable = 0U;
}

}  // namespace calc::hal
