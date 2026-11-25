#ifndef CALC_NETWORK_EXPORT_HPP
#define CALC_NETWORK_EXPORT_HPP

#include <calc/api.h>
#include <calc/scoped_path.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <span>

namespace calc::network_export {

enum class State : std::uint32_t {
    idle,
    connecting,
    transferring,
    publishing,
    completed,
    failed,
    cancelled,
};

struct Status {
    State state{State::idle};
    CalcResult result{CALC_ERROR_INVALID_STATE};
    std::uint64_t bytes_transferred{};
    std::uint64_t bytes_total{};
};

class Job final {
public:
    [[nodiscard]] CalcResult begin(std::uint64_t total_bytes);
    [[nodiscard]] CalcResult connected();
    [[nodiscard]] CalcResult advance(std::size_t bytes);
    [[nodiscard]] CalcResult begin_publish();
    [[nodiscard]] CalcResult complete();
    [[nodiscard]] CalcResult fail(CalcResult result);
    [[nodiscard]] CalcResult cancel();
    [[nodiscard]] CalcResult release();
    void reclaim();

    [[nodiscard]] Status status() const { return status_; }
    [[nodiscard]] bool active() const;
    [[nodiscard]] bool terminal() const;

private:
    Status status_{};
};

/*
 * Relative directory selected by PicoOS's folder picker. Empty means the
 * configured export root. Components obey the same UTF-8/path rules as app
 * files and navigation can never move above that root.
 */
class DestinationPath final {
public:
    [[nodiscard]] CalcResult set(std::string_view relative);
    [[nodiscard]] CalcResult enter(std::string_view component);
    [[nodiscard]] bool parent();
    void reset();

    [[nodiscard]] std::string_view value() const { return {path_.data(), length_}; }
    [[nodiscard]] bool at_root() const { return length_ == 0U; }

private:
    std::array<char, files::maximum_relative_path + 1U> path_{};
    std::size_t length_{};
};

inline constexpr std::size_t maximum_directory_name = 96U;
inline constexpr std::size_t picker_page_capacity = 8U;

struct DirectoryEntry {
    std::array<char, maximum_directory_name + 1U> name{};
    std::size_t length{};

    [[nodiscard]] std::string_view view() const { return {name.data(), length}; }
};

enum class PickerRowKind : std::uint8_t {
    export_here,
    parent,
    directory,
    previous_page,
    next_page,
};

struct PickerRow {
    PickerRowKind kind{PickerRowKind::export_here};
    std::string_view label{};
};

enum class PickerAction : std::uint8_t {
    none,
    reload,
    export_here,
    cancelled,
};

struct PickerResult {
    CalcResult result{CALC_OK};
    PickerAction action{PickerAction::none};
    std::size_t offset{};
};

/*
 * Fixed-memory model for PicoOS's text destination browser. The provider owns
 * SMB enumeration; this model owns only path confinement, paging, selection,
 * and the explicit "Export here" decision.
 */
class FolderPicker final {
public:
    void begin();
    [[nodiscard]] CalcResult set_page(std::size_t offset,
                                      std::span<const DirectoryEntry> entries,
                                      bool more);
    void move_previous();
    void move_next();
    [[nodiscard]] PickerResult activate();
    [[nodiscard]] PickerResult back();

    [[nodiscard]] const DestinationPath& path() const { return path_; }
    [[nodiscard]] std::size_t page_offset() const { return page_offset_; }
    [[nodiscard]] bool awaiting_page() const { return awaiting_page_; }
    [[nodiscard]] std::size_t row_count() const;
    [[nodiscard]] std::size_t selected_row() const { return selected_row_; }
    [[nodiscard]] PickerRow row(std::size_t index) const;

private:
    [[nodiscard]] std::size_t parent_row() const;
    [[nodiscard]] std::size_t directory_row_begin() const;
    [[nodiscard]] std::size_t previous_page_row() const;
    [[nodiscard]] std::size_t next_page_row() const;
    [[nodiscard]] PickerResult request_page(std::size_t offset);

    DestinationPath path_{};
    std::array<DirectoryEntry, picker_page_capacity> entries_{};
    std::size_t entry_count_{};
    std::size_t page_offset_{};
    std::size_t selected_row_{};
    bool more_{};
    bool awaiting_page_{true};
};

}  // namespace calc::network_export

#endif
