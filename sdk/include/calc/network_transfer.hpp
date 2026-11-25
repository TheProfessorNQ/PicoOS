#ifndef CALC_NETWORK_TRANSFER_HPP
#define CALC_NETWORK_TRANSFER_HPP

#include <calc/api.h>
#include <calc/network_export.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::network_transfer {

struct FileInfo {
    bool exists{};
    bool directory{};
    std::uint64_t size{};
};

using FileHandle = void*;

// Regular files matching this namespace are incomplete PicoOS exchange
// artifacts. Providers omit them from user-facing import enumeration. A
// directory with the same spelling is not reserved and must never be removed.
[[nodiscard]] constexpr bool reserved_staging_name(const std::string_view name) {
    constexpr std::string_view prefix = ".picoos-";
    constexpr std::string_view suffix = ".part";
    return name.size() > prefix.size() + suffix.size() &&
           name.substr(0U, prefix.size()) == prefix &&
           name.substr(name.size() - suffix.size()) == suffix;
}

// Fixed-memory file endpoint used by the resident exchange engine. An endpoint
// may be backed by FatFs, SMB2/3, or a deterministic host test double.
struct Endpoint {
    void* context{};
    CalcResult (*stat)(void*, std::string_view, FileInfo&){};
    CalcResult (*open_read)(void*, std::string_view, FileHandle&){};
    CalcResult (*open_write_new)(void*, std::string_view, FileHandle&){};
    CalcResult (*read)(void*, FileHandle, std::span<std::byte>, std::size_t&){};
    CalcResult (*write)(void*, FileHandle, std::span<const std::byte>, std::size_t&){};
    CalcResult (*flush)(void*, FileHandle){};
    // Null the handle only after ownership has actually ended. A failed close
    // may retain it for retry; consumers must not discard it or reuse the owner.
    CalcResult (*close)(void*, FileHandle&){};
    CalcResult (*rename)(void*, std::string_view, std::string_view){};
    CalcResult (*remove)(void*, std::string_view){};
};

// Copies one file between arbitrary endpoints in bounded 4 KiB steps. The
// destination is written to a caller-selected temporary name, flushed, closed,
// and renamed only after the entire source is durable. The final name is never
// overwritten and the temporary file is removed after failure or cancellation.
class CopyJob final {
public:
    static constexpr std::size_t transfer_chunk = 4U * 1024U;
    static constexpr std::size_t maximum_path = 320U;

    [[nodiscard]] CalcResult start(const Endpoint& source, std::string_view source_path,
                                   const Endpoint& destination,
                                   std::string_view final_path,
                                   std::string_view temporary_path);
    [[nodiscard]] CalcResult poll();
    [[nodiscard]] CalcResult cancel();
    [[nodiscard]] CalcResult release();
    [[nodiscard]] CalcResult reclaim();
    [[nodiscard]] CalcResult cleanup();

    [[nodiscard]] network_export::Status status() const { return job_.status(); }

private:
    [[nodiscard]] static bool valid(const Endpoint& endpoint);
    [[nodiscard]] static bool copy_path(std::string_view source,
                                        std::array<char, maximum_path + 1U>& destination,
                                        std::size_t& length);
    [[nodiscard]] std::string_view source_path() const;
    [[nodiscard]] std::string_view final_path() const;
    [[nodiscard]] std::string_view temporary_path() const;
    [[nodiscard]] CalcResult open_files();
    [[nodiscard]] CalcResult finish_transfer();
    [[nodiscard]] CalcResult fail(CalcResult reason);
    [[nodiscard]] CalcResult close_files();
    [[nodiscard]] CalcResult remove_temporary();
    void clear();

    Endpoint source_{};
    Endpoint destination_{};
    FileHandle source_file_{};
    FileHandle destination_file_{};
    bool owns_temporary_{};
    std::array<char, maximum_path + 1U> source_path_{};
    std::array<char, maximum_path + 1U> final_path_{};
    std::array<char, maximum_path + 1U> temporary_path_{};
    std::size_t source_path_length_{};
    std::size_t final_path_length_{};
    std::size_t temporary_path_length_{};
    std::array<std::byte, transfer_chunk> buffer_{};
    std::size_t buffer_size_{};
    std::size_t buffer_offset_{};
    network_export::Job job_{};
};

}  // namespace calc::network_transfer

#endif
