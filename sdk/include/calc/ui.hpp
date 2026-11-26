#ifndef CALC_UI_HPP
#define CALC_UI_HPP

#include <calc/cpp.hpp>
#include <calc/clipped_canvas.hpp>
#include <calc/font5x7.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace calc::ui {

struct Rect {
    std::int32_t x{};
    std::int32_t y{};
    std::uint32_t width{};
    std::uint32_t height{};
    constexpr bool operator==(const Rect&) const = default;

    [[nodiscard]] constexpr bool empty() const { return width == 0U || height == 0U; }

    [[nodiscard]] constexpr bool contains(const std::int32_t point_x,
                                          const std::int32_t point_y) const {
        if (empty() || point_x < x || point_y < y) return false;
        return static_cast<std::uint64_t>(point_x - x) < width &&
               static_cast<std::uint64_t>(point_y - y) < height;
    }
};

struct Style {
    CalcColor foreground{CALC_COLOR_RGB(235, 239, 247)};
    CalcColor background{CALC_COLOR_RGB(24, 33, 54)};
    CalcColor border{CALC_COLOR_RGB(90, 105, 132)};
    CalcColor focus{CALC_COLOR_RGB(16, 108, 255)};
    CalcColor disabled_foreground{CALC_COLOR_RGB(111, 122, 142)};
    CalcColor disabled_background{CALC_COLOR_RGB(36, 42, 55)};
    CalcColor accent{CALC_COLOR_RGB(255, 112, 8)};
    std::uint32_t text_scale{1U};
    std::uint32_t padding{4U};
    constexpr bool operator==(const Style&) const = default;
};

inline constexpr Style default_style{};

enum class Action : std::uint8_t {
    ignored,
    handled,
    changed,
    activated,
    cancelled
};

struct EventResult {
    Action action{Action::ignored};
    std::uint16_t control_id{};
};

inline bool selection_shortcut(const CalcInputEvent& event) {
    return event.type == CALC_INPUT_EVENT_TEXT &&
           (event.modifiers & CALC_INPUT_MODIFIER_CONTROL) &&
           (event.codepoint == ' ' || event.codepoint == 'a' || event.codepoint == 'A');
}

inline bool typed_text(const CalcInputEvent& event) {
    return event.type == CALC_INPUT_EVENT_TEXT && !(event.modifiers & CALC_INPUT_MODIFIER_CONTROL);
}

// An explicit editing gesture cancels a field's "replace default on first typing" behavior.
inline bool editing_gesture(const CalcInputEvent& event) {
    if (selection_shortcut(event)) return true;
    if (event.type != CALC_INPUT_EVENT_KEY_DOWN) return false;
    return event.key == CALC_KEY_BACKSPACE || event.key == CALC_KEY_DELETE ||
           event.key == CALC_KEY_HOME || event.key == CALC_KEY_END ||
           event.key == CALC_KEY_LEFT || event.key == CALC_KEY_RIGHT;
}

class Control {
public:
    constexpr Control(const std::uint16_t id, const Rect bounds,
                      const Style style = default_style)
        : id_(id), bounds_(bounds), style_(style) {}

    [[nodiscard]] constexpr std::uint16_t id() const { return id_; }
    [[nodiscard]] constexpr Rect bounds() const { return bounds_; }
    [[nodiscard]] constexpr std::int32_t x() const { return bounds_.x; }
    [[nodiscard]] constexpr std::int32_t y() const { return bounds_.y; }
    [[nodiscard]] constexpr std::uint32_t width() const { return bounds_.width; }
    [[nodiscard]] constexpr std::uint32_t height() const { return bounds_.height; }
    [[nodiscard]] constexpr const Style& style() const { return style_; }
    [[nodiscard]] constexpr bool visible() const { return visible_; }
    [[nodiscard]] constexpr bool enabled() const { return enabled_; }
    [[nodiscard]] constexpr bool focused() const { return focused_; }
    [[nodiscard]] constexpr bool opaque() const { return opaque_; }
    [[nodiscard]] constexpr bool advance_focus_on_activation() const { return false; }

    [[nodiscard]] constexpr std::uint32_t revision() const { return revision_; }
    constexpr void invalidate() const { ++revision_; full_damage_ = true; damage_count_ = 0U; }
    // Screen-relative damage, retained until a Form successfully completes the
    // entire update. Overflow falls back to the full control; no heap/framebuffer.
    constexpr void invalidate(const Rect area) const {
        if (area.empty()) return;
        ++revision_;
        if (full_damage_) return;
        for (std::size_t i = 0; i < damage_count_; ++i)
            if (damage_[i] == area) return;
        if (damage_count_ < damage_.size()) { damage_[damage_count_++] = area; return; }
        invalidate();
    }
    [[nodiscard]] constexpr std::span<const Rect> damage() const {
        return {damage_.data(), damage_count_};
    }
    [[nodiscard]] constexpr bool full_damage() const { return full_damage_; }
    constexpr void acknowledge_paint() const { full_damage_ = false; damage_count_ = 0U; }
    constexpr void set_id(const std::uint16_t value) { change(id_, value); }
    constexpr void set_bounds(const Rect value) { change(bounds_, value); }
    constexpr void set_position(const std::int32_t x, const std::int32_t y) {
        set_bounds({x, y, width(), height()});
    }
    constexpr void set_size(const std::uint32_t width, const std::uint32_t height) {
        set_bounds({x(), y(), width, height});
    }
    constexpr void set_style(const Style value) { change(style_, value); }
    constexpr void set_foreground(const CalcColor value) { change(style_.foreground, value); }
    constexpr void set_background(const CalcColor value) { change(style_.background, value); }
    constexpr void set_border_color(const CalcColor value) { change(style_.border, value); }
    constexpr void set_focus_color(const CalcColor value) { change(style_.focus, value); }
    constexpr void set_visible(const bool value) {
        change(visible_, value);
        if (!value) change(focused_, false);
    }
    constexpr void set_enabled(const bool value) {
        change(enabled_, value);
        if (!value) change(focused_, false);
    }
    constexpr void set_focused(const bool value) { change(focused_, value && enabled_ && visible_); }
    constexpr void set_opaque(const bool value) { change(opaque_, value); }

protected:
    constexpr void invalidate_frame() const {
        if (bounds().empty()) return;
        invalidate({x(), y(), width(), 1U});
        invalidate({x(), y() + static_cast<std::int32_t>(height()-1U), width(), 1U});
        if (height() > 2U) {
            invalidate({x(), y()+1, 1U, height()-2U});
            invalidate({x()+static_cast<std::int32_t>(width()-1U), y()+1, 1U, height()-2U});
        }
    }
    constexpr void focus_frame(const bool value) {
        const bool next = value && enabled_ && visible_;
        if (next != focused_) { focused_ = next; invalidate_frame(); }
    }
    constexpr void focus_area(const bool value, const Rect area) {
        const bool next = value && enabled_ && visible_;
        if (next != focused_) { focused_ = next; invalidate(area); }
    }
    template <typename T> constexpr void change(T& target, const T& value) {
        if (target != value) { target = value; invalidate(); }
    }
    [[nodiscard]] constexpr CalcColor foreground_for_state() const {
        return enabled_ ? style_.foreground : style_.disabled_foreground;
    }
    [[nodiscard]] constexpr CalcColor background_for_state() const {
        return enabled_ ? style_.background : style_.disabled_background;
    }
    [[nodiscard]] constexpr CalcColor border_for_state() const {
        return focused_ && enabled_ ? style_.focus : style_.border;
    }

private:
    mutable std::array<Rect, 6U> damage_{};
    mutable std::size_t damage_count_{};
    mutable bool full_damage_{};
    mutable std::uint32_t revision_{};
    std::uint16_t id_{};
    Rect bounds_{};
    Style style_{};
    bool visible_{true};
    bool enabled_{true};
    bool focused_{};
    bool opaque_{true};
};

