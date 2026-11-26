#ifndef CALC_DATA_GRID_HPP
#define CALC_DATA_GRID_HPP

#include <calc/ui.hpp>

#include <span>

namespace calc::ui {

struct DataGridColumn {
    std::string_view heading;
    std::uint32_t width;
    bool editable{};
    bool align_right{};
};

struct DataGridSource {
    void* context{};
    std::string_view (*read)(void*, std::size_t row, std::size_t column){};
    bool (*write)(void*, std::size_t row, std::size_t column, std::string_view value){};
    CalcColor (*cell_foreground)(void*, std::size_t row, std::size_t column,
                                 CalcColor default_color){};
};

struct DataGridCell {
    std::size_t row{};
    std::size_t column{};
    constexpr bool operator==(const DataGridCell&) const = default;
};

template <std::size_t EditCapacity>
class DataGrid final : public Control {
public:
    DataGrid(const std::uint16_t id, const Rect bounds, const Style style = default_style)
        : Control(id, bounds, style), editor_(id, {}) {}

    void set_data(const std::size_t rows, const std::span<DataGridColumn> columns,
                  const DataGridSource source) {
        cancel_edit();
        columns_ = columns;
        source_ = source;
        rows_ = rows;
        selected_ = {};
        first_column_ = 0U;
        first_row_ = 0U;
        invalidate();
    }

    void set_row_count(const std::size_t rows) {
        if (rows == rows_) return;
        cancel_edit();
        rows_ = rows;
        selected_.row = rows == 0U ? 0U : std::min(selected_.row, rows - 1U);
        first_row_ = std::min(first_row_, selected_.row);
        invalidate();
    }

    bool set_column_width(const std::size_t column, const std::uint32_t pixels) {
        if (column >= columns_.size() || pixels == 0U) return false;
        columns_[column].width = pixels;
        invalidate();
        return true;
    }

    void set_row_height(const std::uint32_t pixels) {
        row_height_ = std::max<std::uint32_t>(3U, pixels);
        invalidate();
    }
    [[nodiscard]] bool focusable() const { return rows_ != 0U && !columns_.empty() && source_.read; }
    [[nodiscard]] DataGridCell selected_cell() const { return selected_; }
    [[nodiscard]] bool editing() const { return editing_; }
    [[nodiscard]] bool commit_rejected() const { return rejected_; }

    bool select_cell(const DataGridCell cell) {
        if (cell.row >= rows_ || cell.column >= columns_.size()) return false;
        if (selected_ != cell) cancel_edit();
        selected_ = cell;
        return true;
    }

    void set_focused(const bool value) {
        Control::set_focused(value);
        if (!focused()) cancel_edit();
    }

    // draw() is a complete repaint, including after an overlay or page change.
    CalcResult draw(const sdk::Canvas& canvas) const { return paint(canvas, false); }

    // Selection/editor updates use bounded damage, without a framebuffer.
    // External model changes must call invalidate_cell() or invalidate().
    CalcResult draw_updates(const sdk::Canvas& canvas) const { return paint(canvas, true); }

