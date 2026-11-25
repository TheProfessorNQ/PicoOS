#include <calc/release_info.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}
}

int main() {
    constexpr std::string_view valid =
        "PICOOS_RELEASE_V1\nfirmware=0.2.0\nabi=0.6.0\npackage=0.2.0\n"
        "target=picocalc-rp2350\n";
    calc::release::Info info{};
    require(calc::release::parse_info(std::span(valid.data(), valid.size()), info) ==
                calc::release::ParseError::none,
            "strict release info parses");
    require(info.firmware == calc::release::Version{0U, 2U, 0U}, "firmware version parsed");
    require(calc::release::evaluate({0U, 1U, 0U}, {0U, 6U, 0U}, {0U, 2U, 0U}, info) ==
                calc::release::Compatibility::update_available,
            "newer compatible bundle available");
    info.firmware = {0U, 1U, 0U};
    require(calc::release::evaluate({0U, 1U, 0U}, {0U, 6U, 0U}, {0U, 2U, 0U}, info) ==
                calc::release::Compatibility::current,
            "matching bundle current");
    info.firmware = {0U, 0U, 9U};
    require(calc::release::evaluate({0U, 1U, 0U}, {0U, 6U, 0U}, {0U, 2U, 0U}, info) ==
                calc::release::Compatibility::bundle_older,
            "older bundle identified");
    info.abi = {0U, 7U, 0U};
    require(calc::release::evaluate({0U, 1U, 0U}, {0U, 6U, 0U}, {0U, 2U, 0U}, info) ==
                calc::release::Compatibility::incompatible,
            "future ABI bundle rejected");

    constexpr std::string_view duplicate =
        "PICOOS_RELEASE_V1\nfirmware=0.1.0\nfirmware=0.2.0\nabi=0.6.0\n"
        "package=0.0.0\ntarget=picocalc-rp2350\n";
    require(calc::release::parse_info(std::span(duplicate.data(), duplicate.size()), info) ==
                calc::release::ParseError::duplicate,
            "duplicate field rejected");
    calc::release::Version version{};
    require(calc::release::parse_version("12.34.56", version) &&
                !calc::release::parse_version("01.2.3", version),
            "firmware build version parser strict");
    std::cout << "release info tests passed\n";
    return 0;
}