namespace detail {

// Simulator and firmware both render this exact shared font contract.
inline constexpr std::uint32_t glyph_width = font5x7::glyph_width;
inline constexpr std::uint32_t glyph_height = font5x7::glyph_height;
inline constexpr std::uint32_t character_advance = font5x7::character_advance;
inline constexpr std::uint32_t multiline_advance = 10U;

inline CalcResult frame(const sdk::Canvas& canvas, const Rect bounds,
                        const CalcColor color) {
    if (bounds.empty()) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult result = canvas.rectangle(bounds.x, bounds.y, bounds.width, 1U, color);
    if (result != CALC_OK) return result;
    if (bounds.height > 1U) {
        result = canvas.rectangle(bounds.x, bounds.y + static_cast<std::int32_t>(bounds.height - 1U),
                                  bounds.width, 1U, color);
        if (result != CALC_OK) return result;
    }
    result = canvas.rectangle(bounds.x, bounds.y, 1U, bounds.height, color);
    if (result != CALC_OK) return result;
    if (bounds.width > 1U)
        result = canvas.rectangle(bounds.x + static_cast<std::int32_t>(bounds.width - 1U),
                                  bounds.y, 1U, bounds.height, color);
    return result;
}

inline std::int32_t text_y(const Rect bounds, const std::uint32_t scale) {
    const std::uint32_t rendered_height = glyph_height * scale;
    const std::uint32_t offset = bounds.height > rendered_height
                                     ? (bounds.height - rendered_height) / 2U : 0U;
    return bounds.y + static_cast<std::int32_t>(offset);
}

inline std::size_t fitting_characters(const Rect bounds, const std::uint32_t padding,
                                      const std::uint32_t scale) {
    if (scale == 0U || bounds.width <= padding * 2U) return 0U;
    return (bounds.width - padding * 2U) / (character_advance * scale);
}

inline std::string_view fitted(const std::string_view text, const Rect bounds,
                               const std::uint32_t padding, const std::uint32_t scale) {
    return {text.data(), font5x7::byte_count_for_glyphs(
                             text.data(), text.size(),
                             fitting_characters(bounds, padding, scale))};
}

inline bool is_editable_codepoint(std::uint32_t value, bool multiline) {
    return (value >= 0x20U && value <= 0x7eU) ||
           (multiline && value == '\n') ||
           (value >= 0xa0U && value <= 0x10ffffU &&
            (value < 0xd800U || value > 0xdfffU));
}

inline bool is_editable_text(std::string_view text, bool multiline) {
    for (std::size_t offset = 0U; offset < text.size();) {
        const auto decoded = font5x7::decode_utf8(text.data() + offset, text.size() - offset);
        if (!decoded.valid || !is_editable_codepoint(decoded.codepoint, multiline)) return false;
        offset += decoded.bytes;
    }
    return true;
}

inline std::size_t previous_character(std::string_view text, std::size_t offset) {
    while (offset != 0U) {
        --offset;
        if ((static_cast<unsigned char>(text[offset]) & 0xc0U) != 0x80U) break;
    }
    return offset;
}

struct TextRange {
    std::size_t begin{}, end{};
    bool operator==(const TextRange&) const = default;
    bool empty() const { return begin == end; }
    TextRange changed_span(TextRange other) const {
        if (begin == other.begin) return {std::min(end,other.end),std::max(end,other.end)};
        if (end == other.end) return {std::min(begin,other.begin),std::max(begin,other.begin)};
        return {std::min(begin,other.begin),std::max(end,other.end)};
    }
};

// Offsets are byte boundaries. The caret is the moving end of the selection.
class Selection {
public:
    TextRange range(std::size_t cursor) const {
        return {std::min(anchor_, cursor), std::max(anchor_, cursor)};
    }
    void reset(std::size_t cursor) { anchor_ = cursor; marking_ = false; }

    Action navigate(const CalcInputEvent& event, std::string_view text, std::size_t& cursor) {
        const bool ctrl = (event.modifiers & CALC_INPUT_MODIFIER_CONTROL) != 0U;
        if (selection_shortcut(event)) {
            if (event.codepoint == ' ') {
                if (!marking_) anchor_ = cursor;
                marking_ = !marking_;
                return Action::handled;
            }
            if (event.codepoint == 'a' || event.codepoint == 'A') {
                reset(0); cursor = text.size();
                return Action::handled;
            }
        }
        if (event.type != CALC_INPUT_EVENT_KEY_DOWN) return Action::ignored;
        const auto selected = range(cursor);
        if (event.key == CALC_KEY_BACK && (!selected.empty() || marking_)) {
            reset(cursor);
            return Action::handled;
        }
        const bool left = event.key == CALC_KEY_LEFT, right = event.key == CALC_KEY_RIGHT;
        if (!left && !right && event.key != CALC_KEY_HOME && event.key != CALC_KEY_END)
            return Action::ignored;
        // Physical Home/End carry Shift from their printed second-function labels.
        const bool extend = marking_ || ((left || right) && (event.modifiers & CALC_INPUT_MODIFIER_SHIFT));
        if (event.key == CALC_KEY_HOME || (ctrl && left)) {
            while (cursor && text[cursor-1] != '\n') --cursor;
        } else if (event.key == CALC_KEY_END || (ctrl && right)) {
            while (cursor < text.size() && text[cursor] != '\n') ++cursor;
        } else if (!extend && !selected.empty()) {
            cursor = left ? selected.begin : selected.end;
        } else if (left) {
            cursor = previous_character(text, cursor);
        } else if (cursor < text.size()) {
            cursor += font5x7::decode_utf8(text.data()+cursor, text.size()-cursor).bytes;
        }
        if (!extend) reset(cursor);
        return Action::handled;
    }

    void vertical(std::size_t cursor, std::uint32_t modifiers) {
        if (!marking_ && !(modifiers & CALC_INPUT_MODIFIER_SHIFT)) reset(cursor);
    }

    bool replace(char* bytes, std::size_t capacity, std::size_t& size, std::size_t& cursor,
                 std::string_view replacement) {
        const auto span = range(cursor);
        const auto kept = size - (span.end - span.begin);
        if (replacement.size() > capacity - kept) return false;
        auto* tail = bytes + span.begin + replacement.size();
        if (tail > bytes + span.end)
            std::move_backward(bytes + span.end, bytes + size, tail + (size - span.end));
        else if (tail < bytes + span.end)
            std::move(bytes + span.end, bytes + size, tail);
        std::copy(replacement.begin(), replacement.end(), bytes + span.begin);
        size = kept + replacement.size();
        cursor = span.begin + replacement.size();
        bytes[size] = '\0';
        reset(cursor);
        return true;
    }

    bool erase(char* bytes, std::size_t capacity, std::size_t& size, std::size_t& cursor, bool forward) {
        if (range(cursor).empty()) {
            if (forward && cursor < size)
                anchor_ = cursor + font5x7::decode_utf8(bytes+cursor, size-cursor).bytes;
            else if (!forward && cursor)
                anchor_ = previous_character({bytes,size},cursor);
            else return false;
        }
        return replace(bytes,capacity,size,cursor,{});
    }
private:
    std::size_t anchor_{};
    bool marking_{};
};

inline std::size_t glyphs(std::string_view text) {
    return std::count_if(text.begin(),text.end(),[](unsigned char c) { return (c & 0xc0U) != 0x80U; });
}

inline CalcResult highlight(const sdk::Canvas& canvas, TextRange range, std::size_t start,
                            std::string_view shown, int x, int y, unsigned scale, CalcColor color) {
    const auto first = std::max(range.begin, start);
    const auto last = std::min(range.end, start + shown.size());
    if (first >= last) return CALC_OK;
    const auto cell = character_advance * scale;
    return canvas.rectangle(x + static_cast<int>(glyphs({shown.data(), first-start})*cell), y,
        static_cast<unsigned>(glyphs({shown.data()+first-start,last-first})*cell), glyph_height*scale, color);
}

inline CalcResult fill_if_opaque(const sdk::Canvas& canvas, const Control& control) {
    if (!control.visible() || !control.opaque()) return CALC_OK;
    const CalcColor color = control.enabled() ? control.style().background
                                               : control.style().disabled_background;
    return canvas.rectangle(control.x(), control.y(), control.width(), control.height(), color);
}

}  // namespace detail

class Panel final : public Control {
public:
    using Control::Control;

    [[nodiscard]] constexpr bool focusable() const { return false; }
    CalcResult draw(const sdk::Canvas& canvas) const {
        if (!visible()) return CALC_OK;
        CalcResult result = detail::fill_if_opaque(canvas, *this);
        if (result != CALC_OK) return result;
        return detail::frame(canvas, bounds(), border_for_state());
    }
    [[nodiscard]] constexpr Action handle(const CalcInputEvent&) { return Action::ignored; }
};

class Label final : public Control {
public:
    Label(const std::uint16_t id, const Rect bounds, const std::string_view text,
          const Style style = default_style)
        : Control(id, bounds, style), text_(text) {
        set_opaque(false);
    }

    [[nodiscard]] constexpr bool focusable() const { return false; }
    [[nodiscard]] constexpr std::string_view text() const { return text_; }
    void set_text(const std::string_view value) {
        text_ = value;
        invalidate({x(), detail::text_y(bounds(),style().text_scale), width(), detail::glyph_height*style().text_scale});
    }

    CalcResult draw(const sdk::Canvas& canvas) const {
        if (!visible()) return CALC_OK;
        CalcResult result = detail::fill_if_opaque(canvas, *this);
        if (result != CALC_OK) return result;
        const auto shown = detail::fitted(text_, bounds(), style().padding, style().text_scale);
        // An empty label still lets Form restore its old text footprint, but
        // must not forward a null string_view buffer to the display API.
        if (shown.empty()) return CALC_OK;
        return canvas.text(x() + static_cast<std::int32_t>(style().padding),
                           detail::text_y(bounds(), style().text_scale), shown,
                           foreground_for_state(), style().text_scale);
    }
    [[nodiscard]] constexpr Action handle(const CalcInputEvent&) { return Action::ignored; }

private:
    std::string_view text_{};
};

class Button final : public Control {
public:
    Button(const std::uint16_t id, const Rect bounds, const std::string_view text,
           const Style style = default_style)
        : Control(id, bounds, style), text_(text) {}

    [[nodiscard]] constexpr bool focusable() const { return true; }
    [[nodiscard]] constexpr std::string_view text() const { return text_; }
    void set_text(const std::string_view value) {
        text_ = value;
        invalidate({x(), detail::text_y(bounds(),style().text_scale), width(), detail::glyph_height*style().text_scale});
    }
    constexpr void set_focused(const bool value) { focus_frame(value); }

    CalcResult draw(const sdk::Canvas& canvas) const {
        if (!visible()) return CALC_OK;
        CalcResult result = detail::fill_if_opaque(canvas, *this);
        if (result != CALC_OK) return result;
        result = detail::frame(canvas, bounds(), border_for_state());
        if (result != CALC_OK) return result;
        const auto shown = detail::fitted(text_, bounds(), style().padding, style().text_scale);
        return canvas.text(x() + static_cast<std::int32_t>(style().padding),
                           detail::text_y(bounds(), style().text_scale), shown,
                           foreground_for_state(), style().text_scale);
    }

    [[nodiscard]] constexpr Action handle(const CalcInputEvent& event) {
        if (!enabled() || !visible() || event.type != CALC_INPUT_EVENT_KEY_DOWN)
            return Action::ignored;
        return event.key == CALC_KEY_CONFIRM ? Action::activated : Action::ignored;
    }

private:
    std::string_view text_{};
};

