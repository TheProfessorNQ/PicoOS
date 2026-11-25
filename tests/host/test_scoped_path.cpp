#include <calc/scoped_path.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

calc::files::ScopedPathError path(std::string_view relative, std::array<char, 321>& output,
                                  std::size_t& length) {
    return calc::files::make_scoped_path("0:/data/0011", relative, output.data(), output.size(), length);
}

}  // namespace

int main() {
    std::array<char, 321> output{};
    std::size_t length{};
    require(path("settings/theme.bin", output, length) == calc::files::ScopedPathError::none,
            "normal relative path accepted");
    require(std::string_view(output.data(), length) == "0:/data/0011/settings/theme.bin",
            "root prepended exactly");
    require(path("../escape", output, length) == calc::files::ScopedPathError::invalid_component,
            "parent traversal rejected");
    require(path("folder/./file", output, length) == calc::files::ScopedPathError::invalid_component,
            "dot component rejected");
    require(path("folder//file", output, length) == calc::files::ScopedPathError::invalid_component,
            "empty component rejected");
    require(path("/absolute", output, length) == calc::files::ScopedPathError::absolute,
            "absolute path rejected");
    require(path("C:/drive", output, length) == calc::files::ScopedPathError::invalid_character,
            "drive path rejected");
    require(path("back\\slash", output, length) == calc::files::ScopedPathError::invalid_character,
            "backslash rejected");
    const char invalid_utf8[] = {'b', 'a', 'd', static_cast<char>(0xc0), static_cast<char>(0x80)};
    require(path(std::string_view(invalid_utf8, sizeof(invalid_utf8)), output, length) ==
                calc::files::ScopedPathError::invalid_utf8,
            "overlong UTF-8 rejected");
    require(path("valid-\xe2\x98\x83.txt", output, length) == calc::files::ScopedPathError::none,
            "valid UTF-8 accepted");
    std::cout << "scoped path tests passed\n";
    return 0;
}
