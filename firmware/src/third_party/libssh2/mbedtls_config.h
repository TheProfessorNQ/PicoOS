#ifndef PICOOS_LIBSSH2_MBEDTLS_CONFIG_H
#define PICOOS_LIBSSH2_MBEDTLS_CONFIG_H

/* Use the Pico SDK-pinned crypto feature set, but make the only platform
 * entropy source the fail-closed bridge to CalcSecureRandomApi. */
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT

#include <mbedtls/mbedtls_config.h>

/* The generic configuration enables an optional millisecond wall-clock hook.
 * SSH crypto does not use it and the bare lab intentionally has no such hook. */
#undef MBEDTLS_PLATFORM_MS_TIME_ALT
#undef MBEDTLS_HAVE_TIME
#undef MBEDTLS_HAVE_TIME_DATE
#undef MBEDTLS_TIMING_C

/* PicoOS supplies no POSIX filesystem to the crypto provider.  libssh2's SSH
 * client path needs volatile keys only, so disable PSA's file-backed internal
 * trusted storage instead of satisfying it with misleading host stubs. */
#undef MBEDTLS_PSA_CRYPTO_STORAGE_C
#undef MBEDTLS_PSA_ITS_FILE_C

#if defined(PICOOS_SSH_APP) && !defined(_WIN32)
#undef MBEDTLS_FS_IO
#endif

#endif