class CheckBox final : public Control {
public:
    CheckBox(const std::uint16_t id, const Rect bounds, const std::string_view text,
             const bool checked = false, const Style style = default_style)
        : Control(id, bounds, style), text_(text), checked_(checked) {}

    [[nodiscard]] constexpr bool focusable() const { return true; }
    [[nodiscard]] constexpr bool checked() const { return checked_; }
    [[nodiscard]] constexpr std::string_view text() const { return text_; }
    constexpr void set_checked(const bool value) {
        if (checked_ != value) { checked_ = value; invalidate(box_bounds()); }
    }
    constexpr void set_focused(const bool value) {
        focus_area(value, box_bounds());
    }
    [[nodiscard]] constexpr Rect box_bounds() const {
        const auto side = std::min<std::uint32_t>(12U, height());
        return {x(), y()+static_cast<std::int32_t>((height()-side)/2U), side, side};
    }
    constexpr void toggle() { set_checked(!checked_); }
    void set_text(const std::string_view value) {
        text_ = value;
        const auto offset = box_bounds().width+style().padding;
        if (width() > offset) invalidate({x()+static_cast<std::int32_t>(offset),
            detail::text_y(bounds(),style().text_scale), width()-offset, detail::glyph_height*style().text_scale});
    }

    CalcResult draw(const sdk::Canvas& canvas) const {
        if (!visible()) return CALC_OK;
        CalcResult result = detail::fill_if_opaque(canvas, *this);
        if (result != CALC_OK) return result;
        const std::uint32_t box_size = std::min<std::uint32_t>(12U, height());
        const Rect box{x(), y() + static_cast<std::int32_t>((height() - box_size) / 2U),
                       box_size, box_size};
        result = detail::frame(canvas, box, border_for_state());
        if (result != CALC_OK) return result;
        if (checked_) {
            result = canvas.text(box.x + 3, detail::text_y(box, 1U), "X",
                                 enabled() ? style().accent : style().disabled_foreground, 1U);
            if (result != CALC_OK) return result;
        }
        const std::uint32_t label_offset = box_size + style().padding;
        if (width() <= label_offset) return CALC_OK;
        const Rect label_bounds{x() + static_cast<std::int32_t>(label_offset), y(),
                                width() - label_offset, height()};
        const auto shown = detail::fitted(text_, label_bounds, 0U, style().text_scale);
        return canvas.text(label_bounds.x, detail::text_y(label_bounds, style().text_scale), shown,
                           foreground_for_state(), style().text_scale);
    }

    [[nodiscard]] constexpr Action handle(const CalcInputEvent& event) {
        const bool confirm = event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                             event.key == CALC_KEY_CONFIRM;
        const bool space = event.type == CALC_INPUT_EVENT_TEXT && event.codepoint == ' ' &&
            (event.modifiers & (CALC_INPUT_MODIFIER_ALT | CALC_INPUT_MODIFIER_CONTROL)) == 0U;
        if (!enabled() || !visible() || (!confirm && !space))
            return Action::ignored;
        toggle();
        return Action::changed;
    }

private:
    std::string_view text_{};
    bool checked_{};
};

template <std::size_t Capacity>
class TextBox final : public Control {
public:
    static_assert(Capacity > 0U);

    TextBox(const std::uint16_t id, const Rect bounds, const std::string_view placeholder = {},
            const Style style = default_style)
        : Control(id, bounds, style), placeholder_(placeholder) {}

    [[nodiscard]] constexpr bool focusable() const { return true; }
    [[nodiscard]] constexpr bool advance_focus_on_activation() const { return true; }
    void set_focused(bool value) {
        const auto old = view();
        const auto was = focused();
        focus_frame(value);
        if (was == focused()) return;
        if (old.start != view().start) invalidate(text_bounds());
        else invalidate(caret_bounds(was ? old.column : view().column));
    }
    [[nodiscard]] std::string_view text() const { return {bytes_.data(), size_}; }
    [[nodiscard]] constexpr std::string_view placeholder() const { return placeholder_; }
    [[nodiscard]] detail::TextRange selection() const { return selection_.range(cursor_); }
    [[nodiscard]] bool empty() const { return size_ == 0U; }
    [[nodiscard]] bool assign(const std::string_view value) {
        if (value.size() > Capacity || !detail::is_editable_text(value, false)) return false;
        if (!selection().empty() || value != text() || cursor_ != value.size()) invalidate(text_bounds());
        std::copy(value.begin(), value.end(), bytes_.begin());
        size_ = cursor_ = value.size();
        selection_.reset(cursor_);
        bytes_[size_] = '\0';
        return true;
    }
    std::size_t cursor() const { return cursor_; }
    void clear() {
        if (size_ != 0U || cursor_ != 0U) invalidate(text_bounds());
        size_ = cursor_ = 0U;
        selection_.reset(cursor_);
        bytes_[0] = '\0';
    }
    void set_placeholder(const std::string_view value) { placeholder_ = value; if (empty()) invalidate(text_bounds()); }

    CalcResult draw(const sdk::Canvas& canvas) const {
        if (!visible()) return CALC_OK;
        CalcResult result = detail::fill_if_opaque(canvas, *this);
        if (result != CALC_OK) return result;
        result = detail::frame(canvas, bounds(), border_for_state());
        if (result != CALC_OK) return result;
        const bool showing_placeholder = empty();
        const auto content = text();
        const auto columns = detail::fitting_characters(bounds(), style().padding,
                                                         style().text_scale);
        std::size_t start = focused() ? cursor_ : 0U;
        std::size_t cursor_column{};
        while (start != 0U && cursor_column < columns) {
            start = detail::previous_character(content, start);
            ++cursor_column;
        }
        const auto source = showing_placeholder ? placeholder_
            : std::string_view(bytes_.data() + start, content.size() - start);
        const auto shown = detail::fitted(source, bounds(), style().padding, style().text_scale);
        if (!showing_placeholder) {
            result = detail::highlight(canvas, selection(), start, shown, x()+static_cast<int>(style().padding),
                detail::text_y(bounds(), style().text_scale), style().text_scale, style().focus);
            if (result != CALC_OK) return result;
        }
        if (!shown.empty()) {
            result = canvas.text(x() + static_cast<std::int32_t>(style().padding),
                                 detail::text_y(bounds(), style().text_scale), shown,
                                 showing_placeholder ? style().disabled_foreground
                                                     : foreground_for_state(),
                                 style().text_scale);
        }
        if (result != CALC_OK || !focused() || !enabled()) return result;
        if (columns == 0U) return CALC_OK;
        const std::uint64_t cursor_offset = static_cast<std::uint64_t>(cursor_column) *
                                            detail::character_advance * style().text_scale;
        const std::uint64_t maximum_offset = width() > style().padding * 2U
                                                 ? width() - style().padding * 2U - 1U : 0U;
        const auto clipped_offset = static_cast<std::uint32_t>(
            std::min(cursor_offset, maximum_offset));
        return canvas.rectangle(x() + static_cast<std::int32_t>(style().padding + clipped_offset),
                                detail::text_y(bounds(), style().text_scale), 1U,
                                detail::glyph_height * style().text_scale, style().accent);
    }

    [[nodiscard]] Action handle(const CalcInputEvent& event) {
        const auto old_view = view();
        const auto old_caret = caret_bounds(old_view.column);
        const auto old_size = size_;
        const auto old_cursor = cursor_;
        const auto before = selection();
        const auto action = handle_event(event);
        const auto next_view = view();
        if (old_view.start != next_view.start ||
            ((old_size == 0U || size_ == 0U) && action == Action::changed)) {
            invalidate(text_bounds());
        } else if (action == Action::changed) {
            auto area = text_bounds();
            const auto first = std::min(before.begin, cursor_);
            const auto column = first > next_view.start
                ? detail::glyphs({bytes_.data()+next_view.start,first-next_view.start}) : 0U;
            const auto offset = std::min<std::uint64_t>(area.width,
                column * static_cast<std::uint64_t>(detail::character_advance) * style().text_scale);
            area.x += static_cast<std::int32_t>(offset);
            area.width -= static_cast<std::uint32_t>(offset);
            invalidate(area);
        } else if ((!before.empty() || !selection().empty()) && before != selection()) {
            const auto span = before.changed_span(selection());
            const auto lo = std::max(next_view.start, span.begin);
            const auto hi = std::max(lo,span.end);
            const auto visible = bytes_.data()+next_view.start;
            const auto first = caret_bounds(detail::glyphs({visible,lo-next_view.start}));
            const auto last = caret_bounds(detail::glyphs({visible,hi-next_view.start}));
            invalidate({first.x,first.y,static_cast<unsigned>(last.x-first.x)+1U,first.height});
        } else if (old_cursor != cursor_) {
            invalidate(old_caret);
            invalidate(caret_bounds(next_view.column));
        }
        return action;
    }
    [[nodiscard]] Action handle_event(const CalcInputEvent& event) {
        if (!enabled() || !visible()) return Action::ignored;
        if (selection_.navigate(event, text(), cursor_) == Action::handled) return Action::handled;
        if (typed_text(event)) {
            if (!detail::is_editable_codepoint(event.codepoint, false)) return Action::ignored;
            char character[5]{};
            const auto length = font5x7::encode_utf8(event.codepoint, character);
            return selection_.replace(bytes_.data(), Capacity, size_, cursor_, {character,length})
                ? Action::changed : Action::ignored;
        }
        if (event.type != CALC_INPUT_EVENT_KEY_DOWN) return Action::ignored;
        if (event.key == CALC_KEY_CONFIRM) return Action::activated;
        if (event.key == CALC_KEY_DELETE || event.key == CALC_KEY_BACKSPACE)
            return selection_.erase(bytes_.data(), Capacity, size_, cursor_, event.key == CALC_KEY_DELETE)
                ? Action::changed : Action::ignored;
        return Action::ignored;
    }

private:
    struct View { std::size_t start{}, column{}; };
    [[nodiscard]] View view() const {
        const auto columns = detail::fitting_characters(bounds(), style().padding, style().text_scale);
        View result{focused() ? cursor_ : 0U, 0U};
        while (result.start != 0U && result.column < columns) {
            result.start = detail::previous_character(text(), result.start);
            ++result.column;
        }
        return result;
    }
    [[nodiscard]] Rect text_bounds() const {
        const auto pad = std::min(style().padding, width()/2U);
        return {x()+static_cast<std::int32_t>(pad), detail::text_y(bounds(), style().text_scale),
                width()-pad*2U, detail::glyph_height*style().text_scale};
    }
    [[nodiscard]] Rect caret_bounds(std::size_t column) const {
        auto area = text_bounds();
        if (area.empty()) return {};
        const auto offset = std::min<std::uint64_t>(area.width-1U,
            column * static_cast<std::uint64_t>(detail::character_advance) * style().text_scale);
        area.x += static_cast<std::int32_t>(offset); area.width = 1U;
        return area;
    }
    std::array<char, Capacity + 1U> bytes_{};
    std::size_t size_{};
    std::size_t cursor_{};
    detail::Selection selection_{};
    std::string_view placeholder_{};
};

