#ifndef PICOOS_SIM_HOST_EXPORT_HPP
#define PICOOS_SIM_HOST_EXPORT_HPP

#include <calc/network_export.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string_view>

namespace picoos::sim {

inline constexpr std::size_t maximum_export_filename = 160U;
using ExportDirectoryEntry = calc::network_export::DirectoryEntry;

class HostExport final {
public:
    HostExport() = default;
    ~HostExport();
    HostExport(const HostExport&) = delete;
    HostExport& operator=(const HostExport&) = delete;

    [[nodiscard]] CalcResult begin(const std::filesystem::path& source_root,
                                   const std::filesystem::path& export_root);
    void end();

    [[nodiscard]] CalcResult list_directories(
        std::string_view relative, std::size_t offset,
        std::span<ExportDirectoryEntry> entries, std::size_t& count, bool& more) const;
    [[nodiscard]] CalcResult start(std::string_view source_relative,
                                   std::string_view destination_directory,
                                   std::string_view proposed_filename);
    [[nodiscard]] CalcResult poll();
    [[nodiscard]] CalcResult cancel();
    [[nodiscard]] CalcResult release();

    [[nodiscard]] calc::network_export::Status status() const { return job_.status(); }
    void set_failure_after(std::uint64_t bytes) { failure_after_ = bytes; }
    void clear_failure() { failure_after_ = no_injected_failure; }

private:
    static constexpr std::uint64_t no_injected_failure = UINT64_MAX;
    static constexpr std::size_t transfer_chunk = 4U * 1024U;

    [[nodiscard]] CalcResult scoped_source(std::string_view relative,
                                           std::filesystem::path& output) const;
    [[nodiscard]] CalcResult scoped_directory(std::string_view relative,
                                              std::filesystem::path& output) const;
    [[nodiscard]] CalcResult validate_existing_path(const std::filesystem::path& root,
                                                    const std::filesystem::path& path) const;
    void close_files();
    void remove_temporary();
    [[nodiscard]] CalcResult fail(CalcResult result);

    std::filesystem::path source_root_;
    std::filesystem::path export_root_;
    std::filesystem::path final_path_;
    std::filesystem::path temporary_path_;
    std::string source_root_utf8_;
    std::string export_root_utf8_;
    std::FILE* source_{};
    std::FILE* destination_{};
    std::uint64_t failure_after_{no_injected_failure};
    calc::network_export::Job job_{};
    bool active_{};
};

}  // namespace picoos::sim

#endif
