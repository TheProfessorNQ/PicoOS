#include "lab/mbedtls_entropy_bridge.hpp"

#include <mbedtls/entropy.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace {

const CalcSecureRandomApi* random_provider{};

}  // namespace

namespace calc::lab {

void configure_mbedtls_entropy(const CalcSecureRandomApi* provider) {
    random_provider = provider;
}

}  // namespace calc::lab

extern "C" int mbedtls_hardware_poll(void*, unsigned char* output,
                                     const std::size_t length,
                                     std::size_t* produced) {
    if (produced == nullptr) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    *produced = 0U;
    if (output == nullptr || random_provider == nullptr ||
        random_provider->fill == nullptr)
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;

    while (*produced < length) {
        const std::size_t count = std::min<std::size_t>(
            length - *produced, CALC_SECURE_RANDOM_MAXIMUM_BYTES);
        if (random_provider->fill(random_provider->context, output + *produced,
                                  count) != CALC_OK)
            return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
        *produced += count;
    }
    return 0;
}

