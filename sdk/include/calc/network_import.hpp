#ifndef CALC_NETWORK_IMPORT_HPP
#define CALC_NETWORK_IMPORT_HPP

#include <calc/api.h>
#include <calc/network_export.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::network_import {

using State = network_export::State;
using Status = network_export::Status;
using Job = network_export::Job;
using SourcePath = network_export::DestinationPath;

inline constexpr std::size_t maximum_entry_name = 160U;
inline constexpr std::size_t picker_page_capacity = 8U;

enum class EntryKind : std::uint8_t { directory, file };

struct Entry {
    std::array<char, maximum_entry_name + 1U> name{};
    std::size_t length{};
    std::uint64_t size{};
    EntryKind kind{EntryKind::file};

    [[nodiscard]] std::string_view view() const { return {name.data(), length}; }
};

enum class PickerRowKind : std::uint8_t {
    parent,
    directory,
    file,
    previous_page,
    next_page,
};

struct PickerRow {
    PickerRowKind kind{PickerRowKind::file};
    std::string_view label{};
    std::uint64_t size{};
};

enum class PickerAction : std::uint8_t { none, reload, selected, cancelled };

struct PickerResult {
    CalcResult result{CALC_OK};
    PickerAction action{PickerAction::none};
    std::size_t offset{};
    std::string_view selected_name{};
};

class FilePicker final {
public:
    void begin();
    [[nodiscard]] CalcResult set_page(std::size_t offset,
                                      std::span<const Entry> entries,
                                      bool more);
    void move_previous();
    void move_next();
    [[nodiscard]] PickerResult activate();
    [[nodiscard]] PickerResult back();

    [[nodiscard]] const SourcePath& path() const { return path_; }
    [[nodiscard]] std::size_t page_offset() const { return page_offset_; }
    [[nodiscard]] bool awaiting_page() const { return awaiting_page_; }
    [[nodiscard]] std::size_t row_count() const;
    [[nodiscard]] std::size_t selected_row() const { return selected_row_; }
    [[nodiscard]] PickerRow row(std::size_t index) const;

private:
    [[nodiscard]] std::size_t parent_row() const;
    [[nodiscard]] std::size_t entry_row_begin() const;
    [[nodiscard]] std::size_t previous_page_row() const;
    [[nodiscard]] std::size_t next_page_row() const;
    [[nodiscard]] PickerResult request_page(std::size_t offset);

    SourcePath path_{};
    std::array<Entry, picker_page_capacity> entries_{};
    std::size_t entry_count_{};
    std::size_t page_offset_{};
    std::size_t selected_row_{};
    bool more_{};
    bool awaiting_page_{true};
};

}  // namespace calc::network_import

#endif
