#pragma once
#include <calc/ui.hpp>

namespace picoos::terminal_ui {
// Owned status text: callers may pass temporary formatted strings. Unchanged
// values do not invalidate the Form. No heap or retained framebuffer.
template<std::size_t Capacity = 96>
class TextLine : public calc::ui::Control {
public:
    TextLine(std::uint16_t id, calc::ui::Rect bounds, CalcColor foreground_color, CalcColor background_color)
        : Control(id, bounds) { set_foreground(foreground_color); set_background(background_color); }
    bool focusable() const { return false; }
    calc::ui::Action handle(const CalcInputEvent&) { return calc::ui::Action::ignored; }
    void set_text(std::string_view value_text) {
        const auto fitted = calc::ui::detail::fitted(value_text, bounds(), 0, 1);
        const auto size = std::min(fitted.size(), Capacity);
        // Capacity is deliberately larger than a screen-wide UTF-8 line where
        // used. Still truncate only at a character boundary.
        auto end = size;
        while (end < fitted.size() && end != 0 &&
               (static_cast<unsigned char>(fitted[end]) & 0xc0U) == 0x80U) --end;
        const auto value = fitted.substr(0,end);
        const std::string_view previous(bytes_.data(),size_);
        if (value == previous) return;
        std::size_t prefix{};
        while(prefix<std::min(value.size(),previous.size()) && value[prefix]==previous[prefix]) ++prefix;
        // A shared first UTF-8 byte is not necessarily a shared glyph.
        while(prefix!=0 && prefix<value.size() &&
              (static_cast<unsigned char>(value[prefix])&0xc0U)==0x80U) --prefix;
        const auto glyphs=[](std::string_view input) {
            return static_cast<std::size_t>(std::count_if(input.begin(),input.end(),
                [](char c) { return (static_cast<unsigned char>(c)&0xc0U)!=0x80U; }));
        };
        const auto first=glyphs(value.substr(0,prefix));
        const auto last=std::max(glyphs(value),glyphs(previous));
        invalidate({x()+static_cast<std::int32_t>(first*6U),y(),
            static_cast<std::uint32_t>((last-first)*6U),height()});
        std::copy(value.begin(), value.end(), bytes_.begin()); size_ = value.size();
    }
    CalcResult draw(const calc::sdk::Canvas& canvas) const {
        if (!visible()) return CALC_OK;
        auto result=canvas.rectangle(x(),y(),width(),height(),style().background);
        if(result==CALC_OK) result=canvas.text(x(),y(),{bytes_.data(),size_},style().foreground);
        return result;
    }
private:
    std::array<char,Capacity> bytes_{};
    std::size_t size_{};
};
}