template <std::size_t Capacity>
class TextArea final : public Control {
public:
    static_assert(Capacity > 0U);

    TextArea(const std::uint16_t id, const Rect bounds,
             const std::string_view placeholder = {}, const Style style = default_style)
        : Control(id, bounds, style), placeholder_(placeholder) {}

    [[nodiscard]] constexpr bool focusable() const { return true; }
    void set_focused(bool value) {
        const auto was = focused();
        focus_frame(value);
        if (was != focused()) invalidate(caret_bounds(visual_position(cursor_,visible_columns())));
    }
    [[nodiscard]] std::string_view text() const { return {bytes_, size_}; }
    [[nodiscard]] constexpr std::size_t capacity() const { return Capacity; }
    [[nodiscard]] std::size_t size() const { return size_; }
    [[nodiscard]] std::size_t cursor() const { return cursor_; }
    [[nodiscard]] detail::TextRange selection() const { return selection_.range(cursor_); }
    [[nodiscard]] bool empty() const { return size_ == 0U; }
    [[nodiscard]] bool full() const { return size_ == Capacity; }
    [[nodiscard]] std::size_t scroll_row() const { return scroll_row_; }
    [[nodiscard]] constexpr std::string_view placeholder() const { return placeholder_; }

    void clear() {
        for (std::size_t index = 0U; index <= Capacity; ++index) bytes_[index] = '\0';
        if (size_ != 0U || cursor_ != 0U || scroll_row_ != 0U) invalidate(content_bounds());
        size_ = 0U;
        cursor_ = 0U;
        scroll_row_ = 0U;
        selection_.reset(cursor_);
    }

    bool assign(const std::string_view value) {
        if (value.size() > Capacity || !detail::is_editable_text(value, true)) return false;
        if (!selection().empty() || value != text() || cursor_ != value.size()) invalidate(content_bounds());
        std::copy(value.begin(), value.end(), bytes_);
        size_ = value.size();
        cursor_ = size_;
        selection_.reset(cursor_);
        bytes_[size_] = '\0';
        ensure_cursor_visible();
        return true;
    }

    void set_placeholder(const std::string_view value) { placeholder_ = value; if (empty()) invalidate(content_bounds()); }

    CalcResult draw(const sdk::Canvas& canvas) const {
        if (!visible()) return CALC_OK;
        // Fill each visible line immediately before its text. This avoids a
        // blank viewport between erase and repaint, in either scroll direction.
        const auto content = content_bounds();
        CalcResult result = CALC_OK;
        const auto fill = [&](Rect r) {
            return r.empty() ? static_cast<CalcResult>(CALC_OK) : canvas.rectangle(r.x,r.y,r.width,r.height,background_for_state());
        };
        if (opaque()) {
            result = fill({x(), y(), width(), static_cast<std::uint32_t>(content.y-y())});
            if (result == CALC_OK) result = fill({x(), content.y, static_cast<std::uint32_t>(content.x-x()), content.height});
            if (result == CALC_OK) result = fill({content.x+static_cast<std::int32_t>(content.width), content.y,
                width()-static_cast<std::uint32_t>(content.x-x())-content.width, content.height});
            if (result == CALC_OK) result = fill({x(), content.y+static_cast<std::int32_t>(content.height), width(),
                height()-static_cast<std::uint32_t>(content.y-y())-content.height});
        }
        if (result != CALC_OK) return result;
        result = detail::frame(canvas, bounds(), border_for_state());
        if (result != CALC_OK) return result;

        const std::size_t columns = visible_columns();
        const std::size_t rows = visible_rows();
        if (columns == 0U || rows == 0U) {
            result = detail::fill_if_opaque(canvas, *this);
            return result == CALC_OK ? detail::frame(canvas,bounds(),border_for_state()) : result;
        }
        const std::uint32_t scale = style().text_scale;
        const std::uint32_t line_height = detail::multiline_advance * scale;
        const std::int32_t text_x = x() + static_cast<std::int32_t>(style().padding);
        const std::int32_t text_y = y() + static_cast<std::int32_t>(style().padding);

        const auto cursor_position = visual_position(cursor_, columns);
        const auto first_row = std::clamp(scroll_row_,
            cursor_position.row >= rows ? cursor_position.row - rows + 1U : 0U,
            cursor_position.row);
        // One forward layout walk, at most 32 visible lines on the 320px Calc.
        // Larger non-Calc viewports use the forward path, without truncation.
        std::array<std::size_t, 32U> starts{}, ends{};
        std::size_t position{}, visual_row{}, stored{};
        while (position < size_ && visual_row < first_row + rows) {
            const auto line = line_at(position, columns);
            if (visual_row >= first_row && stored < starts.size()) {
                starts[stored] = position; ends[stored++] = line.end;
            }
            position = line.next; ++visual_row;
        }
        if (empty() && !placeholder_.empty()) {
            if (opaque()) result = canvas.rectangle(content.x, content.y, content.width, content.height, background_for_state());
            if (result != CALC_OK) return result;
            const auto shown = detail::fitted(placeholder_, bounds(), style().padding, scale);
            result = canvas.text(text_x, text_y, shown, style().disabled_foreground, scale);
            if (result != CALC_OK) return result;
        } else {
            position = 0U;
            if (rows > starts.size())
                for (std::size_t row = 0; row < first_row; ++row) position = line_at(position, columns).next;
            for (std::size_t step = 0; step < rows; ++step) {
                const auto row = bottom_up_ && rows <= starts.size() ? rows-1U-step : step;
                const auto top = text_y+static_cast<std::int32_t>(row*line_height);
                if (opaque()) result = canvas.rectangle(content.x, top, content.width, line_height, background_for_state());
                if (result != CALC_OK) return result;
                std::size_t start{}, end{};
                if (rows <= starts.size()) {
                    if (row < stored) { start = starts[row]; end = ends[row]; }
                } else {
                    const auto line = line_at(position, columns);
                    start = position; end = line.end; position = line.next;
                }
                const auto count = font5x7::byte_count_for_glyphs(bytes_+start,end-start,columns);
                const std::string_view shown{bytes_+start,count};
                if (!shown.empty()) result = detail::highlight(canvas, selection(), start,
                    shown,text_x,top,scale,style().focus);
                // Give a selected line break a visible cell when there is room.
                if (result == CALC_OK && (rows > starts.size() || row < stored) && end < size_ && bytes_[end] == '\n' &&
                    selection().begin <= end && end < selection().end) {
                    const auto column = detail::glyphs({bytes_+start,end-start});
                    if (column < columns)
                        result = canvas.rectangle(text_x+static_cast<int>(column*detail::character_advance*scale),
                            top,detail::character_advance*scale,detail::glyph_height*scale,style().focus);
                }
                if (result != CALC_OK) return result;
                if (!shown.empty()) result = canvas.text(text_x, top, shown, foreground_for_state(),scale);
                if (result != CALC_OK) return result;
            }
            const auto used = static_cast<std::uint32_t>(rows*line_height);
            if (opaque() && content.height > used)
                result = canvas.rectangle(content.x,text_y+static_cast<std::int32_t>(used),content.width,content.height-used,background_for_state());
            if (result != CALC_OK) return result;
        }

        if (!focused() || !enabled()) return CALC_OK;
        const auto caret_column = std::min(cursor_position.column, columns - 1U);
        const std::uint32_t character_width = detail::character_advance * scale;
        return canvas.rectangle(
            text_x + static_cast<std::int32_t>(caret_column * character_width) +
                (cursor_position.column == columns ? static_cast<std::int32_t>(character_width - 1U) : 0),
            text_y + static_cast<std::int32_t>((cursor_position.row - first_row) * line_height),
            1U, detail::glyph_height * scale, style().accent);
    }

