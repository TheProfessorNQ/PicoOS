#ifndef CALC_SLIDER_HPP
#define CALC_SLIDER_HPP

#include <calc/ui.hpp>

namespace calc::ui {

enum class SliderValuePosition { none, left, right };

// Horizontal, allocation-free keyboard slider. Ticks are visual divisions;
// value steps are independent. Form owns page/layer restoration as usual.
class Slider final : public Control {
public:
    Slider(std::uint16_t id, Rect bounds, Style style = default_style)
        : Control(id, bounds, style) {}
    [[nodiscard]] bool focusable() const { return true; }
    [[nodiscard]] bool advance_focus_on_activation() const { return true; }
    [[nodiscard]] std::int32_t minimum() const { return minimum_; }
    [[nodiscard]] std::int32_t maximum() const { return maximum_; }
    [[nodiscard]] std::int32_t value() const { return value_; }
    [[nodiscard]] std::uint32_t step() const { return step_; }
    [[nodiscard]] std::uint32_t tick_count() const { return ticks_; }
    [[nodiscard]] SliderValuePosition value_position() const { return value_position_; }

    bool set_range(std::int32_t minimum, std::int32_t maximum) {
        if (minimum > maximum) return false;
        if (minimum_ != minimum || maximum_ != maximum) {
            minimum_ = minimum; maximum_ = maximum;
            value_ = std::clamp(value_, minimum_, maximum_); invalidate();
        }
        return true;
    }
    void set_value(std::int32_t value) { value_ = std::clamp(value, minimum_, maximum_); }
    bool set_step(std::uint32_t step) {
        if (step == 0) return false;
        step_ = step; return true;
    }
    void set_tick_count(std::uint32_t count) {
        if (ticks_ != count) { ticks_ = count; invalidate(); }
    }
    void set_value_position(SliderValuePosition position) {
        if (value_position_ != position) { value_position_ = position; invalidate(); }
    }
    void invalidate() const { painted_ = false; }

    Action handle(const CalcInputEvent& event) {
        if (!enabled() || !visible() || event.type != CALC_INPUT_EVENT_KEY_DOWN) return Action::ignored;
        const auto old = value_;
        const bool shifted = (event.modifiers & CALC_INPUT_MODIFIER_SHIFT) != 0;
        if (event.key == CALC_KEY_HOME || (shifted && event.key == CALC_KEY_LEFT)) value_ = minimum_;
        else if (event.key == CALC_KEY_END || (shifted && event.key == CALC_KEY_RIGHT)) value_ = maximum_;
        else if (event.key == CALC_KEY_LEFT)
            value_ = static_cast<std::int32_t>(std::max<std::int64_t>(minimum_,static_cast<std::int64_t>(value_)-step_));
        else if (event.key == CALC_KEY_RIGHT)
            value_ = static_cast<std::int32_t>(std::min<std::int64_t>(maximum_,static_cast<std::int64_t>(value_)+step_));
        else if (event.key == CALC_KEY_CONFIRM) return Action::activated;
        else return Action::ignored;
        // Consume an arrow at an endpoint instead of letting Form move focus.
        return old == value_ ? Action::handled : Action::changed;
    }

