#ifndef CALC_SYMBOL_GRID_HPP
#define CALC_SYMBOL_GRID_HPP

#include <calc/cpp.hpp>
#include <calc/font5x7.hpp>
#include <calc/font_symbols.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace calc::ui {

// Shared by Character Map and apps that insert symbols into an editor.
class SymbolGrid final {
public:
    explicit constexpr SymbolGrid(const std::uint32_t initial = font_symbols::degree) {
        for (std::size_t index = 0U; index < font_symbols::catalog.size(); ++index) {
            if (font_symbols::catalog[index].codepoint == initial) {
                selected_ = index;
                break;
            }
        }
    }

    [[nodiscard]] constexpr const font_symbols::SymbolInfo& selected() const {
        return font_symbols::catalog[selected_];
    }

    [[nodiscard]] constexpr bool move(const CalcKey key) {
        const auto previous = selected_;
        const auto first = category_start();
        const auto end = category_end();
        switch (key) {
            case CALC_KEY_LEFT: selected_ = selected_ == first ? end - 1U : selected_ - 1U; break;
            case CALC_KEY_RIGHT: selected_ = selected_ + 1U == end ? first : selected_ + 1U; break;
            case CALC_KEY_UP: selected_ = selected_ - first < columns ? first : selected_ - columns; break;
            case CALC_KEY_DOWN: selected_ = std::min(selected_ + columns, end - 1U); break;
            case CALC_KEY_TAB: selected_ = end == font_symbols::catalog.size() ? 0U : end; break;
            default: return false;
        }
        return selected_ != previous;
    }

    CalcResult draw(const sdk::Canvas& canvas, const int x, const int y,
                    const CalcColor background = dark) const {
        painted_ = false;
        return draw_updates(canvas, x, y, background);
    }

    // Retain only selection/placement, not pixels. Full draws restore the
    // grid footprint; ordinary movement replaces the old and new cells.
    CalcResult draw_updates(const sdk::Canvas& canvas, const int x, const int y,
                            const CalcColor background = dark) const {
        const auto first = category_start();
        const auto page = first + ((selected_ - first) / page_size) * page_size;
        const auto end = std::min(category_end(), page + page_size);
        const bool placed = painted_ && x == painted_x_ && y == painted_y_ &&
                            background == painted_background_;
        if (placed && selected_ == painted_selection_) return CALC_OK;
        const bool same_category = placed && selected().category ==
            font_symbols::catalog[painted_selection_].category;
        const bool same_page = same_category && page == painted_page_;
        CalcResult result = CALC_OK;
        if (!same_category) {
            result = canvas.rectangle(x, y, 300U, 7U, background);
            if (result == CALC_OK)
                result = canvas.text(x, y, font_symbols::category_name(selected().category), highlight);
        }
        for (std::size_t index = page; result == CALC_OK && index < page + page_size; ++index) {
            if (same_page && index != selected_ && index != painted_selection_) continue;
            const auto cell = index - page;
            const int left = x + static_cast<int>(cell % columns) * 38;
            const int top = y + 18 + static_cast<int>(cell / columns) * 42;
            const bool active = index == selected_;
            result = canvas.rectangle(left, top, 32U, 36U,
                index >= end ? background : active ? highlight : panel);
            if (result == CALC_OK && index < end) {
                char glyph[5]{};
                const auto length = font5x7::encode_utf8(font_symbols::catalog[index].codepoint, glyph);
                result = canvas.text(left + 7, top + 7, {glyph, length}, active ? dark : text, 3U);
            }
        }
        if (result == CALC_OK) {
            painted_ = true; painted_selection_ = selected_; painted_page_ = page;
            painted_x_ = x; painted_y_ = y;
            painted_background_ = background;
        } else painted_ = false;
        return result;
    }

    [[nodiscard]] constexpr std::size_t ordinal() const { return selected_ - category_start() + 1U; }
    [[nodiscard]] constexpr std::size_t count() const { return category_end() - category_start(); }

private:
    [[nodiscard]] constexpr std::size_t category_start() const {
        std::size_t first = selected_;
        while (first > 0U && font_symbols::catalog[first - 1U].category == selected().category) --first;
        return first;
    }

    [[nodiscard]] constexpr std::size_t category_end() const {
        std::size_t end = selected_ + 1U;
        while (end < font_symbols::catalog.size() &&
               font_symbols::catalog[end].category == selected().category) ++end;
        return end;
    }

    static constexpr std::size_t columns = 8U;
    static constexpr std::size_t page_size = columns * 2U;
    static constexpr CalcColor highlight = CALC_COLOR_RGB(255, 144, 61);
    static constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
    static constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
    static constexpr CalcColor dark = CALC_COLOR_RGB(8, 12, 22);
    std::size_t selected_{};
    mutable bool painted_{};
    mutable std::size_t painted_selection_{}, painted_page_{};
    mutable int painted_x_{}, painted_y_{};
    mutable CalcColor painted_background_{};
};

}  // namespace calc::ui

#endif