    void invalidate() const { painted_ = false; dirty_count_ = 0U; }
    void invalidate_cell(const DataGridCell cell) const {
        if (!painted_ || cell.row >= rows_ || cell.column >= columns_.size()) return;
        for (std::size_t i = 0U; i < dirty_count_; ++i)
            if (dirty_[i] == cell) return;
        if (dirty_count_ == dirty_.size()) { invalidate(); return; }
        dirty_[dirty_count_++] = cell;
    }

private:
    CalcResult paint(const sdk::Canvas& canvas, const bool incremental) const {
        if (!visible() || bounds().empty()) { invalidate(); return CALC_OK; }
        bool full = !incremental || !painted_ || !opaque() ||
                    painted_bounds_ != bounds() || painted_style_ != style() ||
                    painted_enabled_ != enabled();
        // A failed partial paint must retry completely next time.
        painted_ = false;
        CalcResult result = CALC_OK;
        if (width() <= 2U || height() <= 2U) {
            result = detail::fill_if_opaque(canvas, *this);
            return result == CALC_OK ? detail::frame(canvas, bounds(), border_for_state()) : result;
        }

        const std::uint32_t inner_width = width() - 2U;
        const std::uint32_t header_height = std::min(row_height_, height() - 2U);
        const auto body_rows = (height() - 2U - header_height) / row_height_;
        const auto shown_rows = std::min<std::size_t>(body_rows, rows_);
        const auto old_first_row = first_row_;
        const auto old_first_column = first_column_;
        if (shown_rows != 0U) {
            first_row_ = std::min({first_row_, selected_.row, rows_ - shown_rows});
            if (selected_.row - first_row_ >= shown_rows)
                first_row_ = selected_.row - shown_rows + 1U;
        }
        scroll_columns(inner_width);
        const bool vertical_scroll = old_first_row != first_row_;
        const bool bottom_up = shown_rows != 0U && vertical_scroll && first_row_ > old_first_row;
        const bool horizontal_scroll = old_first_column != first_column_;
        if (full) {
            result = detail::fill_if_opaque(canvas, *this);
            if (result != CALC_OK) return result;
        }
        if (full || painted_focused_ != focused()) {
            result = detail::frame(canvas, bounds(), border_for_state());
            if (result != CALC_OK) return result;
        }

        // Visit entire rows, newly exposed edge first. Vertical scrolling keeps
        // headers/frame intact and erases each cell immediately before painting.
        // Horizontal scrolling also replaces cells in place, including headings,
        // rather than blanking the entire grid before drawing any new content.
        // Both directions perform the same number of cell reads/display writes.
        const bool selection_dirty = painted_selected_ != selected_ || painted_focused_ != focused() ||
            painted_editing_ != editing_ || painted_rejected_ != rejected_ ||
            (editing_ && painted_editor_revision_ != editor_.revision());
        for (std::size_t pass = 0U; pass <= shown_rows; ++pass) {
        const bool header_pass = bottom_up ? pass == shown_rows : pass == 0U;
        const auto row = bottom_up ? shown_rows-1U-std::min(pass, shown_rows-1U)
                                   : (pass == 0U ? 0U : pass-1U);
        std::uint32_t offset{};
        for (std::size_t column = first_column_; column < columns_.size() && offset < inner_width;
             ++column) {
            const auto& definition = columns_[column];
            const auto cell_width = std::min(column_width(column), inner_width - offset);
            const auto left = x() + 1 + static_cast<std::int32_t>(offset);
            const Rect heading{left, y() + 1, cell_width, header_height};
            const bool heading_dirty = full || horizontal_scroll || ((painted_focused_ != focused() ||
                painted_selected_.column != selected_.column) &&
                (column == painted_selected_.column || column == selected_.column));
            if (header_pass && heading_dirty) {
                if (!full) result = erase_cell(canvas, heading);
                if (result != CALC_OK) return result;
                result = draw_cell(canvas, heading, definition.heading, false, focused() &&
                                   column == selected_.column ? style().accent : foreground_for_state());
                if (result != CALC_OK) return result;
                result = canvas.rectangle(left, heading.y + static_cast<std::int32_t>(header_height - 1U),
                                          cell_width, 1U, style().border);
                if (result != CALC_OK) return result;
                const auto line_x = left + static_cast<std::int32_t>(cell_width - 1U);
                result = canvas.rectangle(line_x, heading.y, 1U, header_height, style().border);
                if (result != CALC_OK) return result;
            }

            if (!header_pass && row < shown_rows && source_.read) {
                const auto model_row = first_row_ + row;
                const DataGridCell identity{model_row, column};
                bool dirty = full || vertical_scroll || horizontal_scroll || (selection_dirty &&
                    (identity == painted_selected_ || identity == selected_));
                for (std::size_t i = 0U; !dirty && i < dirty_count_; ++i)
                    dirty = dirty_[i] == identity;
                if (!dirty) { offset += cell_width; continue; }
                const Rect cell{left, heading.y + static_cast<std::int32_t>(header_height + row * row_height_),
                                cell_width, row_height_};
                const bool active = focused() && selected_ == DataGridCell{model_row, column};
                if (active && editing_ && cell.width >= 3U && text_fits_height(cell)) {
                    Style editor_style = style();
                    editor_style.padding = cell_padding(cell);
                    if (rejected_) editor_style.focus = style().accent;
                    editor_.set_bounds(cell);
                    editor_.set_style(editor_style);
                    editor_.set_focused(true);
                    result = editor_.draw(canvas);
                } else {
                    if (!full) result = erase_cell(canvas, cell);
                    if (result != CALC_OK) return result;
                    CalcColor cell_color = foreground_for_state();
                    if (enabled() && source_.cell_foreground)
                        cell_color = source_.cell_foreground(source_.context, model_row, column,
                                                             cell_color);
                    result = draw_cell(canvas, cell, source_.read(source_.context, model_row, column),
                                       definition.align_right, cell_color);
                    if (result == CALC_OK && active) {
                        result = detail::frame(canvas, cell, style().focus);
                    } else if (result == CALC_OK) {
                        result = canvas.rectangle(cell.x, cell.y + static_cast<std::int32_t>(row_height_ - 1U),
                                                  cell.width, 1U, style().border);
                        if (result == CALC_OK)
                            result = canvas.rectangle(cell.x + static_cast<std::int32_t>(cell.width - 1U),
                                                      cell.y, 1U, cell.height, style().border);
                    }
                }
                if (result != CALC_OK) return result;
            }
            offset += cell_width;
        }
        // A narrower final group of columns can expose blank space previously
        // occupied by cells. Clear only that row's uncovered tail, not the frame.
        if (!full && horizontal_scroll && offset < inner_width) {
            const auto top = header_pass ? y() + 1 :
                y() + 1 + static_cast<std::int32_t>(header_height + row * row_height_);
            result = erase_cell(canvas, {x() + 1 + static_cast<std::int32_t>(offset),
                top, inner_width - offset, header_pass ? header_height : row_height_});
            if (result != CALC_OK) return result;
        }
        }
        painted_bounds_ = bounds();
        painted_style_ = style();
        painted_selected_ = selected_;
        painted_focused_ = focused();
        painted_enabled_ = enabled();
        painted_editing_ = editing_;
        painted_rejected_ = rejected_;
        painted_editor_revision_ = editor_.revision();
        painted_ = true;
        dirty_count_ = 0U;
        return CALC_OK;
    }