    CalcResult draw(const sdk::Canvas& canvas) const { return paint(canvas, false); }
    CalcResult draw_updates(const sdk::Canvas& canvas) const { return paint(canvas, true); }

private:
    struct Number {
        std::array<char,12> bytes{};
        std::size_t size{};
        explicit Number(std::int32_t value) {
            const bool negative=value<0;
            auto magnitude=static_cast<std::uint32_t>(negative ? -static_cast<std::int64_t>(value) : value);
            std::array<char,10> reversed{}; std::size_t count{};
            do { reversed[count++]=static_cast<char>('0'+magnitude%10); magnitude/=10; } while(magnitude);
            if(negative) bytes[size++]='-';
            while(count) bytes[size++]=reversed[--count];
        }
        std::string_view text() const { return {bytes.data(),size}; }
    };
    struct Layout { Rect track, label; std::int32_t start{}, end{}, center{}; };
    std::uint32_t text_scale() const { return std::max<std::uint32_t>(1U,style().text_scale); }
    Layout layout() const {
        Layout out; out.track=bounds(); out.center=y()+static_cast<std::int32_t>(height()/2U);
        if(value_position_ != SliderValuePosition::none) {
            const auto digits=std::max(Number(minimum_).size,Number(maximum_).size);
            const auto label_width=static_cast<std::uint32_t>(std::min<std::uint64_t>(width(),digits*6ULL*text_scale()));
            const auto gap=std::min<std::uint32_t>(6U,width()-label_width);
            out.track.width-=label_width+gap;
            out.label={x(),y(),label_width,height()};
            if(value_position_==SliderValuePosition::left) out.track.x+=static_cast<std::int32_t>(label_width+gap);
            else out.label.x+=static_cast<std::int32_t>(out.track.width+gap);
        }
        const auto inset=std::min<std::uint32_t>(5U,out.track.width/2U);
        out.start=out.track.x+static_cast<std::int32_t>(inset);
        out.end=out.track.x+static_cast<std::int32_t>(out.track.width>inset ? out.track.width-inset-1U : 0U);
        out.end=std::max(out.start,out.end);
        return out;
    }
    std::int32_t thumb_x(const Layout& geometry,std::int32_t value) const {
        const auto range=static_cast<std::uint64_t>(static_cast<std::int64_t>(maximum_)-minimum_);
        if(range==0) return geometry.start;
        const auto offset=static_cast<std::uint64_t>(static_cast<std::int64_t>(value)-minimum_);
        const auto span=static_cast<std::uint32_t>(geometry.end-geometry.start);
        return geometry.start+static_cast<std::int32_t>((offset*span+range/2U)/range);
    }
    Rect thumb_bounds(const Layout& geometry,std::int32_t value) const {
        // Include the marker's one-pixel extension above and below the circle.
        return {thumb_x(geometry,value)-5,geometry.center-6,11,13};
    }
    CalcResult scene(const sdk::Canvas& canvas,const Layout& geometry) const {
        auto result=detail::fill_if_opaque(canvas,*this);
        if(result!=CALC_OK) return result;
        const auto track_color=enabled() ? style().border : style().disabled_foreground;
        const auto fill_color=enabled() ? style().accent : style().disabled_foreground;
        if(geometry.track.width!=0) {
            const auto span=static_cast<std::uint32_t>(geometry.end-geometry.start);
            // At most one mark per pixel; requested positions are evenly rounded
            // between endpoints. A single tick is centered; zero hides ticks.
            const auto count=std::min(ticks_,span+1U);
            for(std::uint32_t i=0;i<count;++i) {
                const auto offset=count==1 ? span/2U :
                    static_cast<std::uint32_t>((static_cast<std::uint64_t>(i)*span+(count-1U)/2U)/(count-1U));
                const auto px=geometry.start+static_cast<std::int32_t>(offset);
                result=canvas.rectangle(px,geometry.center-9,1,3,track_color);
                if(result==CALC_OK) result=canvas.rectangle(px,geometry.center+7,1,3,track_color);
                if(result!=CALC_OK) return result;
            }
            result=canvas.rectangle(geometry.start,geometry.center-1,span+1U,3,track_color);
            const auto thumb=thumb_x(geometry,value_);
            if(result==CALC_OK && thumb>geometry.start)
                result=canvas.rectangle(geometry.start,geometry.center-1,static_cast<std::uint32_t>(thumb-geometry.start),3,fill_color);
            if(result!=CALC_OK) return result;
            // Small round pixel thumb with a visible focus ring.
            constexpr unsigned widths[]{5,7,9,11,11,11,11,11,9,7,5};
            for(unsigned row=0;row<11;++row) {
                const auto width=widths[row];
                result=canvas.rectangle(thumb-static_cast<int>(width/2U),geometry.center-5+static_cast<int>(row),
                    width,1,border_for_state());
                if(result!=CALC_OK) return result;
            }
            // Three-pixel body; only its middle column extends beyond the circle.
            result=canvas.rectangle(thumb-1,geometry.center-5,3,11,foreground_for_state());
            if(result==CALC_OK) result=canvas.rectangle(thumb,geometry.center-6,1,1,foreground_for_state());
            if(result==CALC_OK) result=canvas.rectangle(thumb,geometry.center+6,1,1,foreground_for_state());
            if(result!=CALC_OK) return result;
        }
        if(!geometry.label.empty()) {
            const Number number(value_);
            sdk::ClippedCanvas clip(canvas,geometry.label.x,geometry.label.y,geometry.label.width,geometry.label.height);
            result=clip.canvas().text(geometry.label.x,geometry.center-static_cast<int>(7U*text_scale()/2U),
                number.text(),foreground_for_state(),text_scale());
        }
        return result;
    }
    CalcResult paint(const sdk::Canvas& canvas,bool incremental) const {
        if(!visible() || bounds().empty()) { invalidate(); return CALC_OK; }
        const auto geometry=layout();
        const bool full=!incremental || !painted_ || !opaque() || painted_bounds_!=bounds() ||
            painted_style_!=style() || painted_enabled_!=enabled();
        const auto render=[&](Rect area) {
            sdk::ClippedCanvas outer(canvas,x(),y(),width(),height());
            const auto bounded=outer.canvas();
            sdk::ClippedCanvas clip(bounded,area.x,area.y,area.width,area.height);
            return scene(clip.canvas(),geometry);
        };
        CalcResult result=CALC_OK;
        if(full) result=render(bounds());
        else if(value_!=painted_value_ || focused()!=painted_focused_) {
            if(geometry.track.width!=0) {
                auto a=thumb_bounds(geometry,painted_value_), b=thumb_bounds(geometry,value_);
                if(a.x>b.x) std::swap(a,b);
                if(b.x-a.x<=11) result=render({a.x,a.y,static_cast<std::uint32_t>(b.x-a.x)+11U,a.height});
                else {
                    result=render(a);
                    if(result==CALC_OK) result=render(b);
                    if(result==CALC_OK) result=render({a.x+11,geometry.center-1,static_cast<std::uint32_t>(b.x-a.x-11),3});
                }
            }
            if(result==CALC_OK && value_!=painted_value_ && !geometry.label.empty()) {
                const Number before(painted_value_), after(value_);
                std::size_t prefix{};
                while(prefix<std::min(before.size,after.size) && before.bytes[prefix]==after.bytes[prefix]) ++prefix;
                result=render({geometry.label.x+static_cast<std::int32_t>(prefix*6U*text_scale()),
                    geometry.center-static_cast<int>(7U*text_scale()/2U),
                    static_cast<std::uint32_t>((std::max(before.size,after.size)-prefix)*6U*text_scale()),7U*text_scale()});
            }
        }
        if(result!=CALC_OK) { invalidate(); return result; }
        painted_=true; painted_value_=value_; painted_focused_=focused();
        painted_bounds_=bounds(); painted_style_=style(); painted_enabled_=enabled();
        return CALC_OK;
    }
    std::int32_t minimum_{},maximum_{100},value_{};
    std::uint32_t step_{1},ticks_{11};
    SliderValuePosition value_position_{SliderValuePosition::right};
    mutable bool painted_{},painted_focused_{},painted_enabled_{};
    mutable std::int32_t painted_value_{};
    mutable Rect painted_bounds_{};
    mutable Style painted_style_{};
};

} // namespace calc::ui
#endif
