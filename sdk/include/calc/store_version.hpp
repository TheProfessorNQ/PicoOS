#pragma once
#include <array>
#include <cstdint>
#include <string_view>
namespace calc::store {
using Version = std::array<uint32_t, 3>;
inline bool parse_version(std::string_view text, Version &out) {
    for (unsigned i = 0; i < 3; ++i) {
        auto end = text.find('.');
        if ((end == text.npos) != (i == 2))
            return false;
        auto part = text.substr(0, end);
        if (part.empty() || (part.size() > 1 && part.front() == '0'))
            return false;
        uint32_t value = 0;
        for (char c : part) {
            if (c < '0' || c > '9' || value > (UINT32_MAX - (c - '0')) / 10)
                return false;
            value = value * 10 + (c - '0');
        }
        out[i] = value;
        if (i != 2)
            text.remove_prefix(end + 1);
    }
    return true;
}
} // namespace calc::store
