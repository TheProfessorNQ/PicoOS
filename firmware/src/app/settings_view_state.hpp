#ifndef CALC_SETTINGS_VIEW_STATE_HPP
#define CALC_SETTINGS_VIEW_STATE_HPP

#include <array>
#include <cstddef>
#include <calc/settings_menu.hpp>

namespace calc::app {

// Track exactly what is on the physical Settings list, without a framebuffer.
class SettingsViewState final {
public:
    static constexpr std::size_t row_count = settings_menu::rows.size();
    using Text = std::array<char, 32>;
    enum class Paint { none, value, row };
    [[nodiscard]] bool list_visible() const { return background_valid_; }

    void invalidate() { valid_.fill(false); background_valid_ = false; hint_valid_ = false; }
    bool update_hint(std::string_view hint) {
        const bool changed = !hint_valid_ || hint_ != hint;
        hint_valid_ = true; hint_ = hint;
        return changed;
    }
    [[nodiscard]] bool begin_frame(std::size_t first = 0) {
        if (first != first_) { invalidate(); first_ = first; }
        const bool full = !background_valid_;
        background_valid_ = true;
        return full;
    }
    [[nodiscard]] Paint update(std::size_t row, const Text& value, bool selected) {
        if (row >= row_count || settings_menu::page_begin(row) != first_) return Paint::none;
        row -= first_;
        const Paint paint = !valid_[row] || selected_[row] != selected ? Paint::row
            : text_[row] != value ? Paint::value : Paint::none;
        text_[row] = value;
        selected_[row] = selected;
        valid_[row] = true;
        return paint;
    }
private:
    std::array<Text, settings_menu::first_page_rows> text_{};
    std::array<bool, settings_menu::first_page_rows> selected_{};
    std::array<bool, settings_menu::first_page_rows> valid_{};
    bool background_valid_{};
    std::size_t first_{};
    bool hint_valid_{};
    std::string_view hint_{};
};

// Apply edits to live settings immediately; commit once at an explicit boundary.
// Retain pending state on failure so a later close can retry instead of losing it.
class SettingsSaveState final {
public:
    void changed() { pending_ = true; }
    [[nodiscard]] bool failed() const { return failed_; }
    [[nodiscard]] bool pending() const { return pending_; }
    template<class Writer> bool flush(Writer&& writer) {
        if (!pending_) return true;
        failed_ = !writer();
        pending_ = failed_;
        return !failed_;
    }
private:
    bool pending_{};
    bool failed_{};
};
} // namespace calc::app
#endif
