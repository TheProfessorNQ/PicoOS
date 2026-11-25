#include <calc/atomic_file.hpp>

#include <array>
#include <cstring>

namespace calc::files {
namespace {

constexpr std::size_t maximum_transaction_path = 336U;
constexpr std::string_view new_suffix = ".picoos-new";
constexpr std::string_view old_suffix = ".picoos-old";

bool suffixed(std::string_view target, std::string_view suffix,
              std::array<char, maximum_transaction_path + 1U>& storage,
              std::string_view& result) {
    if (target.size() + suffix.size() > maximum_transaction_path) {
        return false;
    }
    std::memcpy(storage.data(), target.data(), target.size());
    std::memcpy(storage.data() + target.size(), suffix.data(), suffix.size());
    result = {storage.data(), target.size() + suffix.size()};
    return true;
}

bool query(const AtomicFileBackend& backend, std::string_view path, bool& found) {
    return backend.exists != nullptr && backend.exists(backend.context, path, found);
}

bool remove_if_present(const AtomicFileBackend& backend, std::string_view path) {
    bool found{};
    return query(backend, path, found) && (!found || backend.remove(backend.context, path));
}

}  // namespace

AtomicFileError recover_atomic_replace(const AtomicFileBackend& backend,
                                       const std::string_view target) {
    if (target.empty() || backend.exists == nullptr || backend.remove == nullptr ||
        backend.rename == nullptr) {
        return AtomicFileError::invalid_argument;
    }
    std::array<char, maximum_transaction_path + 1U> new_storage{};
    std::array<char, maximum_transaction_path + 1U> old_storage{};
    std::string_view new_path;
    std::string_view old_path;
    if (!suffixed(target, new_suffix, new_storage, new_path) ||
        !suffixed(target, old_suffix, old_storage, old_path)) {
        return AtomicFileError::path_too_long;
    }

    bool target_exists{};
    bool new_exists{};
    bool old_exists{};
    if (!query(backend, target, target_exists) || !query(backend, new_path, new_exists) ||
        !query(backend, old_path, old_exists)) {
        return AtomicFileError::io;
    }
    if (target_exists) {
        return remove_if_present(backend, new_path) && remove_if_present(backend, old_path)
                   ? AtomicFileError::none
                   : AtomicFileError::io;
    }
    if (old_exists && !backend.rename(backend.context, old_path, target)) {
        return AtomicFileError::io;
    }
    // A temporary file alone does not prove write_synced completed before reset.
    // Restore the previous committed file, or leave a first save absent.
    return !new_exists || backend.remove(backend.context, new_path)
               ? AtomicFileError::none : AtomicFileError::io;
}

AtomicFileError atomic_replace(const AtomicFileBackend& backend,
                               const std::string_view target, const void* data,
                               const std::size_t length) {
    if ((data == nullptr && length != 0U) || backend.write_synced == nullptr) {
        return AtomicFileError::invalid_argument;
    }
    const AtomicFileError recovery = recover_atomic_replace(backend, target);
    if (recovery != AtomicFileError::none) {
        return recovery;
    }

    std::array<char, maximum_transaction_path + 1U> new_storage{};
    std::array<char, maximum_transaction_path + 1U> old_storage{};
    std::string_view new_path;
    std::string_view old_path;
    if (!suffixed(target, new_suffix, new_storage, new_path) ||
        !suffixed(target, old_suffix, old_storage, old_path)) {
        return AtomicFileError::path_too_long;
    }
    if (!backend.write_synced(backend.context, new_path, data, length)) {
        static_cast<void>(remove_if_present(backend, new_path));
        return AtomicFileError::io;
    }

    bool target_exists{};
    if (!query(backend, target, target_exists)) {
        return AtomicFileError::io;
    }
    if (target_exists && !backend.rename(backend.context, target, old_path)) {
        static_cast<void>(remove_if_present(backend, new_path));
        return AtomicFileError::io;
    }
    if (!backend.rename(backend.context, new_path, target)) {
        if (target_exists) {
            static_cast<void>(backend.rename(backend.context, old_path, target));
        }
        static_cast<void>(remove_if_present(backend, new_path));
        return AtomicFileError::io;
    }
    // Publication is the commit point. Backup cleanup can be retried on recovery
    // and must not make callers roll back live state after a committed save.
    if (target_exists) static_cast<void>(remove_if_present(backend, old_path));
    return AtomicFileError::none;
}

}  // namespace calc::files