    [[nodiscard]] Action handle(const CalcInputEvent& event) {
        const auto columns = visible_columns();
        const auto old_cursor = cursor_;
        const auto before = selection();
        const auto old_position = visual_position(cursor_, columns);
        const auto edit_start = before.empty() ? old_position : visual_position(before.begin, columns);
        const auto old_caret = caret_bounds(old_position);
        const auto old_scroll = scroll_row_;
        const auto action = handle_event(event);
        const auto next_position = visual_position(cursor_, columns);
        if (scroll_row_ != old_scroll) {
            bottom_up_ = scroll_row_ > old_scroll;
            invalidate(content_bounds());
        } else if (action == Action::changed) {
            // Reflow may move the word preceding the edit onto the previous
            // visual row. Rows before that cannot change.
            auto area = content_bounds();
            auto first = std::min(edit_start.row, next_position.row);
            if (first != 0U) --first;
            const auto offset = std::min<std::size_t>(area.height,
                (first > scroll_row_ ? first-scroll_row_ : 0U)*detail::multiline_advance*style().text_scale);
            area.y += static_cast<std::int32_t>(offset); area.height -= static_cast<std::uint32_t>(offset);
            invalidate(area);
        } else if ((!before.empty() || !selection().empty()) && before != selection()) {
            const auto span = before.changed_span(selection());
            const auto lo = visual_position(span.begin, columns);
            const auto hi = visual_position(span.end, columns);
            const auto area = content_bounds();
            const auto line = detail::multiline_advance*style().text_scale;
            const auto top = std::max(lo.row,scroll_row_);
            const auto bottom = std::min(hi.row+1,scroll_row_+visible_rows());
            if (bottom > top) {
                const auto first = caret_bounds(lo), last = caret_bounds(hi);
                if (lo.row == hi.row) invalidate({first.x,first.y,static_cast<unsigned>(last.x-first.x)+1U,first.height});
                else invalidate({area.x,area.y+static_cast<int>((top-scroll_row_)*line),area.width,
                                 static_cast<unsigned>((bottom-top)*line)});
            }
        } else if (cursor_ != old_cursor) {
            invalidate(old_caret); invalidate(caret_bounds(next_position));
        }
        return action;
    }
    [[nodiscard]] Action handle_event(const CalcInputEvent& event) {
        if (!enabled() || !visible()) return Action::ignored;
        if (selection_.navigate(event, text(), cursor_) == Action::handled) {
            ensure_cursor_visible();
            return Action::handled;
        }
        if (typed_text(event)) {
            if (!detail::is_editable_codepoint(event.codepoint, false) ||
                !insert_character(event.codepoint))
                return Action::ignored;
            return Action::changed;
        }
        if (event.type != CALC_INPUT_EVENT_KEY_DOWN) return Action::ignored;
        if (event.key == CALC_KEY_DELETE || event.key == CALC_KEY_BACKSPACE) {
            if (!selection_.erase(bytes_, Capacity, size_, cursor_, event.key == CALC_KEY_DELETE))
                return Action::ignored;
            ensure_cursor_visible();
            return Action::changed;
        }
        switch (event.key) {
            case CALC_KEY_CONFIRM:
                return insert_character('\n') ? Action::changed : Action::ignored;
            case CALC_KEY_UP:
            case CALC_KEY_DOWN:
                if (!move_vertical(event.key == CALC_KEY_UP ? -1 : 1)) return Action::ignored;
                selection_.vertical(cursor_,event.modifiers);
                return Action::handled;
            default: return Action::ignored;
        }
    }

private:
    [[nodiscard]] Rect content_bounds() const {
        const auto px = std::min(style().padding,width()/2U), py = std::min(style().padding,height()/2U);
        return {x()+static_cast<std::int32_t>(px),y()+static_cast<std::int32_t>(py),width()-px*2U,height()-py*2U};
    }
    struct VisualPosition {
        std::size_t row{};
        std::size_t column{};
    };
    [[nodiscard]] Rect caret_bounds(VisualPosition position) const {
        const auto columns = visible_columns();
        if (columns == 0U || position.row < scroll_row_) return {};
        const auto cw = detail::character_advance*style().text_scale;
        const auto area = content_bounds();
        return {area.x+static_cast<std::int32_t>(std::min(position.column,columns-1U)*cw+(position.column == columns ? cw-1U : 0U)),
                area.y+static_cast<std::int32_t>((position.row-scroll_row_)*detail::multiline_advance*style().text_scale),
                1U,detail::glyph_height*style().text_scale};
    }

    struct Line {
        std::size_t end;
        std::size_t next;
    };

    [[nodiscard]] Line line_at(const std::size_t start, const std::size_t columns) const {
        std::size_t end = start;
        std::size_t word_end = start;
        for (std::size_t column = 0U; end < size_ && column < columns && bytes_[end] != '\n';
             ++column) {
            const bool space = bytes_[end] == ' ';
            end += font5x7::decode_utf8(bytes_ + end, size_ - end).bytes;
            if (space) word_end = end;
        }
        if (end == size_) return {end, end};
        if (bytes_[end] == '\n') return {end, end + 1U};
        if (bytes_[end] == ' ') {
            // A space typed exactly at the right edge is still document data, but a
            // trailing run must not manufacture an empty visual row. Keep trailing
            // spaces on the current visual line until a following word gives the
            // wrapper something to move.
            std::size_t trailing = end;
            while (trailing < size_ && bytes_[trailing] == ' ') ++trailing;
            if (trailing == size_) return {trailing, trailing};
            return {end, end + 1U};
        }
        const auto wrap = word_end > start ? word_end : end;
        return {wrap, wrap};
    }

    [[nodiscard]] std::size_t visible_columns() const {
        return detail::fitting_characters(bounds(), style().padding, style().text_scale);
    }

    [[nodiscard]] std::size_t visible_rows() const {
        if (style().text_scale == 0U || height() <= style().padding * 2U) return 0U;
        return (height() - style().padding * 2U) /
               (detail::multiline_advance * style().text_scale);
    }

    [[nodiscard]] VisualPosition visual_position(const std::size_t index,
                                                 const std::size_t columns) const {
        VisualPosition position{};
        if (columns == 0U) return position;
        for (std::size_t start = 0U;; ++position.row) {
            const auto line = line_at(start, columns);
            if (index < line.next || line.next == start ||
                (index == size_ && line.next == size_ && line.end == size_)) {
                for (auto offset = start; offset < index; ++position.column)
                    offset += font5x7::decode_utf8(bytes_ + offset, size_ - offset).bytes;
                position.column = std::min(position.column, columns);
                return position;
            }
            start = line.next;
        }
    }

    [[nodiscard]] std::size_t index_at(const std::size_t target_row,
                                       const std::size_t target_column,
                                       const std::size_t columns) const {
        std::size_t start{};
        for (std::size_t row = 0U; start <= size_; ++row) {
            const auto line = line_at(start, columns);
            if (row == target_row) {
                const auto last = line.end == line.next && line.end < size_
                    ? detail::previous_character(text(), line.end) : line.end;
                return start + font5x7::byte_count_for_glyphs(bytes_ + start, last - start,
                                                             target_column);
            }
            if (line.next == start) break;
            start = line.next;
        }
        return size_;
    }

    bool insert_character(const std::uint32_t value) {
        char character[5]{};
        const auto length = font5x7::encode_utf8(value, character);
        if (!selection_.replace(bytes_, Capacity, size_, cursor_, {character,length})) return false;
        ensure_cursor_visible();
        return true;
    }

    bool move_vertical(const int direction) {
        const std::size_t columns = visible_columns();
        if (columns == 0U) return false;
        const VisualPosition current = visual_position(cursor_, columns);
        if (direction < 0 && current.row == 0U) return false;
        const std::size_t last_row = visual_position(size_, columns).row;
        const std::size_t target = direction < 0 ? current.row - 1U : current.row + 1U;
        if (target > last_row) return false;
        cursor_ = index_at(target, current.column, columns);
        ensure_cursor_visible();
        return true;
    }

    void ensure_cursor_visible() {
        const std::size_t columns = visible_columns();
        const std::size_t rows = visible_rows();
        if (columns == 0U || rows == 0U) {
            scroll_row_ = 0U;
            return;
        }
        const std::size_t row = visual_position(cursor_, columns).row;
        if (row < scroll_row_) scroll_row_ = row;
        else if (row >= scroll_row_ + rows) scroll_row_ = row - rows + 1U;
    }

    char bytes_[Capacity + 1U]{};
    std::size_t size_{};
    std::size_t cursor_{};
    detail::Selection selection_{};
    std::size_t scroll_row_{};
    bool bottom_up_{};
    std::string_view placeholder_{};
};

class ProgressBar final : public Control {
public:
    using Control::Control;

    void set_progress(std::uint32_t completed, std::uint32_t total) {
        const auto old = filled_width();
        completed_ = std::min(completed, total);
        total_ = total;
        const auto next = filled_width();
        if (old != next && height() > 2U)
            invalidate({x()+1+static_cast<std::int32_t>(std::min(old,next)), y()+1,
                        std::max(old,next)-std::min(old,next), height()-2U});
    }

    [[nodiscard]] constexpr bool focusable() const { return false; }
    [[nodiscard]] constexpr Action handle(const CalcInputEvent&) { return Action::ignored; }

    CalcResult draw(const sdk::Canvas& canvas) const {
        if (!visible() || bounds().empty()) return CALC_OK;
        auto result = detail::fill_if_opaque(canvas, *this);
        if (result == CALC_OK) result = detail::frame(canvas, bounds(), border_for_state());
        if (result != CALC_OK || width() <= 2U || height() <= 2U || total_ == 0U)
            return result;
        const auto filled = static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(width() - 2U) * completed_ / total_);
        if (filled == 0U) return CALC_OK;
        return canvas.rectangle(x() + 1, y() + 1, filled, height() - 2U,
                                enabled() ? style().accent : style().disabled_foreground);
    }

