#pragma once

#include <calc/sha256.hpp>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::usb_transfer {
inline constexpr std::size_t chunk_size = 512;
inline constexpr std::size_t path_capacity = 193;
inline constexpr std::uint32_t maximum_file_size = 4U * 1024U * 1024U;
// First revision deliberately accepts ASCII paths only. No raw FAT/volume access.
[[nodiscard]] bool allowed_path(std::string_view path, bool writing, bool directory = false);
[[nodiscard]] bool unhex(std::string_view input, std::span<std::uint8_t> output, std::size_t& count);
void hex(std::span<const std::uint8_t> input, std::span<char> output);

struct Entry { std::array<char, 256> name{}; std::uint32_t size{}; bool directory{}; };
enum class Test : std::uint8_t { none, pdf, files, resources, loader, print_default, print_cancel, clock, wifi_recover, transport, shared, transport_fast, print_capture, smb, psram_isolated, psram_off, psram, psram_shared, controller_rtc, controller_power, controller_sleep, shutdown };
constexpr std::uint32_t test_bit(Test test) { return 1U << static_cast<unsigned>(test); }
inline constexpr std::uint32_t storage_test_mask =
    test_bit(Test::files) | test_bit(Test::resources) | test_bit(Test::loader);
inline constexpr std::uint32_t file_exchange_test_mask = storage_test_mask |
    test_bit(Test::clock) | test_bit(Test::wifi_recover) |
    test_bit(Test::shared) | test_bit(Test::smb);
struct TestRequest { Test test{}; std::uint32_t token{}, sequence{}, utc_seconds{}; };
class Store {
public:
    virtual ~Store() = default;
    virtual bool recover() = 0;
    virtual bool stat(const char* path, std::uint32_t& size) = 0;
    virtual bool read(const char* path, std::uint32_t offset,
                      std::span<std::uint8_t> data, std::size_t& count) = 0;
    virtual bool list(const char* path, std::uint32_t index, Entry& entry, bool& end) = 0;
    virtual bool mkdir(const char* path) = 0;
    virtual bool remove_file(const char* path) = 0;
    virtual bool begin_upload() = 0;
    virtual bool write(std::uint32_t offset, std::span<const std::uint8_t> data) = 0;
    virtual bool commit(const char* target, std::uint32_t size,
                        const capp::Sha256Digest& digest) = 0;
    // True only after all transfer ownership and recovery work has ended.
    virtual bool abort() = 0;
};

// One shell-owned session; no commands are dispatched while a foreground app
// runs. Strict sequence numbers reject queued/replayed writes. The client must
// abort/reopen after a lost acknowledgement rather than blindly retrying.
class Session {
public:
    using Emit = void(*)(void*, const char*);
    Session(Store& store, Emit emit, void* context, std::uint32_t allowed_tests = 0)
        : store_(store), emit_(emit), context_(context), allowed_tests_(allowed_tests) {}
    void feed(char value, std::uint64_t now_ms, bool can_enter);
    // Call after polling input: synchronous SD work may outlast the idle period.
    // Only a sequenced request can refresh activity, never arbitrary input.
    void finish_poll(std::uint64_t now_ms);
    void tick(std::uint64_t now_ms, bool connected);
    bool cancel();
    [[nodiscard]] bool active() const { return active_; }
    [[nodiscard]] bool cleanup_pending() const { return cleanup_pending_; }
    [[nodiscard]] bool test_pending() const { return pending_test_.test != Test::none; }
    TestRequest take_test() { const auto request = pending_test_; pending_test_ = {}; return request; }
private:
    void dispatch(std::uint64_t now_ms, bool can_enter);
    void reply(bool ok, const char* body);
    bool abort_upload();
    bool path(std::string_view encoded, bool writing, bool directory = false);
    bool hash_file(const char* path, std::uint32_t size, capp::Sha256Digest& digest);
    Store& store_;
    Emit emit_{};
    void* context_{};
    std::uint32_t allowed_tests_{}; // Zero in ordinary firmware: never a general remote launcher.
    TestRequest pending_test_{};
    std::array<char, 1280> line_{};
    std::array<char, 1200> response_{};
    std::array<char, 1050> payload_{};
    std::array<std::uint8_t, chunk_size> bytes_{};
    std::array<char, path_capacity> path_{};
    std::array<char, path_capacity> upload_path_{};
    Entry entry_{};
    capp::Sha256 upload_hash_{};
    capp::Sha256Digest expected_hash_{};
    std::uint64_t last_activity_{}, frame_started_{};
    std::uint32_t token_{}, sequence_{}, expected_sequence_{}, upload_size_{}, offset_{};
    std::size_t length_{};
    bool active_{}, uploading_{}, discard_{}, request_completed_{}, cleanup_pending_{};
};
} // namespace calc::usb_transfer
