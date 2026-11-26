#pragma once
#include "app/usb_transfer.hpp"
#include <calc/atomic_file.hpp>
#include <ff.h>

namespace calc::app {
class UsbFileStore final : public usb_transfer::Store {
public:
    UsbFileStore() = default;
    UsbFileStore(const UsbFileStore&) = delete;
    UsbFileStore& operator=(const UsbFileStore&) = delete;
    ~UsbFileStore() override { static_cast<void>(close_transfer()); }
    bool recover() override;
    bool stat(const char*, std::uint32_t&) override;
    bool read(const char*, std::uint32_t, std::span<std::uint8_t>, std::size_t&) override;
    bool list(const char*, std::uint32_t, usb_transfer::Entry&, bool&) override;
    bool mkdir(const char*) override;
    bool remove_file(const char*) override;
    bool begin_upload() override;
    bool write(std::uint32_t, std::span<const std::uint8_t>) override;
    bool install_download(const char* source,const char* target,uint32_t size,const capp::Sha256Digest&);
    bool commit(const char*, std::uint32_t, const capp::Sha256Digest&) override;
    bool abort() override;
    [[nodiscard]] bool catalog_refresh_needed() const { return catalog_dirty_; }
    void acknowledge_catalog_refresh() { catalog_dirty_ = false; }
private:
    void note_catalog_change(std::string_view path);
    bool open_transfer(const char* full_path, bool writing);
    bool close_transfer();
    files::AtomicFileBackend atomic_backend(bool copy_stage = false);
    static bool exists(void*, std::string_view, bool&);
    static bool remove(void*, std::string_view);
    static bool rename(void*, std::string_view, std::string_view);
    static bool write_synced(void*, std::string_view, const void*, std::size_t);
    bool copy_stage_{};
    bool catalog_dirty_{};
    // A failed close of a temporary stack-owned FAT object cannot be retried
    // safely. Refuse further I/O until a cold restart rather than claim drain.
    bool close_fault_{};
    capp::Sha256Digest expected_copy_{};
    std::array<std::uint8_t, usb_transfer::chunk_size> buffer_{};
    std::array<std::uint8_t, usb_transfer::path_capacity + 32> journal_{};
    // One session-owned cursor: avoid rewalking a FAT chain for every chunk.
    FIL transfer_file_{};
    std::array<char, 340> transfer_path_{};
    bool transfer_open_{}, transfer_writing_{}, transfer_close_pending_{};
};
}