private:
    [[nodiscard]] std::uint32_t filled_width() const {
        return width() > 2U && total_ != 0U ? static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(width()-2U)*completed_/total_) : 0U;
    }
    std::uint32_t completed_{};
    std::uint32_t total_{};
};

class ListBox final : public Control {
public:
    using Control::Control;
    void set_focused(bool value) {
        const auto was = focused();
        focus_frame(value);
        if (was != focused() && width() > 4U && height() > 2U && visible_rows() < items_.size())
            invalidate({x()+static_cast<std::int32_t>(width()-3U),y()+1,2U,height()-2U});
    }

    // The caller owns both the row array and its strings.
    void set_items(std::span<const std::string_view> items) {
        invalidate();
        items_ = items;
        set_selected(selected_);
    }
    [[nodiscard]] bool focusable() const { return !items_.empty(); }
    [[nodiscard]] std::size_t selected_index() const { return selected_; }
    void set_selected(const std::size_t index) {
        const auto old = selected_;
        const auto old_first = first_;
        selected_ = items_.empty() ? std::size_t{0} : std::min(index, items_.size() - 1U);
        scroll_to_selection();
        if (old_first != first_) {
            bottom_up_ = first_ > old_first;
            if (width() > 2U && height() > 2U)
                invalidate({x()+1, y()+1, width()-2U, height()-2U});
        } else if (old != selected_) {
            invalidate(row_bounds(old)); invalidate(row_bounds(selected_));
        }
    }

    [[nodiscard]] Action handle(const CalcInputEvent& event) {
        return handle_event(event);
    }
    [[nodiscard]] Action handle_event(const CalcInputEvent& event) {
        if (!visible() || !enabled() || items_.empty() ||
            event.type != CALC_INPUT_EVENT_KEY_DOWN) return Action::ignored;
        if (event.key == CALC_KEY_CONFIRM) return Action::activated;
        if (event.key == CALC_KEY_UP) {
            if (selected_ > 0U) {
                set_selected(selected_ - 1U);
                return Action::changed;
            }
            return Action::handled;
        }
        if (event.key == CALC_KEY_DOWN) {
            if (selected_ + 1U < items_.size()) {
                set_selected(selected_ + 1U);
                return Action::changed;
            }
            return Action::handled;
        }
        return Action::ignored;
    }

    CalcResult draw(const sdk::Canvas& canvas) const {
        if (!visible() || bounds().empty()) return CALC_OK;
        auto result = detail::frame(canvas, bounds(), border_for_state());
        const auto row_height = row_pitch();
        if (result != CALC_OK || width() <= 4U || height() <= 2U) return result;
        const auto rows = visible_rows();
        if (rows == 0U) return opaque() ? canvas.rectangle(x()+1,y()+1,width()-2U,height()-2U,background_for_state()) : result;
        const auto first = first_visible(rows);
        for (std::size_t step = 0U; step < rows; ++step) {
            const auto row = bottom_up_ ? rows-1U-step : step;
            const Rect area{x() + 1, y() + 1 + static_cast<std::int32_t>(row * row_height),
                            width() - 4U, row_height};
            if (opaque() || first + row == selected_) {
                result = canvas.rectangle(area.x, area.y, area.width, area.height,
                    first+row == selected_ ? (enabled() ? style().focus : style().disabled_background) : background_for_state());
                if (result != CALC_OK) return result;
            }
            const auto text = detail::fitted(items_[first + row], area, style().padding,
                                             style().text_scale);
            result = canvas.text(area.x + static_cast<std::int32_t>(style().padding),
                                 detail::text_y(area, style().text_scale), text,
                                 foreground_for_state(), style().text_scale);
            if (result != CALC_OK) return result;
        }
        if (opaque()) {
            const auto used = static_cast<std::uint32_t>(rows*row_height);
            if (used < height()-2U) result = canvas.rectangle(x()+1,y()+1+static_cast<std::int32_t>(used),width()-4U,height()-2U-used,background_for_state());
            if (result == CALC_OK) result = canvas.rectangle(x()+static_cast<std::int32_t>(width()-3U),y()+1,2U,height()-2U,background_for_state());
            if (result != CALC_OK) return result;
        }
        if (rows == items_.size()) return CALC_OK;
        const auto track = height() - 2U;
        const auto thumb = std::max<std::uint32_t>(2U, static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(track) * rows / items_.size()));
        const auto offset = static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(track - thumb) * first / (items_.size() - rows));
        return canvas.rectangle(x() + static_cast<std::int32_t>(width() - 3U),
                                y() + 1 + static_cast<std::int32_t>(offset), 2U, thumb,
                                border_for_state());
    }

private:
    [[nodiscard]] Rect row_bounds(std::size_t index) const {
        const auto rows = visible_rows();
        if (rows == 0U || width() <= 4U || index < first_ || index-first_ >= rows) return {};
        return {x()+1, y()+1+static_cast<std::int32_t>((index-first_)*row_pitch()),
                width()-4U, row_pitch()};
    }
    [[nodiscard]] std::uint32_t row_pitch() const {
        return detail::multiline_advance * style().text_scale + 4U;
    }
    [[nodiscard]] std::size_t visible_rows() const {
        return height() > 2U
            ? std::min<std::size_t>((height() - 2U) / row_pitch(), items_.size()) : 0U;
    }
    [[nodiscard]] std::size_t first_visible(std::size_t rows) const {
        const auto first_for_selection = selected_ >= rows ? selected_ - rows + 1U : 0U;
        return std::clamp(first_, first_for_selection, std::min(selected_, items_.size() - rows));
    }
    void scroll_to_selection() {
        const auto rows = visible_rows();
        if (rows != 0U) first_ = first_visible(rows);
    }

    std::span<const std::string_view> items_{};
    std::size_t selected_{};
    std::size_t first_{};
    bool bottom_up_{};
};

class ComboBox final : public Control {
public:
    using Control::Control;

    void set_items(std::span<const std::string_view> items) {
        invalidate();
        items_ = items;
        list_.set_items(items);
        set_selected(selected_);
    }
    [[nodiscard]] bool focusable() const { return !items_.empty(); }
    [[nodiscard]] std::size_t selected_index() const { return selected_; }
    void set_selected(const std::size_t index) {
        list_.set_selected(index);
        if (selected_ != list_.selected_index()) { selected_ = list_.selected_index(); invalidate(label_bounds()); }
    }
    [[nodiscard]] bool expanded() const { return expanded_ && visible() && enabled(); }
    void set_focused(const bool value) {
        focus_frame(value);
        if (!focused()) expanded_ = false;
    }

    [[nodiscard]] Action handle(const CalcInputEvent& event) {
        const auto previous = selected_;
        list_.acknowledge_paint();
        const auto action = handle_event(event);
        if (previous != selected_) invalidate(label_bounds());
        if (expanded()) {
            if (list_.full_damage()) invalidate(list_.bounds());
            else for (const auto area : list_.damage()) invalidate(area);
        }
        return action;
    }
    [[nodiscard]] Action handle_event(const CalcInputEvent& event) {
        if (!visible() || !enabled() || items_.empty() ||
            event.type != CALC_INPUT_EVENT_KEY_DOWN) return Action::ignored;
        if (expanded_) {
            if (event.key == CALC_KEY_BACK || event.key == CALC_KEY_TAB) {
                expanded_ = false;
                return event.key == CALC_KEY_TAB ? Action::ignored : Action::handled;
            }
            if (event.key == CALC_KEY_CONFIRM) {
                expanded_ = false;
                const auto previous = selected_;
                selected_ = list_.selected_index();
                return selected_ == previous ? Action::handled : Action::changed;
            }
            static_cast<void>(list_.handle(event));
            return Action::handled;
        }
        if (event.key == CALC_KEY_CONFIRM) {
            list_.set_selected(selected_);
            expanded_ = true;
            return Action::handled;
        }
        if (event.key != CALC_KEY_LEFT && event.key != CALC_KEY_RIGHT) return Action::ignored;
        const auto previous = selected_;
        if (event.key == CALC_KEY_LEFT && selected_ != 0U) --selected_;
        if (event.key == CALC_KEY_RIGHT && selected_ + 1U < items_.size()) ++selected_;
        return previous != selected_ ? Action::changed : Action::handled;
    }

    CalcResult draw(const sdk::Canvas& canvas) const {
        if (!visible() || bounds().empty()) return CALC_OK;
        auto result = detail::fill_if_opaque(canvas, *this);
        if (result == CALC_OK) result = detail::frame(canvas, bounds(), border_for_state());
        if (result != CALC_OK || width() <= 12U) return result;
        const Rect label{x(), y(), width() - 12U, height()};
        const auto name = items_.empty() ? std::string_view{} : items_[selected_];
        result = canvas.text(x() + static_cast<std::int32_t>(style().padding),
                             detail::text_y(bounds(), style().text_scale),
                             detail::fitted(name, label, style().padding, style().text_scale),
                             foreground_for_state(), style().text_scale);
        if (result != CALC_OK) return result;
        return canvas.text(x() + static_cast<std::int32_t>(width() - 9U),
                           detail::text_y(bounds(), 1U), "v", foreground_for_state());
    }

    // Also available while closed, so an app can restore the old popup area
    // when using incremental painting instead of redrawing its whole screen.
    [[nodiscard]] Rect popup_bounds(const sdk::Canvas& canvas) const {
        const auto lower_y = static_cast<std::int64_t>(y()) + height();
        const auto above = std::max<std::int64_t>(0, y());
        const auto below = std::max<std::int64_t>(0, canvas.height() - lower_y);
        const auto wanted = std::min<std::size_t>(items_.size(), 6U) *
                            (detail::multiline_advance * style().text_scale + 4U) + 2U;
        const bool place_below = below >= static_cast<std::int64_t>(wanted) || below >= above;
        const auto popup_height = std::min<std::size_t>(wanted,
            static_cast<std::size_t>(place_below ? below : above));
        return {x(), static_cast<std::int32_t>(place_below ? lower_y :
                             above - static_cast<std::int64_t>(popup_height)),
                          width(), static_cast<std::uint32_t>(popup_height)};
    }

