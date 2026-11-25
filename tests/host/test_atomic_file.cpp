#include <calc/atomic_file.hpp>

#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace {

using Bytes = std::vector<unsigned char>;

struct MemoryFiles {
    std::map<std::string, Bytes> files;
    bool fail_backup_remove{};
};

bool exists(void* context, std::string_view path, bool& found) {
    auto& files = static_cast<MemoryFiles*>(context)->files;
    found = files.contains(std::string(path));
    return true;
}

bool remove(void* context, std::string_view path) {
    if (static_cast<MemoryFiles*>(context)->fail_backup_remove &&
        path.ends_with(".picoos-old")) return false;
    return static_cast<MemoryFiles*>(context)->files.erase(std::string(path)) == 1U;
}

bool rename(void* context, std::string_view old_path, std::string_view new_path) {
    auto& files = static_cast<MemoryFiles*>(context)->files;
    const auto found = files.find(std::string(old_path));
    if (found == files.end() || files.contains(std::string(new_path))) {
        return false;
    }
    files.emplace(std::string(new_path), std::move(found->second));
    files.erase(found);
    return true;
}

bool write_synced(void* context, std::string_view path, const void* data, std::size_t length) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    static_cast<MemoryFiles*>(context)->files[std::string(path)] =
        length == 0U ? Bytes{} : Bytes(bytes, bytes + length);
    return true;
}

calc::files::AtomicFileBackend backend(MemoryFiles& files) {
    return {&files, exists, remove, rename, write_synced};
}

Bytes bytes(std::string_view value) {
    return {value.begin(), value.end()};
}

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void expect_recovery(MemoryFiles files, std::string_view expected, const char* message) {
    require(calc::files::recover_atomic_replace(backend(files), "root/config") ==
                calc::files::AtomicFileError::none,
            "recovery succeeds");
    require(files.files.size() == 1U && files.files.at("root/config") == bytes(expected), message);
}

}  // namespace

int main() {
    MemoryFiles files;
    files.files["root/config"] = bytes("old");
    const Bytes replacement = bytes("new");
    require(calc::files::atomic_replace(backend(files), "root/config", replacement.data(),
                                         replacement.size()) == calc::files::AtomicFileError::none,
            "replace succeeds");
    require(files.files.size() == 1U && files.files.at("root/config") == replacement,
            "replace leaves only new target");

    expect_recovery({{{"root/config", bytes("old")},
                      {"root/config.picoos-new", bytes("new")}}},
                    "old", "interrupt before old rename preserves old");
    expect_recovery({{{"root/config.picoos-old", bytes("old")},
                      {"root/config.picoos-new", bytes("new")}}},
                    "old", "interrupt between renames restores committed backup");
    expect_recovery({{{"root/config.picoos-old", bytes("old")},
                      {"root/config", bytes("new")}}},
                    "new", "interrupt before backup cleanup keeps new");
    expect_recovery({{{"root/config.picoos-old", bytes("old")}}},
                    "old", "missing temporary restores backup");
    MemoryFiles interrupted_first_save;
    interrupted_first_save.files["root/config.picoos-new"] = bytes("partial");
    require(calc::files::recover_atomic_replace(backend(interrupted_first_save),
                "root/config") == calc::files::AtomicFileError::none,
            "interrupted first save recovers");
    require(interrupted_first_save.files.empty(), "partial first save is never published");

    files.fail_backup_remove = true;
    require(calc::files::atomic_replace(backend(files), "root/config", "committed", 9U) ==
                calc::files::AtomicFileError::none,
            "backup cleanup failure does not report committed save as failed");
    require(files.files.at("root/config") == bytes("committed") &&
                files.files.contains("root/config.picoos-old"),
            "committed target survives with deferred backup cleanup");
    files.fail_backup_remove = false;
    require(calc::files::recover_atomic_replace(backend(files), "root/config") ==
                calc::files::AtomicFileError::none && files.files.size() == 1U,
            "later recovery cleans deferred backup");
    std::cout << "atomic file tests passed\n";
    return 0;
}
