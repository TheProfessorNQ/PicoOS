#pragma once

#include <mbedtls/pk.h>

static inline int mbedtls_pk_parse_keyfile(mbedtls_pk_context* ctx, const char* path,
    const char* password, int (*rng)(void*, unsigned char*, size_t), void* rng_context) {
    (void)ctx; (void)path; (void)password; (void)rng; (void)rng_context;
    return MBEDTLS_ERR_PK_FEATURE_UNAVAILABLE;
}
