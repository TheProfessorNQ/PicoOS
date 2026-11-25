#ifndef PICOOS_SIM_HOST_IMPORT_HPP
#define PICOOS_SIM_HOST_IMPORT_HPP

#include <calc/network_import.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace picoos::sim {

class HostImport final {
public:
    HostImport() = default;
    ~HostImport();
    HostImport(const HostImport&) = delete;
    HostImport& operator=(const HostImport&) = delete;

    [[nodiscard]] CalcResult begin(const std::filesystem::path& destination_root,
                                   const std::filesystem::path& remote_root);
    void end();

    [[nodiscard]] CalcResult list(std::string_view relative, std::size_t offset,
                                  std::span<calc::network_import::Entry> entries,
                                  std::size_t& count, bool& more) const;
    [[nodiscard]] CalcResult find_first_file(std::string& relative) const;
    [[nodiscard]] CalcResult start(std::string_view remote_relative,
                                   std::string_view local_directory);
    [[nodiscard]] CalcResult poll();
    [[nodiscard]] CalcResult cancel();
    [[nodiscard]] CalcResult release();

    [[nodiscard]] calc::network_import::Status status() const { return job_.status(); }
    [[nodiscard]] std::string_view local_path() const { return local_relative_; }
    void set_failure_after(std::uint64_t bytes) { failure_after_ = bytes; }
    void clear_failure() { failure_after_ = no_injected_failure; }

private:
    static constexpr std::uint64_t no_injected_failure = UINT64_MAX;
    static constexpr std::size_t transfer_chunk = 4U * 1024U;

    [[nodiscard]] CalcResult scoped_remote(std::string_view relative,
                                           std::filesystem::path& output) const;
    [[nodiscard]] CalcResult scoped_local_directory(std::string_view relative,
                                                    std::filesystem::path& output) const;
    [[nodiscard]] CalcResult validate_existing_path(const std::filesystem::path& root,
                                                    const std::filesystem::path& path) const;
    void close_files();
    void remove_temporary();
    [[nodiscard]] CalcResult fail(CalcResult result);

    std::filesystem::path destination_root_;
    std::filesystem::path remote_root_;
    std::filesystem::path final_path_;
    std::filesystem::path temporary_path_;
    std::string destination_root_utf8_;
    std::string remote_root_utf8_;
    std::string local_relative_;
    std::FILE* source_{};
    std::FILE* destination_{};
    std::uint64_t failure_after_{no_injected_failure};
    calc::network_import::Job job_{};
    bool active_{};
};

}  // namespace picoos::sim

#endif
