#pragma once
#include <algorithm>
#include <array>
#include <calc/sha256.hpp>
#include <cstdint>
#include <cstring>
#include <span>
#include <uECC.h>

namespace picoos::ota {
constexpr uint32_t os_offset = 0x10000, os_limit = 0x160000, receipt_offset = 0x172000;
constexpr uint32_t alternate_receipt_offset = receipt_offset + 4096;
constexpr uint32_t intent_offset = alternate_receipt_offset + 4096;
constexpr size_t signed_bytes = 88, header_bytes = signed_bytes + 64;
using Header = std::array<uint8_t, header_bytes>;
inline constexpr std::array<uint8_t, 64> public_key = {
    0xd8, 0x71, 0x24, 0x9d, 0x72, 0xa0, 0x5a, 0x1d, 0x9b, 0x2e, 0xda, 0xbd, 0x64, 0x13, 0x53, 0xcd,
    0x89, 0x3f, 0xda, 0x87, 0x0e, 0x7b, 0xe1, 0xa1, 0x2f, 0x6f, 0xb8, 0x32, 0xc4, 0xbd, 0x8c, 0xf2,
    0x35, 0xa1, 0xd5, 0x44, 0x0f, 0x1b, 0xc4, 0xa5, 0x7e, 0x85, 0x00, 0xdc, 0x36, 0x4a, 0xe7, 0x9f,
    0xc2, 0xca, 0xe6, 0x21, 0x3c, 0xf7, 0x0d, 0x05, 0xba, 0x67, 0x72, 0xa6, 0x8e, 0x5a, 0xde, 0x0d};
struct Image {
    uint32_t sequence{}, bytes{}, app_bytes{};
    calc::capp::Sha256Digest app_digest{};
    calc::capp::Sha256Digest digest{};
};
inline uint32_t le32(const uint8_t *p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline bool authenticate(const Header &header, Image &image) {
    if (std::memcmp(header.data(), "PC2WOTA2", 8) != 0 || (le32(&header[52]) != 0 && le32(&header[52]) < 100) ||
        le32(&header[52]) > 64u * 1024u * 1024u || le32(&header[16]) != os_offset || !le32(&header[8]) ||
        (le32(&header[12]) & 3) != 0 || le32(&header[12]) < 4096 ||
        le32(&header[12]) > os_limit - os_offset)
        return false;
    const auto hash = calc::capp::sha256(std::span(header).first(signed_bytes));
    if (!uECC_verify(public_key.data(), hash.data(), &header[signed_bytes]))
        return false;
    if (!le32(&header[52])) {
        const auto empty = calc::capp::sha256({});
        if (std::memcmp(empty.data(), &header[56], empty.size())) return false;
    }
    image.app_bytes = le32(&header[52]);
    std::copy_n(header.begin() + 56, image.app_digest.size(), image.app_digest.begin());
    image.sequence = le32(&header[8]);
    image.bytes = le32(&header[12]);
    std::copy_n(header.begin() + 20, image.digest.size(), image.digest.begin());
    return true;
}
inline uint32_t latest_receipt(const uint8_t *flash, Image &latest) {
    uint32_t chosen = 0;
    for (auto offset : {receipt_offset, alternate_receipt_offset}) {
        Header copy{};
        std::memcpy(copy.data(), flash + offset, copy.size());
        Image image{};
        if (authenticate(copy, image) && (!chosen || image.sequence > latest.sequence)) {
            chosen = offset;
            latest = image;
        }
    }
    return chosen;
}
} // namespace picoos::ota
