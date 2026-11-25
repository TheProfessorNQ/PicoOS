#ifndef CALC_LAUNCHER_MODEL_HPP
#define CALC_LAUNCHER_MODEL_HPP

#include <array>
#include <cstddef>
#include <span>

namespace calc::launcher {

enum class EntryKind { settings, folder, application, none };
enum class View { grid, list };

struct Selection {
    EntryKind kind{EntryKind::none};
    std::size_t source_index{};
};

class Model final {
public:
    static constexpr std::size_t columns = 3U;
    static constexpr std::size_t rows = 2U;
    static constexpr std::size_t grid_page_size = columns * rows;
    static constexpr std::size_t list_page_size = 8U;
    // Capacity for small resident lists; paged catalogs keep their total count
    // separately and store only their current window here.
    static constexpr std::size_t maximum_entries = 33U;

    void set_entries(std::size_t folder_count, std::size_t app_count);
    void set_entries(std::span<const Selection> entries);
    // Navigation counts the full catalog; only this loaded window has entries.
    void set_window(std::size_t total, std::size_t first, std::span<const Selection> entries);
    void set_view(View view);
    void select(std::size_t index);
    void move(int column_delta, int row_delta);
    [[nodiscard]] std::size_t count() const { return entry_count_; }
    [[nodiscard]] std::size_t selected() const { return selected_; }
    [[nodiscard]] View view() const { return view_; }
    [[nodiscard]] std::size_t page_size() const;
    [[nodiscard]] std::size_t page() const { return selected_ / page_size(); }
    [[nodiscard]] std::size_t page_count() const;
    [[nodiscard]] std::size_t first_visible() const { return page() * page_size(); }
    [[nodiscard]] Selection selection(std::size_t combined_index) const;

private:
    std::array<Selection, maximum_entries> entries_{};
    std::size_t entry_count_{};
    std::size_t window_first_{};
    std::size_t window_count_{};
    std::size_t selected_{};
    View view_{View::grid};
};

}  // namespace calc::launcher

#endif
