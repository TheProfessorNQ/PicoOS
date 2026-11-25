#include <calc/launcher_model.hpp>

#include <algorithm>

namespace calc::launcher {

void Model::set_entries(const std::size_t folder_count, const std::size_t app_count) {
    entry_count_ = std::min(folder_count + app_count, maximum_entries);
    window_first_ = 0U;
    window_count_ = entry_count_;
    const std::size_t folders = std::min(folder_count, entry_count_);
    for (std::size_t index = 0; index < folders; ++index)
        entries_[index] = {EntryKind::folder, index};
    for (std::size_t index = folders; index < entry_count_; ++index)
        entries_[index] = {EntryKind::application, index - folders};
    if (count() == 0U) selected_ = 0U;
    else selected_ = std::min(selected_, count() - 1U);
}

void Model::set_entries(const std::span<const Selection> entries) {
    set_window(std::min(entries.size(), maximum_entries), 0U, entries);
}

void Model::set_window(const std::size_t total, const std::size_t first,
                       const std::span<const Selection> entries) {
    entry_count_ = total;
    window_first_ = std::min(first, total);
    window_count_ = std::min({entries.size(), maximum_entries, total - window_first_});
    std::copy_n(entries.begin(), window_count_, entries_.begin());
    if (count() == 0U) selected_ = 0U;
    else selected_ = std::min(selected_, count() - 1U);
}

void Model::set_view(const View view) {
    view_ = view;
}

void Model::select(const std::size_t index) {
    selected_ = count() == 0U ? 0U : std::min(index, count() - 1U);
}

void Model::move(const int column_delta, const int row_delta) {
    if (count() == 0U) return;
    const int delta = view_ == View::grid
                          ? column_delta + row_delta * static_cast<int>(columns)
                          : row_delta + column_delta * static_cast<int>(page_size());
    const auto candidate = static_cast<long long>(selected_) + delta;
    if (candidate < 0) selected_ = 0U;
    else selected_ = std::min(static_cast<std::size_t>(candidate), count() - 1U);
}

std::size_t Model::page_size() const {
    return view_ == View::grid ? grid_page_size : list_page_size;
}

std::size_t Model::page_count() const {
    return count() == 0U ? 1U : 1U + (count() - 1U) / page_size();
}

Selection Model::selection(const std::size_t combined_index) const {
    return combined_index >= window_first_ && combined_index - window_first_ < window_count_
        ? entries_[combined_index - window_first_] : Selection{};
}

}  // namespace calc::launcher
