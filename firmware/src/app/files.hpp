#ifndef CALC_FIRMWARE_APP_FILES_HPP
#define CALC_FIRMWARE_APP_FILES_HPP

#include <calc/store_files.h>
#include <calc/api.h>
#include <calc/network_transfer.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <ff.h>
#include <pico/mutex.h>

namespace calc::app {

class UsbFileStore;
class Files final {
public:
    Files();
    CalcResult begin_system_update();
    void set_store_backend(UsbFileStore& backend);

    [[nodiscard]] CalcResult begin(const std::uint8_t* application_id);
    // Revoke app access and close every handle. Failed closes stay owned for a
    // later retry; never report quiescence or reuse their slots on failure.
    [[nodiscard]] CalcResult end();
    [[nodiscard]] const CalcFilesApi* api() const { return &api_.files; }
    [[nodiscard]] const CalcSharedFilesApi* shared_api() const { return &shared_api_; }
    [[nodiscard]] network_transfer::Endpoint exchange_endpoint();

private:
    static constexpr std::size_t maximum_open_files = 8U;

    struct Slot {
        FIL file{};
        std::uint32_t generation{1U};
        bool open{};
    };

    static Files& self(void* context);
    static CalcResult open(void* context, const char* path, std::size_t path_length,
                           std::uint32_t flags, CalcFileHandle* handle);
    static CalcResult close(void* context, CalcFileHandle handle);
    static CalcResult read(void* context, CalcFileHandle handle, void* destination,
                           std::size_t capacity, std::size_t* bytes_read);
    static CalcResult write(void* context, CalcFileHandle handle, const void* source,
                            std::size_t length, std::size_t* bytes_written);
    static CalcResult seek(void* context, CalcFileHandle handle, std::int64_t offset,
                           std::uint32_t origin, std::uint64_t* position);
    static CalcResult flush(void* context, CalcFileHandle handle);
    static CalcResult stat(void* context, const char* path, std::size_t path_length,
                           CalcFileInfo* info);
    static CalcResult remove(void* context, const char* path, std::size_t path_length);
    static CalcResult rename(void* context, const char* old_path,
                             std::size_t old_path_length, const char* new_path,
                             std::size_t new_path_length);
    static CalcResult make_directory(void* context, const char* path,
                                     std::size_t path_length);
    static CalcResult replace(void* context, const char* path, std::size_t path_length,
                              const void* data, std::size_t data_length);
    static CalcResult shared_read(void* context, const std::uint8_t* owner_application_id,
                                  const char* path, std::size_t path_length,
                                  void* destination, std::size_t capacity,
                                  std::size_t* data_size);
    static CalcResult shared_replace(void* context, const std::uint8_t* owner_application_id,
                                     const char* path, std::size_t path_length,
                                     const void* data, std::size_t data_length);
    static CalcResult exchange_stat(void* context, std::string_view path,
                                    network_transfer::FileInfo& info);
    static CalcResult exchange_open_read(void* context, std::string_view path,
                                         network_transfer::FileHandle& handle);
    static CalcResult exchange_open_write_new(void* context, std::string_view path,
                                              network_transfer::FileHandle& handle);
    static CalcResult exchange_read(void* context, network_transfer::FileHandle handle,
                                    std::span<std::byte> destination, std::size_t& count);
    static CalcResult exchange_write(void* context, network_transfer::FileHandle handle,
                                     std::span<const std::byte> source, std::size_t& count);
    static CalcResult exchange_flush(void* context, network_transfer::FileHandle handle);
    static CalcResult exchange_close(void* context, network_transfer::FileHandle& handle);
    static CalcResult exchange_rename(void* context, std::string_view old_path,
                                      std::string_view new_path);
    static CalcResult exchange_remove(void* context, std::string_view path);

    [[nodiscard]] CalcResult scoped(const char* path, std::size_t path_length,
                                    std::array<char, 321>& output,
                                    std::string_view& view) const;
    [[nodiscard]] CalcResult shared_scoped(const std::uint8_t* owner_application_id,
                                           const char* path, std::size_t path_length,
                                           bool create_owner,
                                           std::array<char, 321>& output,
                                           std::string_view& view) const;
    [[nodiscard]] Slot* slot(CalcFileHandle handle);
    [[nodiscard]] CalcFileHandle handle(std::size_t index) const;
    [[nodiscard]] bool recover(std::string_view full_path);

    std::array<Slot, maximum_open_files> slots_{};
    std::array<char, 42> root_{};
    std::size_t root_length_{};
    bool active_{};
    mutex_t mutex_{};
    static CalcResult store_inventory(void*,CalcStoreItem*,std::size_t);
    static CalcResult store_install(void*,const uint8_t*,const char*,uint32_t,const uint8_t*,uint32_t);
    UsbFileStore* store_backend_{};
    CalcStoreFiles api_{};
    CalcSharedFilesApi shared_api_{};
};

}  // namespace calc::app

#endif
