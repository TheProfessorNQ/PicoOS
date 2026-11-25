#include <calc/network_import.hpp>

#include <calc/scoped_path.hpp>

namespace calc::network_import {
namespace {

bool valid_component(const std::string_view component) {
    if (component.empty() || component.find('/') != std::string_view::npos) return false;
    std::array<char, files::maximum_scoped_path + 1U> scratch{};
    std::size_t length{};
    return files::make_scoped_path({}, component, scratch.data(), scratch.size(), length) ==
           files::ScopedPathError::none;
}

}  // namespace

void FilePicker::begin() {
    path_.reset();
    entries_ = {};
    entry_count_ = 0U;
    page_offset_ = 0U;
    selected_row_ = 0U;
    more_ = false;
    awaiting_page_ = true;
}

CalcResult FilePicker::set_page(const std::size_t offset,
                                const std::span<const Entry> entries,
                                const bool more) {
    if (!awaiting_page_ || offset != page_offset_ || entries.size() > entries_.size() ||
        (more && entries.empty())) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    for (std::size_t index = 0U; index < entries.size(); ++index) {
        const Entry& entry = entries[index];
        if (entry.length == 0U || entry.length > maximum_entry_name ||
            entry.name[entry.length] != '\0' || !valid_component(entry.view())) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        entries_[index] = entry;
    }
    entry_count_ = entries.size();
    more_ = more;
    awaiting_page_ = false;
    selected_row_ = 0U;
    return CALC_OK;
}

void FilePicker::move_previous() {
    const std::size_t count = row_count();
    if (awaiting_page_ || count == 0U) return;
    selected_row_ = selected_row_ == 0U ? count - 1U : selected_row_ - 1U;
}

void FilePicker::move_next() {
    const std::size_t count = row_count();
    if (awaiting_page_ || count == 0U) return;
    selected_row_ = (selected_row_ + 1U) % count;
}

PickerResult FilePicker::activate() {
    if (awaiting_page_) return {CALC_ERROR_WOULD_BLOCK, PickerAction::none, page_offset_, {}};
    if (row_count() == 0U)
        return {CALC_ERROR_INVALID_STATE, PickerAction::none, page_offset_, {}};
    const PickerRow selected = row(selected_row_);
    switch (selected.kind) {
        case PickerRowKind::parent:
            if (!path_.parent())
                return {CALC_ERROR_INVALID_STATE, PickerAction::none, page_offset_, {}};
            return request_page(0U);
        case PickerRowKind::directory: {
            const std::size_t index = selected_row_ - entry_row_begin();
            const CalcResult entered = path_.enter(entries_[index].view());
            if (entered != CALC_OK)
                return {entered, PickerAction::none, page_offset_, {}};
            return request_page(0U);
        }
        case PickerRowKind::file: {
            const std::size_t index = selected_row_ - entry_row_begin();
            return {CALC_OK, PickerAction::selected, page_offset_, entries_[index].view()};
        }
        case PickerRowKind::previous_page:
            return request_page(page_offset_ > picker_page_capacity
                                    ? page_offset_ - picker_page_capacity
                                    : 0U);
        case PickerRowKind::next_page:
            return request_page(page_offset_ + entry_count_);
    }
    return {CALC_ERROR_INVALID_STATE, PickerAction::none, page_offset_, {}};
}

PickerResult FilePicker::back() {
    if (awaiting_page_) return {CALC_ERROR_WOULD_BLOCK, PickerAction::none, page_offset_, {}};
    if (path_.at_root()) return {CALC_OK, PickerAction::cancelled, page_offset_, {}};
    static_cast<void>(path_.parent());
    return request_page(0U);
}

std::size_t FilePicker::row_count() const {
    if (awaiting_page_) return 0U;
    return (path_.at_root() ? 0U : 1U) + entry_count_ +
           (page_offset_ == 0U ? 0U : 1U) + (more_ ? 1U : 0U);
}

PickerRow FilePicker::row(const std::size_t index) const {
    if (awaiting_page_ || index >= row_count()) return {};
    if (!path_.at_root() && index == parent_row())
        return {PickerRowKind::parent, "..", 0U};
    const std::size_t begin = entry_row_begin();
    if (index >= begin && index < begin + entry_count_) {
        const Entry& entry = entries_[index - begin];
        return {entry.kind == EntryKind::directory ? PickerRowKind::directory
                                                   : PickerRowKind::file,
                entry.view(), entry.size};
    }
    if (page_offset_ != 0U && index == previous_page_row())
        return {PickerRowKind::previous_page, "Previous page", 0U};
    if (more_ && index == next_page_row())
        return {PickerRowKind::next_page, "Next page", 0U};
    return {};
}

std::size_t FilePicker::parent_row() const { return 0U; }

std::size_t FilePicker::entry_row_begin() const { return path_.at_root() ? 0U : 1U; }

std::size_t FilePicker::previous_page_row() const {
    return entry_row_begin() + entry_count_;
}

std::size_t FilePicker::next_page_row() const {
    return previous_page_row() + (page_offset_ == 0U ? 0U : 1U);
}

PickerResult FilePicker::request_page(const std::size_t offset) {
    page_offset_ = offset;
    entry_count_ = 0U;
    selected_row_ = 0U;
    more_ = false;
    awaiting_page_ = true;
    return {CALC_OK, PickerAction::reload, page_offset_, {}};
}

}  // namespace calc::network_import