    CalcResult draw_popup(const sdk::Canvas& canvas) const {
        if (!expanded()) return CALC_OK;
        list_.set_style(style());
        list_.set_bounds(popup_bounds(canvas));
        return list_.draw(canvas);
    }

private:
    [[nodiscard]] Rect label_bounds() const {
        return {x()+1, y()+1, width() > 13U ? width()-13U : 0U, height() > 2U ? height()-2U : 0U};
    }
    std::span<const std::string_view> items_{};
    mutable ListBox list_{0U, {}};
    std::size_t selected_{};
    bool expanded_{};
};

class Image final : public Control {
public:
    Image(std::uint16_t id, Rect bounds, sdk::Resources resources,
          std::string_view name, Style style = default_style)
        : Control(id, bounds, style), resources_(resources), name_(name) {
        set_opaque(false);
    }

    [[nodiscard]] constexpr bool focusable() const { return false; }
    [[nodiscard]] constexpr Action handle(const CalcInputEvent&) { return Action::ignored; }
    void set_source(const std::string_view name) { name_ = name; invalidate(); }

    CalcResult draw(const sdk::Canvas& canvas) const {
        if (!visible() || bounds().empty()) return CALC_OK;
        auto result = detail::fill_if_opaque(canvas, *this);
        if (result != CALC_OK || name_.empty()) return result;
        CalcResourceHandle handle{};
        result = resources_.open(name_, handle);
        if (result != CALC_OK) return result;
        result = draw_resource(canvas, handle);
        const auto close_result = resources_.close(handle);
        return result == CALC_OK ? close_result : result;
    }

private:
    CalcResult read_exact(CalcResourceHandle handle, std::uint64_t offset,
                          std::span<std::uint8_t> bytes) const {
        std::size_t length{};
        const auto result = resources_.read_at(handle, offset, bytes, length);
        if (result != CALC_OK) return result;
        return length == bytes.size() ? CALC_OK : CALC_ERROR_IO;
    }

    CalcResult draw_resource(const sdk::Canvas& canvas, CalcResourceHandle handle) const {
        std::array<std::uint8_t, 10U> header{};
        auto result = read_exact(handle, 0U, header);
        if (result != CALC_OK) return result;
        const auto image_width = static_cast<std::uint32_t>(header[4] | (header[5] << 8U));
        const auto image_height = static_cast<std::uint32_t>(header[6] | (header[7] << 8U));
        const auto count = header[8];
        const auto transparent = header[9];
        if (header[0] != 'P' || header[1] != 'I' || header[2] != 'M' || header[3] != '4' ||
            image_width == 0U || image_width > 1024U || image_height == 0U ||
            image_height > 1024U || count == 0U || count > 16U ||
            (transparent != 255U && transparent >= count)) return CALC_ERROR_INVALID_ARGUMENT;

        const auto stride = (image_width + 1U) / 2U;
        const auto pixels_offset = header.size() + count * 3U;
        std::uint64_t size{};
        result = resources_.size(handle, size);
        if (result != CALC_OK) return result;
        if (size != pixels_offset + static_cast<std::uint64_t>(stride) * image_height)
            return CALC_ERROR_INVALID_ARGUMENT;
        std::array<std::uint8_t, 48U> colors{};
        result = read_exact(handle, header.size(), std::span(colors).first(count * 3U));
        if (result != CALC_OK) return result;
        std::array<CalcColor, 16U> palette{};
        for (std::size_t index = 0U; index < count; ++index)
            palette[index] = CALC_COLOR_RGB(colors[index * 3U], colors[index * 3U + 1U],
                                            colors[index * 3U + 2U]);

        std::array<std::uint8_t, 512U> row{};
        const auto visible_width = std::min(width(), image_width);
        for (std::uint32_t line = 0U; line < std::min(height(), image_height); ++line) {
            const auto pixels = std::span(row).first((visible_width + 1U) / 2U);
            const auto row_y = static_cast<std::int64_t>(y()) + line;
            if (row_y < 0 || row_y >= canvas.height()) continue;
            result = read_exact(handle, pixels_offset + static_cast<std::uint64_t>(line) * stride,
                                pixels);
            if (result != CALC_OK) return result;
            result = canvas.indexed4(x(), static_cast<std::int32_t>(row_y), visible_width, 1U,
                                     std::span(palette).first(count), pixels,
                                     transparent == 255U ? -1 : transparent);
            if (result != CALC_OK) return result;
        }
        return CALC_OK;
    }

    sdk::Resources resources_;
    std::string_view name_;
};

class WidgetRef final {
public:
    constexpr WidgetRef() = default;

    template <typename Widget>
    explicit constexpr WidgetRef(Widget& widget)
        : object_(&widget), control_(&widget),
          updates_([]([[maybe_unused]] const void* object, [[maybe_unused]] const sdk::Canvas& canvas) -> CalcResult {
              if constexpr (requires { static_cast<const Widget*>(object)->draw_updates(canvas); })
                  return static_cast<const Widget*>(object)->draw_updates(canvas);
              else return CALC_OK;
          }),
          owns_updates_(requires(const Widget& w, const sdk::Canvas& c) { w.draw_updates(c); }),
          popup_bounds_([](const void* object, [[maybe_unused]] const sdk::Canvas& canvas) -> Rect {
              const auto& w = *static_cast<const Widget*>(object);
              if constexpr (requires { w.expanded(); w.popup_bounds(canvas); })
                  return w.expanded() ? w.popup_bounds(canvas) : Rect{};
              else return {};
          }),
          draw_([](const void* object, const sdk::Canvas& canvas) {
              return static_cast<const Widget*>(object)->draw(canvas);
          }),
          popup_([]([[maybe_unused]] const void* object,
                    [[maybe_unused]] const sdk::Canvas& canvas) -> CalcResult {
              const auto& control = *static_cast<const Widget*>(object);
              if constexpr (requires { control.draw_popup(canvas); }) {
                  return control.draw_popup(canvas);
              } else {
                  return CALC_OK;
              }
          }),
          handle_([](void* object, const CalcInputEvent& event) {
              return static_cast<Widget*>(object)->handle(event);
          }),
          focusable_([](const void* object) {
              const auto& control = *static_cast<const Widget*>(object);
              return control.focusable() && control.visible() && control.enabled();
          }),
          advance_focus_on_activation_([](const void* object) {
              return static_cast<const Widget*>(object)->advance_focus_on_activation();
          }),
          set_focused_([](void* object, const bool focused) {
              static_cast<Widget*>(object)->set_focused(focused);
          }),
          id_([](const void* object) { return static_cast<const Widget*>(object)->id(); }) {}

    [[nodiscard]] constexpr bool valid() const { return object_ != nullptr; }
    [[nodiscard]] const Control& control() const { return *control_; }
    [[nodiscard]] bool owns_updates() const { return owns_updates_; }
    CalcResult draw_updates(const sdk::Canvas& canvas) const { return updates_(object_, canvas); }
    [[nodiscard]] Rect popup_bounds(const sdk::Canvas& canvas) const { return popup_bounds_(object_, canvas); }
    [[nodiscard]] bool focusable() const { return valid() && focusable_(object_); }
    [[nodiscard]] bool advance_focus_on_activation() const {
        return valid() && advance_focus_on_activation_(object_);
    }
    [[nodiscard]] std::uint16_t id() const { return valid() ? id_(object_) : 0U; }
    void set_focused(const bool focused) const {
        if (valid()) set_focused_(object_, focused);
    }
    CalcResult draw(const sdk::Canvas& canvas) const {
        return valid() ? draw_(object_, canvas)
                       : static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
    }
    CalcResult draw_popup(const sdk::Canvas& canvas) const { return popup_(object_, canvas); }
    [[nodiscard]] Action handle(const CalcInputEvent& event) const {
        return valid() ? handle_(object_, event) : Action::ignored;
    }

private:
    void* object_{};
    Control* control_{};
    CalcResult (*updates_)(const void*, const sdk::Canvas&){};
    bool owns_updates_{};
    Rect (*popup_bounds_)(const void*, const sdk::Canvas&){};
    CalcResult (*draw_)(const void*, const sdk::Canvas&){};
    CalcResult (*popup_)(const void*, const sdk::Canvas&){};
    Action (*handle_)(void*, const CalcInputEvent&){};
    bool (*focusable_)(const void*){};
    bool (*advance_focus_on_activation_)(const void*){};
    void (*set_focused_)(void*, bool){};
    std::uint16_t (*id_)(const void*){};
};

template <std::size_t Capacity>
class Form final {
public:
    static_assert(Capacity > 0U);

    template <typename Widget>
    bool add(Widget& widget) {
        if (count_ == Capacity) return false;
        painted_ = false;
        widgets_[count_++] = WidgetRef(widget);
        if (focus_index_ == no_focus && widgets_[count_ - 1U].focusable())
            set_focus(count_ - 1U);
        return true;
    }

    [[nodiscard]] std::size_t size() const { return count_; }
    [[nodiscard]] std::uint16_t focused_id() const {
        refresh_focus();
        return focus_index_ < count_ ? widgets_[focus_index_].id() : 0U;
    }

