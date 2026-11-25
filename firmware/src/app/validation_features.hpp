#pragma once

#if (defined(PICOOS_VALIDATE_STORAGE) || defined(PICOOS_VALIDATE_PRINTING) || \
     defined(PICOOS_VALIDATE_FILE_EXCHANGE) || defined(PICOOS_VALIDATE_PSRAM) || \
     defined(PICOOS_VALIDATE_WIRED)) && !defined(PICOOS_STAGE2_VALIDATION)
#error "Feature validation must retain the exact-package launch allowlist"
#endif

namespace calc::app::validation {
#if defined(PICOOS_VALIDATE_SHARED_PSRAM)
inline constexpr bool shared_psram = true;
#else
inline constexpr bool shared_psram = false;
#endif
#if defined(PICOOS_VALIDATE_WIRED)
inline constexpr bool wired = true;
#else
inline constexpr bool wired = false;
#endif
#if defined(PICOOS_VALIDATE_PSRAM)
inline constexpr bool psram = true;
#else
inline constexpr bool psram = false;
#endif
#if defined(PICOOS_VALIDATE_STORAGE)
inline constexpr bool storage = true;
#else
inline constexpr bool storage = false;
#endif
#if defined(PICOOS_VALIDATE_PRINTING)
inline constexpr bool printing = true;
#else
inline constexpr bool printing = false;
#endif
#if defined(PICOOS_VALIDATE_FILE_EXCHANGE)
inline constexpr bool file_exchange = true;
#else
inline constexpr bool file_exchange = false;
#endif
}  // namespace calc::app::validation
