#ifndef CALC_RELEASE_INFO_HPP
#define CALC_RELEASE_INFO_HPP

#include <cstdint>
#include <span>

namespace calc::release {

struct Version {
    std::uint16_t major{};
    std::uint16_t minor{};
    std::uint16_t patch{};

    friend constexpr bool operator==(const Version&, const Version&) = default;
};

struct Info {
    Version firmware{};
    Version abi{};
    Version package{};
};

enum class ParseError : std::uint8_t {
    none,
    size,
    header,
    syntax,
    duplicate,
    unknown_key,
    missing,
    target,
};

enum class Compatibility : std::uint8_t {
    current,
    update_available,
    bundle_older,
    incompatible,
};

[[nodiscard]] bool parse_version(const char* text, Version& version);
[[nodiscard]] ParseError parse_info(std::span<const char> text, Info& info);
[[nodiscard]] Compatibility evaluate(const Version& installed_firmware,
                                     const Version& supported_abi,
                                     const Version& supported_package,
                                     const Info& bundle);

}  // namespace calc::release

#endif
