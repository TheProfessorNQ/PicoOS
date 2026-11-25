#include <calc/network_export.hpp>

#include <cstring>
#include <limits>

namespace calc::network_export {
namespace {

bool is_terminal(const State state) {
    return state == State::completed || state == State::failed || state == State::cancelled;
}

bool valid_relative(const std::string_view relative) {
    if (relative.empty()) return true;
    std::array<char, files::maximum_scoped_path + 1U> scratch{};
    std::size_t length{};
    return files::make_scoped_path({}, relative, scratch.data(), scratch.size(), length) ==
           files::ScopedPathError::none;
}

bool valid_component(const std::string_view component) {
    return !component.empty() && component.find('/') == std::string_view::npos &&
           valid_relative(component);
}

}  // namespace

CalcResult Job::begin(const std::uint64_t total_bytes) {
    if (status_.state != State::idle) return CALC_ERROR_INVALID_STATE;
    status_ = {State::connecting, CALC_ERROR_WOULD_BLOCK, 0U, total_bytes};
    return CALC_OK;
}

CalcResult Job::connected() {
    if (status_.state != State::connecting) return CALC_ERROR_INVALID_STATE;
    status_.state = State::transferring;
    return CALC_OK;
}

CalcResult Job::advance(const std::size_t bytes) {
    if (status_.state != State::transferring ||
        bytes > status_.bytes_total - status_.bytes_transferred) {
        return CALC_ERROR_INVALID_STATE;
    }
    status_.bytes_transferred += bytes;
    return CALC_OK;
}

CalcResult Job::begin_publish() {
    if (status_.state != State::transferring ||
        status_.bytes_transferred != status_.bytes_total) {
        return CALC_ERROR_INVALID_STATE;
    }
    status_.state = State::publishing;
    return CALC_OK;
}

CalcResult Job::complete() {
    if (status_.state != State::publishing) return CALC_ERROR_INVALID_STATE;
    status_.state = State::completed;
    status_.result = CALC_OK;
    return CALC_OK;
}

CalcResult Job::fail(const CalcResult result) {
    if (!active() || result >= CALC_OK) return CALC_ERROR_INVALID_ARGUMENT;
    status_.state = State::failed;
    status_.result = result;
    return CALC_OK;
}

CalcResult Job::cancel() {
    if (!active()) return CALC_ERROR_INVALID_STATE;
    status_.state = State::cancelled;
    status_.result = CALC_ERROR_EXIT_REQUESTED;
    return CALC_OK;
}

CalcResult Job::release() {
    if (!terminal()) return CALC_ERROR_INVALID_STATE;
    status_ = {};
    return CALC_OK;
}

void Job::reclaim() {
    status_ = {};
}

bool Job::active() const {
    return status_.state == State::connecting || status_.state == State::transferring ||
           status_.state == State::publishing;
}

bool Job::terminal() const {
    return is_terminal(status_.state);
}

CalcResult DestinationPath::set(const std::string_view relative) {
    if (!valid_relative(relative) || relative.size() > files::maximum_relative_path) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    if (!relative.empty()) std::memcpy(path_.data(), relative.data(), relative.size());
    length_ = relative.size();
    path_[length_] = '\0';
    return CALC_OK;
}

CalcResult DestinationPath::enter(const std::string_view component) {
    if (!valid_component(component)) return CALC_ERROR_INVALID_ARGUMENT;
    const std::size_t separator = length_ == 0U ? 0U : 1U;
    if (length_ > files::maximum_relative_path - separator ||
        component.size() > files::maximum_relative_path - length_ - separator) {
        return CALC_ERROR_NO_SPACE;
    }
    if (separator != 0U) path_[length_++] = '/';
    std::memcpy(path_.data() + length_, component.data(), component.size());
    length_ += component.size();
    path_[length_] = '\0';
    return CALC_OK;
}

bool DestinationPath::parent() {
    if (length_ == 0U) return false;
    while (length_ != 0U && path_[length_ - 1U] != '/') --length_;
    if (length_ != 0U) --length_;
    path_[length_] = '\0';
    return true;
}

void DestinationPath::reset() {
    length_ = 0U;
    path_[0] = '\0';
}

void FolderPicker::begin() {
    path_.reset();
    entry_count_ = 0U;
    page_offset_ = 0U;
    selected_row_ = 0U;
    more_ = false;
    awaiting_page_ = true;
}

CalcResult FolderPicker::set_page(const std::size_t offset,
                                  const std::span<const DirectoryEntry> entries,
                                  const bool more) {
    if (!awaiting_page_ || offset != page_offset_ || entries.size() > entries_.size() ||
        (more && entries.empty())) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    for (std::size_t index = 0U; index < entries.size(); ++index) {
        const DirectoryEntry& entry = entries[index];
        if (entry.length == 0U || entry.length > maximum_directory_name ||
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

void FolderPicker::move_previous() {
    const std::size_t count = row_count();
    if (awaiting_page_ || count == 0U) return;
    selected_row_ = selected_row_ == 0U ? count - 1U : selected_row_ - 1U;
}

void FolderPicker::move_next() {
    const std::size_t count = row_count();
    if (awaiting_page_ || count == 0U) return;
    selected_row_ = (selected_row_ + 1U) % count;
}

PickerResult FolderPicker::activate() {
    if (awaiting_page_) return {CALC_ERROR_WOULD_BLOCK, PickerAction::none, page_offset_};
    const PickerRow selected = row(selected_row_);
    switch (selected.kind) {
        case PickerRowKind::export_here:
            return {CALC_OK, PickerAction::export_here, page_offset_};
        case PickerRowKind::parent:
            if (!path_.parent()) return {CALC_ERROR_INVALID_STATE, PickerAction::none, page_offset_};
            return request_page(0U);
        case PickerRowKind::directory: {
            const std::size_t entry_index = selected_row_ - directory_row_begin();
            const CalcResult entered = path_.enter(entries_[entry_index].view());
            if (entered != CALC_OK) return {entered, PickerAction::none, page_offset_};
            return request_page(0U);
        }
        case PickerRowKind::previous_page:
            return request_page(page_offset_ > picker_page_capacity
                                    ? page_offset_ - picker_page_capacity
                                    : 0U);
        case PickerRowKind::next_page:
            return request_page(page_offset_ + entry_count_);
    }
    return {CALC_ERROR_INVALID_STATE, PickerAction::none, page_offset_};
}

PickerResult FolderPicker::back() {
    if (awaiting_page_) return {CALC_ERROR_WOULD_BLOCK, PickerAction::none, page_offset_};
    if (path_.at_root()) return {CALC_OK, PickerAction::cancelled, page_offset_};
    static_cast<void>(path_.parent());
    return request_page(0U);
}

std::size_t FolderPicker::row_count() const {
    if (awaiting_page_) return 0U;
    return 1U + (path_.at_root() ? 0U : 1U) + entry_count_ +
           (page_offset_ == 0U ? 0U : 1U) + (more_ ? 1U : 0U);
}

PickerRow FolderPicker::row(const std::size_t index) const {
    if (awaiting_page_ || index >= row_count()) return {};
    if (index == 0U) return {PickerRowKind::export_here, "Export here"};
    if (!path_.at_root() && index == parent_row()) return {PickerRowKind::parent, ".."};
    const std::size_t directory_begin = directory_row_begin();
    if (index >= directory_begin && index < directory_begin + entry_count_) {
        return {PickerRowKind::directory, entries_[index - directory_begin].view()};
    }
    if (page_offset_ != 0U && index == previous_page_row()) {
        return {PickerRowKind::previous_page, "Previous page"};
    }
    if (more_ && index == next_page_row()) return {PickerRowKind::next_page, "Next page"};
    return {};
}

std::size_t FolderPicker::parent_row() const { return 1U; }

std::size_t FolderPicker::directory_row_begin() const {
    return 1U + (path_.at_root() ? 0U : 1U);
}

std::size_t FolderPicker::previous_page_row() const {
    return directory_row_begin() + entry_count_;
}

std::size_t FolderPicker::next_page_row() const {
    return previous_page_row() + (page_offset_ == 0U ? 0U : 1U);
}

PickerResult FolderPicker::request_page(const std::size_t offset) {
    page_offset_ = offset;
    entry_count_ = 0U;
    selected_row_ = 0U;
    more_ = false;
    awaiting_page_ = true;
    return {CALC_OK, PickerAction::reload, page_offset_};
}

}  // namespace calc::network_export