    CalcResult erase_cell(const sdk::Canvas& canvas, const Rect cell) const {
        return opaque() ? canvas.rectangle(cell.x, cell.y, cell.width, cell.height,
                                          background_for_state()) : static_cast<CalcResult>(CALC_OK);
    }

public:
    [[nodiscard]] Action handle(const CalcInputEvent& event) {
        if (!focused() || !focusable()) return Action::ignored;
        if (event.type == CALC_INPUT_EVENT_TEXT) {
            if (!editable() || !detail::is_editable_codepoint(event.codepoint, false))
                return Action::ignored;
            if (!editing_) {
                editor_.clear();
                if (editor_.handle(event) != Action::changed) return Action::ignored;
                editing_ = true;
            } else if (editor_.handle(event) != Action::changed) {
                return Action::handled;
            }
            rejected_ = false;
            return Action::handled;
        }
        if (event.type != CALC_INPUT_EVENT_KEY_DOWN) return Action::ignored;
        if (editing_) return handle_edit(event);

        switch (event.key) {
            case CALC_KEY_LEFT: if (selected_.column != 0U) --selected_.column; break;
            case CALC_KEY_RIGHT: selected_.column = std::min(selected_.column + 1U, columns_.size() - 1U); break;
            case CALC_KEY_UP: move_row(false); break;
            case CALC_KEY_DOWN: move_row(true); break;
            case CALC_KEY_CONFIRM:
                if (!editable()) return Action::activated;
                move_row(true);
                break;
            case CALC_KEY_FUNCTION_2:
            case CALC_KEY_BACKSPACE: {
                if (!editable()) return Action::ignored;
                const auto value = current_value();
                if (event.key == CALC_KEY_BACKSPACE && value.empty()) return Action::ignored;
                if (!editor_.assign(value)) return Action::ignored;
                editing_ = true;
                if (event.key == CALC_KEY_BACKSPACE) static_cast<void>(editor_.handle(event));
                break;
            }
            default: return Action::ignored;
        }
        return Action::handled;
    }

private:
    [[nodiscard]] std::uint32_t column_width(const std::size_t column) const {
        return std::max<std::uint32_t>(1U, columns_[column].width);
    }

