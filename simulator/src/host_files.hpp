#ifndef PICOOS_SIM_HOST_FILES_HPP
#define PICOOS_SIM_HOST_FILES_HPP

#include <calc/store_files.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>

namespace picoos::sim {

class HostFiles final {
public:
    HostFiles();
    ~HostFiles();
    HostFiles(const HostFiles&) = delete;
    HostFiles& operator=(const HostFiles&) = delete;

    [[nodiscard]] CalcResult begin(const std::filesystem::path& root);
    void end();
    const CalcFilesApi* store_api(const std::filesystem::path& packages);
    static CalcResult store_inventory(void*, CalcStoreItem*, std::size_t);
    static CalcResult store_install(void*, const uint8_t*, const char*, uint32_t, const uint8_t*, uint32_t);
    [[nodiscard]] const CalcFilesApi* api() const { return &api_; }
    [[nodiscard]] const CalcSharedFilesApi* shared_api() const { return &shared_api_; }
    [[nodiscard]] const std::filesystem::path& public_shared_root() const {
        return public_shared_root_;
    }

private:
    struct Slot {
        std::FILE* file{};
        std::uint32_t generation{1U};
        bool readable{};
        bool writable{};
    };

    static HostFiles& self(void*);
    static CalcResult open(void*, const char*, std::size_t, std::uint32_t, CalcFileHandle*);
    static CalcResult close(void*, CalcFileHandle);
    static CalcResult read(void*, CalcFileHandle, void*, std::size_t, std::size_t*);
    static CalcResult write(void*, CalcFileHandle, const void*, std::size_t, std::size_t*);
    static CalcResult seek(void*, CalcFileHandle, std::int64_t, std::uint32_t, std::uint64_t*);
    static CalcResult flush(void*, CalcFileHandle);
    static CalcResult stat(void*, const char*, std::size_t, CalcFileInfo*);
    static CalcResult remove(void*, const char*, std::size_t);
    static CalcResult rename(void*, const char*, std::size_t, const char*, std::size_t);
    static CalcResult make_directory(void*, const char*, std::size_t);
    static CalcResult replace(void*, const char*, std::size_t, const void*, std::size_t);
    static CalcResult shared_read(void*, const std::uint8_t*, const char*, std::size_t,
                                  void*, std::size_t, std::size_t*);
    static CalcResult shared_replace(void*, const std::uint8_t*, const char*, std::size_t,
                                     const void*, std::size_t);

    [[nodiscard]] CalcResult scoped(const char*, std::size_t, std::filesystem::path&) const;
    [[nodiscard]] CalcResult shared_scoped(const std::uint8_t*, const char*, std::size_t,
                                           bool, std::filesystem::path&) const;
    [[nodiscard]] Slot* slot(CalcFileHandle);
    [[nodiscard]] CalcFileHandle handle(std::size_t) const;
    [[nodiscard]] bool recover(const std::filesystem::path&);

    std::array<Slot, 8> slots_{};
    std::filesystem::path root_;
    std::filesystem::path records_root_;
    std::filesystem::path public_shared_root_;
    std::string root_utf8_;
    bool active_{};
    CalcFilesApi api_{};
    CalcStoreFiles store_{};
    std::filesystem::path package_root_;
    CalcSharedFilesApi shared_api_{};
};

}  // namespace picoos::sim

#endif
