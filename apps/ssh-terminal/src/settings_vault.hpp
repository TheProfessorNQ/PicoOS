#pragma once

#include <calc/cpp.hpp>
#include <mbedtls/gcm.h>
#include <mbedtls/hkdf.h>
#include <mbedtls/platform_util.h>

#include <array>
#include <span>

namespace ssh_terminal::vault {

inline constexpr std::size_t salt_size = 16;
inline constexpr std::size_t nonce_size = 12;
inline constexpr std::size_t tag_size = 16;
inline constexpr std::size_t overhead = salt_size + nonce_size + tag_size;
inline constexpr std::uint16_t schema = 4;

// This phrase is built into every copy of the app. It only conceals settings
// from casual viewing and must not be treated as a private device secret.
inline constexpr unsigned char passphrase[] = "skynetisprophecy";
inline constexpr unsigned char context[] = "PicoOS SSH Terminal settings v4";

class Cipher final {
public:
    Cipher() { mbedtls_gcm_init(&gcm); }
    ~Cipher() { mbedtls_gcm_free(&gcm); }
    Cipher(const Cipher&) = delete;
    Cipher& operator=(const Cipher&) = delete;

    bool set_salt(std::span<const std::uint8_t, salt_size> salt) {
        std::array<unsigned char, 32> key{};
        const bool ok = mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
            salt.data(), salt.size(), passphrase, sizeof(passphrase) - 1U,
            context, sizeof(context) - 1U, key.data(), key.size()) == 0 &&
            mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key.data(), 256) == 0;
        mbedtls_platform_zeroize(key.data(), key.size());
        return ok;
    }

    mbedtls_gcm_context gcm{};
};

inline bool seal(const calc::sdk::SecureRandom& random,
                 std::span<const std::uint8_t> plain, std::span<std::uint8_t> sealed) {
    if (sealed.size() < overhead || sealed.size() - overhead != plain.size()) return false;
    if (random.fill(sealed.first(salt_size + nonce_size)) != CALC_OK) return false;
    Cipher cipher;
    if (!cipher.set_salt(sealed.first<salt_size>())) return false;
    return mbedtls_gcm_crypt_and_tag(&cipher.gcm, MBEDTLS_GCM_ENCRYPT, plain.size(),
        sealed.data() + salt_size, nonce_size, context, sizeof(context) - 1U,
        plain.data(), sealed.data() + overhead, tag_size,
        sealed.data() + salt_size + nonce_size) == 0;
}

inline bool open(std::span<const std::uint8_t> sealed, std::span<std::uint8_t> plain) {
    if (sealed.size() < overhead || sealed.size() - overhead != plain.size()) return false;
    Cipher cipher;
    if (!cipher.set_salt(sealed.first<salt_size>())) return false;
    return mbedtls_gcm_auth_decrypt(&cipher.gcm, plain.size(), sealed.data() + salt_size,
        nonce_size, context, sizeof(context) - 1U, sealed.data() + salt_size + nonce_size,
        tag_size, sealed.data() + overhead, plain.data()) == 0;
}

} // namespace ssh_terminal::vault