    CalcResult draw(const sdk::Canvas& canvas) const {
        painted_ = false;
        refresh_focus();
        for (std::size_t index = 0U; index < count_; ++index) {
            const CalcResult result = widgets_[index].draw(canvas);
            if (result != CALC_OK) return result;
        }
        if (focus_index_ < count_) {
            const auto result = widgets_[focus_index_].draw_popup(canvas);
            if (result != CALC_OK) return result;
        }
        remember(canvas);
        return CALC_OK;
    }

    // Call after a batch of input/model changes. Controls invalidate themselves;
    // the form restores old footprints and repaints intersecting layers clipped
    // to bounded damage. DataGrid retains its own finer cell-level updates.
    CalcResult draw_updates(const sdk::Canvas& canvas, CalcColor background_color = default_style.background) const {
        refresh_focus();
        if (!painted_) return draw(canvas);
        // Commit snapshots only after success. A failed paint retries all the
        // same old/new damage; cell-aware controls also retain their own retry state.
        bool cell_updates{};
        for (std::size_t i = 0; i < count_; ++i) {
            if (widgets_[i].control().visible() && widgets_[i].owns_updates()) {
                cell_updates = true;
                const auto result = widgets_[i].draw_updates(canvas);
                if (result != CALC_OK) return result;
            }
        }
        const auto paint_area = [&](Rect area) -> CalcResult {
            if (area.empty()) return CALC_OK;
            sdk::ClippedCanvas clip(canvas, area.x, area.y, area.width, area.height);
            const auto target = clip.canvas();
            std::size_t start{};
            bool covered{};
            for (std::size_t i = 0; i < count_; ++i) {
                const auto& c = widgets_[i].control();
                const auto b = c.bounds();
                if (c.visible() && c.opaque() && b.x <= area.x && b.y <= area.y &&
                    static_cast<std::int64_t>(b.x)+b.width >= static_cast<std::int64_t>(area.x)+area.width &&
                    static_cast<std::int64_t>(b.y)+b.height >= static_cast<std::int64_t>(area.y)+area.height) {
                    start = i; covered = true;
                }
            }
            // Opaque controls supply their own background. Do not erase them
            // once via the form and again via every underlying panel.
            auto result = covered ? static_cast<CalcResult>(CALC_OK) : target.clear(background_color);
            if (result != CALC_OK) return result;
            for (std::size_t i = start; i < count_; ++i) {
                const auto& control = widgets_[i].control();
                if (control.visible() && intersects(control.bounds(), area)) {
                    result = widgets_[i].draw(target);
                    if (result != CALC_OK) return result;
                }
            }
            if (focus_index_ < count_ && intersects(widgets_[focus_index_].popup_bounds(canvas), area)) {
                result = widgets_[focus_index_].draw_popup(target);
                if (result != CALC_OK) return result;
            }
            return CALC_OK;
        };
        for (std::size_t i = 0; i < count_; ++i) {
            const auto& control = widgets_[i].control();
            const auto& old = painted_controls_[i];
            const auto popup = widgets_[i].popup_bounds(canvas);
            CalcResult result = CALC_OK;
            if (old.visible != control.visible() || old.bounds != control.bounds()) {
                if (old.visible) result = paint_area(old.bounds);
                if (result == CALC_OK && control.visible()) result = paint_area(control.bounds());
            } else if (control.visible() && old.revision != control.revision() && !widgets_[i].owns_updates()) {
                if (control.full_damage() || control.damage().empty()) result = paint_area(control.bounds());
                else for (const auto area : control.damage()) {
                    result = paint_area(area);
                    if (result != CALC_OK) break;
                }
            }
            if (result != CALC_OK) return result;
            if (old.popup != popup) {
                result = paint_area(old.popup);
                if (result == CALC_OK) result = paint_area(popup);
            } else if (!popup.empty() && old.revision != control.revision() && control.full_damage()) result = paint_area(popup);
            if (result != CALC_OK) return result;
        }
        // An independently updating grid can lie below an unchanged dropdown.
        if (cell_updates && focus_index_ < count_ && !widgets_[focus_index_].popup_bounds(canvas).empty()) {
            const auto result = widgets_[focus_index_].draw_popup(canvas);
            if (result != CALC_OK) return result;
        }
        remember(canvas);
        return CALC_OK;
    }
    void invalidate() const { painted_ = false; }

    // Explicit incremental painting for app-owned layouts. The app repaints
    // old/new focus and any model-dependent controls, and restores backgrounds
    // for transparent/hidden/moved controls or closing overlays as necessary.
    // No full-screen clear, present, or unrelated resource read is performed.
    CalcResult draw_control(const sdk::Canvas& canvas, const std::uint16_t id) const {
        refresh_focus();
        for (std::size_t index = 0U; index < count_; ++index) {
            if (widgets_[index].id() != id) continue;
            const auto result = widgets_[index].draw(canvas);
            return result == CALC_OK ? widgets_[index].draw_popup(canvas) : result;
        }
        return CALC_ERROR_INVALID_ARGUMENT;
    }

    EventResult handle(const CalcInputEvent& event) {
        const bool tab = event.type == CALC_INPUT_EVENT_KEY_DOWN && event.key == CALC_KEY_TAB;
        const bool reverse_tab = tab && (event.modifiers & CALC_INPUT_MODIFIER_ALT) != 0U;
        const auto tab_focus = [&]() { return reverse_tab ? focus_previous() : focus_next(); };
        const bool had_focus = focus_index_ < count_ && widgets_[focus_index_].focusable();
        if (tab && !had_focus)
            return {tab_focus() ? Action::handled : Action::ignored, focused_id()};
        if (!had_focus && event.type == CALC_INPUT_EVENT_KEY_DOWN) {
            if (event.key == CALC_KEY_DOWN || event.key == CALC_KEY_RIGHT)
                return {focus_next() ? Action::handled : Action::ignored, focused_id()};
            if (event.key == CALC_KEY_UP || event.key == CALC_KEY_LEFT)
                return {focus_previous() ? Action::handled : Action::ignored, focused_id()};
        }
        refresh_focus();
        if (focus_index_ < count_) {
            const Action action = widgets_[focus_index_].handle(event);
            if (action != Action::ignored) {
                const std::uint16_t source_id = widgets_[focus_index_].id();
                if ((tab && action == Action::changed) ||
                    (action == Action::activated &&
                     widgets_[focus_index_].advance_focus_on_activation())) {
                    if (tab) static_cast<void>(tab_focus());
                    else static_cast<void>(focus_next());
                }
                return {action, source_id};
            }
        }
        if (tab) return {tab_focus() ? Action::handled : Action::ignored, focused_id()};
        if (event.type == CALC_INPUT_EVENT_KEY_DOWN) {
            if (event.key == CALC_KEY_DOWN || event.key == CALC_KEY_RIGHT)
                return {focus_next() ? Action::handled : Action::ignored, focused_id()};
            if (event.key == CALC_KEY_UP || event.key == CALC_KEY_LEFT)
                return {focus_previous() ? Action::handled : Action::ignored, focused_id()};
            if (event.key == CALC_KEY_BACK) return {Action::cancelled, focused_id()};
        }
        return {};
    }

    bool focus_next() { return move_focus(1); }
    bool focus_previous() { return move_focus(-1); }
    bool focus(const std::uint16_t id) {
        for (std::size_t index = 0U; index < count_; ++index) {
            if (widgets_[index].id() == id && widgets_[index].focusable()) {
                set_focus(index);
                return true;
            }
        }
        return false;
    }

private:
    static constexpr std::size_t no_focus = static_cast<std::size_t>(-1);
    struct PaintedControl { Rect bounds{}, popup{}; std::uint32_t revision{}; bool visible{}; };
    mutable std::array<PaintedControl, Capacity> painted_controls_{};
    mutable bool painted_{};
    static bool intersects(Rect a, Rect b) {
        return !a.empty() && !b.empty() &&
            static_cast<std::int64_t>(a.x) < static_cast<std::int64_t>(b.x) + b.width &&
            static_cast<std::int64_t>(b.x) < static_cast<std::int64_t>(a.x) + a.width &&
            static_cast<std::int64_t>(a.y) < static_cast<std::int64_t>(b.y) + b.height &&
            static_cast<std::int64_t>(b.y) < static_cast<std::int64_t>(a.y) + a.height;
    }
    void remember(const sdk::Canvas& canvas) const {
        for (std::size_t i = 0; i < count_; ++i) {
            const auto& control = widgets_[i].control();
            painted_controls_[i] = {control.bounds(), widgets_[i].popup_bounds(canvas),
                                    control.revision(), control.visible()};
            control.acknowledge_paint();
        }
        painted_ = true;
    }

    void refresh_focus() const {
        if (focus_index_ >= count_ || !widgets_[focus_index_].focusable())
            static_cast<void>(move_focus(1));
        else
            widgets_[focus_index_].set_focused(true);
    }

    void set_focus(const std::size_t index) const {
        if (focus_index_ < count_ && focus_index_ != index)
            widgets_[focus_index_].set_focused(false);
        focus_index_ = index;
        if (focus_index_ < count_) widgets_[focus_index_].set_focused(true);
    }

    bool move_focus(const int direction) const {
        if (count_ == 0U) return false;
        std::size_t candidate = focus_index_ < count_ ? focus_index_
                                                     : (direction > 0 ? count_ - 1U : 0U);
        for (std::size_t visited = 0U; visited < count_; ++visited) {
            if (direction > 0)
                candidate = (candidate + 1U) % count_;
            else
                candidate = candidate == 0U ? count_ - 1U : candidate - 1U;
            if (widgets_[candidate].focusable()) {
                set_focus(candidate);
                return true;
            }
        }
        set_focus(no_focus);
        return false;
    }

    WidgetRef widgets_[Capacity]{};
    std::size_t count_{};
    mutable std::size_t focus_index_{no_focus};
};

}  // namespace calc::ui

#endif
