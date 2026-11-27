#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

namespace calc::store {

inline bool filename_starts_with(std::string_view text, std::string_view lowercase) {
    return text.size() >= lowercase.size() &&
           std::equal(lowercase.begin(), lowercase.end(), text.begin(), [](char expected, char c) {
               return expected == (c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
           });
}

// Only store-generated names use this policy. Existing paths belong to the user.
// A package title is at most 32 UTF-8 bytes. The SD transaction service accepts ASCII paths.
inline std::array<char, 80> package_filename(std::string_view title, std::span<const uint8_t, 16> id,
                                             unsigned suffix_bytes = 0) {
    std::array<char, 80> out{};
    size_t n = 0;
    bool separator = false;
    title = title.substr(0, 32);
    for (size_t i = 0; i < title.size(); ++i) {
        const char c = title[i];
        if (c <= ' ' || static_cast<unsigned char>(c) > 126 ||
            std::string_view("\\/:*?\"<>|").find(c) != title.npos ||
            (c == '.' && (!n || filename_starts_with(title.substr(i), ".picoos-")))) {
            separator = n != 0;
            continue;
        }
        if (separator) out[n++] = ' ';
        separator = false;
        out[n++] = c;
    }
    while (n && (out[n-1] == '.' || out[n-1] == ' ')) --n;
    if (!n) {
        std::memcpy(out.data(), "App", 3);
        n = 3;
    }
    const std::string_view stem(out.data(), n);
    auto first = stem.substr(0, stem.find('.'));
    while (first.ends_with(' ')) first.remove_suffix(1);
    bool reserved = false;
    for (std::string_view word : {"con", "prn", "aux", "nul", "conin$", "conout$", "clock$"}) {
        if (first.size() == word.size() && filename_starts_with(first, word)) reserved = true;
    }
    if (first.size() == 4 && first[3] >= '0' && first[3] <= '9' &&
        (filename_starts_with(first, "com") || filename_starts_with(first, "lpt"))) reserved = true;
    if (reserved) {
        std::memmove(out.data() + 1, out.data(), n);
        ++n;
        out[0] = '_';
    }
    if (suffix_bytes) {
        out[n++] = '-';
        constexpr char hex[] = "0123456789abcdef";
        for (auto byte : id.first(std::min<size_t>(suffix_bytes, id.size()))) {
            out[n++] = hex[byte >> 4];
            out[n++] = hex[byte & 15];
        }
    }
    std::memcpy(out.data() + n, ".capp", 6);
    return out;
}
} // namespace calc::store