    void scroll_columns(const std::uint32_t available) const {
        first_column_ = std::min(first_column_, selected_.column);
        std::uint32_t remaining = available;
        std::size_t first = selected_.column;
        while (first > first_column_ && column_width(first) < remaining) {
            remaining -= column_width(first);
            --first;
        }
        if (first < selected_.column && column_width(first) > remaining) ++first;
        first_column_ = first;
    }

    [[nodiscard]] bool text_fits_height(const Rect area) const {
        const auto scale = style().text_scale;
        return scale != 0U && scale <= 16U && scale <= (area.height - 2U) / detail::glyph_height;
    }

    [[nodiscard]] std::uint32_t cell_padding(const Rect area) const {
        return std::clamp<std::uint32_t>(style().padding, 1U, (area.width - 1U) / 2U);
    }

    CalcResult draw_cell(const sdk::Canvas& canvas, const Rect area, const std::string_view value,
                         const bool align_right, const CalcColor color) const {
        if (area.width <= 2U || area.height <= 2U || !text_fits_height(area)) return CALC_OK;
        const auto padding = cell_padding(area);
        const auto scale = style().text_scale;
        const std::string_view line(value.data(), std::min(value.find_first_of("\r\n"), value.size()));
        const auto shown = detail::fitted(line, area, padding, scale);
        if (shown.empty()) return CALC_OK;
        auto left = padding;
        if (align_right) {
            left = area.width - padding;
            for (std::size_t offset = 0U; offset < shown.size();) {
                offset += font5x7::decode_utf8(shown.data() + offset, shown.size() - offset).bytes;
                left -= detail::character_advance * scale;
            }
        }
        return canvas.text(area.x + static_cast<std::int32_t>(left),
                           detail::text_y(area, scale), shown, color, scale);
    }

    [[nodiscard]] bool editable() const {
        return source_.write != nullptr && columns_[selected_.column].editable;
    }

    [[nodiscard]] std::string_view current_value() const {
        return source_.read(source_.context, selected_.row, selected_.column);
    }

    void move_row(const bool down) {
        if (down) selected_.row = std::min(selected_.row + 1U, rows_ - 1U);
        else if (selected_.row != 0U) --selected_.row;
    }

    void cancel_edit() { editing_ = rejected_ = false; }

    [[nodiscard]] Action handle_edit(const CalcInputEvent& event) {
        switch (event.key) {
            case CALC_KEY_BACK:
                if (editor_.handle(event) == Action::handled) return Action::handled;
                cancel_edit();
                return Action::handled;
            case CALC_KEY_TAB:
            case CALC_KEY_CONFIRM:
            case CALC_KEY_UP:
            case CALC_KEY_DOWN: {
                const bool changed = editor_.text() != current_value();
                if (changed && (!editable() || !source_.write(source_.context, selected_.row,
                                                               selected_.column, editor_.text()))) {
                    rejected_ = true;
                    return Action::handled;
                }
                if (changed) invalidate_cell(selected_);
                cancel_edit();
                if (event.key != CALC_KEY_TAB) move_row(event.key != CALC_KEY_UP);
                if (changed) return Action::changed;
                return event.key == CALC_KEY_TAB ? Action::ignored : Action::handled;
            }
            case CALC_KEY_LEFT:
            case CALC_KEY_RIGHT:
            case CALC_KEY_HOME:
            case CALC_KEY_END:
            case CALC_KEY_DELETE:
            case CALC_KEY_BACKSPACE:
                if (editor_.handle(event) == Action::changed) rejected_ = false;
                return Action::handled;
            default: return Action::ignored;
        }
    }

    std::span<DataGridColumn> columns_{};
    DataGridSource source_{};
    std::size_t rows_{};
    DataGridCell selected_{};
    mutable TextBox<EditCapacity> editor_;
    mutable std::size_t first_row_{};
    mutable std::size_t first_column_{};
    std::uint32_t row_height_{22U};
    bool editing_{};
    bool rejected_{};
    mutable bool painted_{};
    mutable bool painted_focused_{};
    mutable bool painted_enabled_{};
    mutable bool painted_editing_{};
    mutable bool painted_rejected_{};
    mutable std::uint32_t painted_editor_revision_{};
    mutable Rect painted_bounds_{};
    mutable Style painted_style_{};
    mutable DataGridCell painted_selected_{};
    mutable std::array<DataGridCell, 8U> dirty_{};
    mutable std::size_t dirty_count_{};
};

}  // namespace calc::ui

#endif
