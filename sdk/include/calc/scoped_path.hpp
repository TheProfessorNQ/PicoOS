#ifndef CALC_SCOPED_PATH_HPP
#define CALC_SCOPED_PATH_HPP

#include <cstddef>
#include <string_view>

namespace calc::files {

constexpr std::size_t maximum_relative_path = 240U;
constexpr std::size_t maximum_scoped_path = 320U;

enum class ScopedPathError {
    none,
    empty,
    too_long,
    absolute,
    invalid_character,
    invalid_component,
    invalid_utf8,
    output_too_small,
};

[[nodiscard]] ScopedPathError make_scoped_path(
    std::string_view root, std::string_view relative, char* output,
    std::size_t output_capacity, std::size_t& output_length);

}  // namespace calc::files

#endif
