#ifndef CALC_FIRMWARE_APP_SD_EXCHANGE_PROVIDER_HPP
#define CALC_FIRMWARE_APP_SD_EXCHANGE_PROVIDER_HPP

#include <calc/network_import.hpp>
#include <calc/network_transfer.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

#include <ff.h>

namespace calc::app {

// OS-owned FatFs provider rooted at the public 0:/shared directory. It exposes
// confined enumeration and the internal transfer endpoint, never an arbitrary
// SD path to applications.
class SdExchangeProvider final {
public:
    [[nodiscard]] network_transfer::Endpoint endpoint();
    [[nodiscard]] CalcResult list(std::string_view relative, std::size_t offset,
                                  std::span<network_import::Entry> entries,
                                  std::size_t& count, bool& more,
                                  bool directories_only) const;
    [[nodiscard]] CalcResult reset();

private:
    static constexpr std::size_t maximum_open_files = 2U;
    static constexpr std::string_view root = "0:/shared";

    struct Slot {
        FIL file{};
        bool open{};
    };

    [[nodiscard]] CalcResult scoped(std::string_view relative,
                                    std::array<char, 337U>& path,
                                    bool allow_root = false) const;
    [[nodiscard]] Slot* allocate();
    static SdExchangeProvider& self(void* context);
    static CalcResult stat_file(void* context, std::string_view path,
                                network_transfer::FileInfo& info);
    static CalcResult open_read(void* context, std::string_view path,
                                network_transfer::FileHandle& file);
    static CalcResult open_write_new(void* context, std::string_view path,
                                     network_transfer::FileHandle& file);
    static CalcResult read(void* context, network_transfer::FileHandle file,
                           std::span<std::byte> destination, std::size_t& count);
    static CalcResult write(void* context, network_transfer::FileHandle file,
                            std::span<const std::byte> source, std::size_t& count);
    static CalcResult flush(void* context, network_transfer::FileHandle file);
    static CalcResult close(void* context, network_transfer::FileHandle& file);
    static CalcResult rename(void* context, std::string_view old_path,
                             std::string_view new_path);
    static CalcResult remove(void* context, std::string_view path);

    std::array<Slot, maximum_open_files> slots_{};
};

}  // namespace calc::app

#endif
