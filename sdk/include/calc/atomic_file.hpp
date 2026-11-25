#ifndef CALC_ATOMIC_FILE_HPP
#define CALC_ATOMIC_FILE_HPP

#include <cstddef>
#include <string_view>

namespace calc::files {

struct AtomicFileBackend {
    void* context{};
    bool (*exists)(void* context, std::string_view path, bool& found){};
    bool (*remove)(void* context, std::string_view path){};
    bool (*rename)(void* context, std::string_view old_path, std::string_view new_path){};
    bool (*write_synced)(void* context, std::string_view path, const void* data,
                         std::size_t length){};
};

enum class AtomicFileError {
    none,
    invalid_argument,
    path_too_long,
    io,
};

[[nodiscard]] AtomicFileError recover_atomic_replace(
    const AtomicFileBackend& backend, std::string_view target);

[[nodiscard]] AtomicFileError atomic_replace(
    const AtomicFileBackend& backend, std::string_view target,
    const void* data, std::size_t length);

}  // namespace calc::files

#endif
