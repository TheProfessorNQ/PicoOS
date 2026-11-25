#ifndef CALC_FIRMWARE_APP_SMB_CLIENT_HPP
#define CALC_FIRMWARE_APP_SMB_CLIENT_HPP

#include "app/network_time.hpp"

#include <calc/api.h>
#include <calc/share_catalog.hpp>
#include <calc/network_transfer.hpp>
#include <calc/directory_page.hpp>
#include <calc/files.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::app {

// Resident, Wi-Fi-only SMB2/SMB3 session boundary. Credentials and transport
// handles stay private to PicoOS.
class SmbClient final {
public:
    explicit SmbClient(NetworkTime& network_time) : network_time_(network_time) {}
    ~SmbClient();
    SmbClient(const SmbClient&) = delete;
    SmbClient& operator=(const SmbClient&) = delete;

    enum class EntryKind : std::uint8_t { directory, file };
    struct Entry {
        std::array<char, 161U> name{};
        std::size_t length{};
        std::uint64_t size{};
        EntryKind kind{EntryKind::file};

        [[nodiscard]] std::string_view view() const { return {name.data(), length}; }
    };
    using FileHandle = void*;

    [[nodiscard]] bool available() const;
    [[nodiscard]] bool connected() const { return context_ != nullptr; }
    [[nodiscard]] CalcResult connect(const shares::Profile& profile,
                                     const std::atomic_bool* cancelled = nullptr);
    void disconnect();
    [[nodiscard]] CalcResult list(std::string_view relative, std::size_t offset,
                                  std::span<Entry> entries, std::size_t& count,
                                  bool& more, bool directories_only,
                                  const std::atomic_bool* cancelled = nullptr);
    [[nodiscard]] CalcResult stat(std::string_view relative, bool& exists,
                                  EntryKind& kind, std::uint64_t& size);
    [[nodiscard]] CalcResult open_read(std::string_view relative, FileHandle& file);
    [[nodiscard]] CalcResult open_write_new(std::string_view relative, FileHandle& file);
    [[nodiscard]] CalcResult read(FileHandle file, void* destination,
                                  std::size_t capacity, std::size_t& count);
    [[nodiscard]] CalcResult write(FileHandle file, const void* source,
                                   std::size_t size, std::size_t& count);
    [[nodiscard]] CalcResult flush(FileHandle file);
    [[nodiscard]] CalcResult close(FileHandle& file);
    [[nodiscard]] CalcResult rename(std::string_view old_relative,
                                    std::string_view new_relative);
    [[nodiscard]] CalcResult remove(std::string_view relative);
    [[nodiscard]] CalcResult test(const shares::Profile& profile,
                                  const std::atomic_bool& cancelled);
    [[nodiscard]] network_transfer::Endpoint exchange_endpoint();

private:
    [[nodiscard]] CalcResult failed_operation(int error);
    [[nodiscard]] CalcResult remote_path(std::string_view relative,
                                         std::span<char> output) const;
    static CalcResult endpoint_stat(void* context, std::string_view path,
                                    network_transfer::FileInfo& info);
    static CalcResult endpoint_open_read(void* context, std::string_view path,
                                         network_transfer::FileHandle& file);
    static CalcResult endpoint_open_write_new(void* context, std::string_view path,
                                              network_transfer::FileHandle& file);
    static CalcResult endpoint_read(void* context, network_transfer::FileHandle file,
                                    std::span<std::byte> destination, std::size_t& count);
    static CalcResult endpoint_write(void* context, network_transfer::FileHandle file,
                                     std::span<const std::byte> source, std::size_t& count);
    static CalcResult endpoint_flush(void* context, network_transfer::FileHandle file);
    static CalcResult endpoint_close(void* context, network_transfer::FileHandle& file);
    static CalcResult endpoint_rename(void* context, std::string_view old_path,
                                      std::string_view new_path);
    static CalcResult endpoint_remove(void* context, std::string_view path);

    NetworkTime& network_time_;
    NetworkTime::Lease radio_;
    void* context_{};
    std::array<char, 129U> root_{};
    directory_page::ScopedCursor<Entry, files::maximum_relative_path> directory_cursor_{};
};

}  // namespace calc::app

#endif
