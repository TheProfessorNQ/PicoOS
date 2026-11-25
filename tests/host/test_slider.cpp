#include <calc/slider.hpp>
#include "terminal_raster.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
void check(bool ok,const char* message) {
    if(!ok) { std::cerr<<message<<'\n'; std::exit(1); }
}
CalcInputEvent key(CalcKey code,std::uint32_t modifiers=0) {
    return {sizeof(CalcInputEvent),CALC_INPUT_EVENT_KEY_DOWN,static_cast<std::uint32_t>(code),modifiers,0,0};
}
void behavior() {
    using namespace calc::ui;
    Slider slider(1,{12,30,296,32});
    Button next(2,{12,100,100,24},"Next");
    Form<2> form; form.add(slider); form.add(next);
    check(form.focused_id()==1,"slider receives focus");
    check(!slider.set_range(10,-10) && !slider.set_step(0),"bad range/zero step rejected");
    check(slider.set_range(-50,50) && slider.set_step(7),"range and step configured");
    slider.set_value(49);
    check(form.handle(key(CALC_KEY_RIGHT)).action==Action::changed && slider.value()==50,"step saturates maximum");
    check(form.handle(key(CALC_KEY_RIGHT)).action==Action::handled && form.focused_id()==1,"endpoint arrow retains focus");
    form.handle(key(CALC_KEY_HOME)); check(slider.value()==-50,"Home selects minimum");
    form.handle(key(CALC_KEY_RIGHT)); check(slider.value()==-43,"step is independent of ticks");
    slider.set_tick_count(5); check(slider.value()==-43 && slider.tick_count()==5,"ticks do not snap the value");
    form.handle(key(CALC_KEY_RIGHT,CALC_INPUT_MODIFIER_SHIFT)); check(slider.value()==50,"shift Right maximum");
    form.handle(key(CALC_KEY_LEFT,CALC_INPUT_MODIFIER_SHIFT)); check(slider.value()==-50,"shift Left minimum");
    form.handle(key(CALC_KEY_BACKSPACE)); check(form.focused_id()==1 && slider.value()==-50,"Backspace is a no-op");
    form.handle(key(CALC_KEY_CONFIRM)); check(form.focused_id()==2,"Enter advances");
    form.handle(key(CALC_KEY_TAB,CALC_INPUT_MODIFIER_ALT)); check(form.focused_id()==1,"Alt Tab reverses focus");
    slider.set_enabled(false); form.handle(key(CALC_KEY_TAB)); check(form.focused_id()==2,"disabled slider skipped");
    check(slider.handle(key(CALC_KEY_RIGHT))==Action::ignored,"disabled slider cannot change");
    slider.set_enabled(true);
    slider.set_range(std::numeric_limits<std::int32_t>::min(),std::numeric_limits<std::int32_t>::max());
    slider.set_step(std::numeric_limits<std::uint32_t>::max()); slider.set_value(0);
    slider.handle(key(CALC_KEY_LEFT)); check(slider.value()==std::numeric_limits<std::int32_t>::min(),"negative saturation without overflow");
    slider.handle(key(CALC_KEY_RIGHT)); check(slider.value()==std::numeric_limits<std::int32_t>::max(),"full signed range without overflow");
    slider.set_range(4,4); slider.handle(key(CALC_KEY_RIGHT)); check(slider.value()==4,"fixed range is stable");
}
void painting() {
    using namespace calc::ui;
    TerminalRaster actual,expected;
    const calc::sdk::Canvas canvas(&actual.api),reference(&expected.api);
    Style style=default_style; style.background=0; style.accent=0x106cff;
    Slider slider(1,{10,20,296,32},style);
    // Independent full-render object must never consume the incremental object's state.
    Slider fresh(1,slider.bounds(),style);
    Form<1> form; form.add(slider);
    auto compare=[&]() {
        check(form.draw_updates(canvas,0)==CALC_OK,"slider incremental draw succeeds");
        fresh.set_bounds(slider.bounds()); fresh.set_style(slider.style()); fresh.set_enabled(slider.enabled());
        fresh.set_range(slider.minimum(),slider.maximum()); fresh.set_value(slider.value());
        fresh.set_tick_count(slider.tick_count()); fresh.set_value_position(slider.value_position());
        fresh.set_focused(slider.focused());
        reference.clear(0); check(fresh.draw(reference)==CALC_OK,"reference draws");
        check(actual.pixels==expected.pixels,"incremental pixels match full rendering");
    };
    compare(); actual.reset_counts(); compare();
    check(actual.rectangles==0 && actual.texts==0,"idle slider draws nothing");
    slider.set_value(1); compare();
    check(actual.filled_pixels<1000 && actual.clears==0,"one step redraws a small area only");
    for(auto position:{SliderValuePosition::left,SliderValuePosition::right,SliderValuePosition::none}) {
        slider.set_value_position(position); slider.set_range(-50,50);
        for(auto count:{0U,1U,5U,11U,21U,65535U}) {
            slider.set_tick_count(count);
            for(int v=-50;v<=50;++v) { slider.set_value(v); compare(); }
            for(int v=50;v>=-50;v-=17) { slider.set_value(v); compare(); }
        }
    }
    // Coalesced property changes paint only from the last displayed value.
    slider.set_tick_count(11); slider.set_value(0); compare(); actual.reset_counts();
    for(int i=0;i<30;++i) slider.set_value(i);
    compare(); check(actual.filled_pixels<2500,"batched moves do not fall back to whole-control repaint");
    slider.set_enabled(false); compare(); slider.set_enabled(true); compare();
    slider.set_value_position(SliderValuePosition::left); style.text_scale=2; slider.set_style(style); compare();
    slider.set_value(-10); compare(); slider.set_value(9); compare();
    slider.set_position(0,0); compare(); // Form restores old footprint.
    slider.set_visible(false); form.draw_updates(canvas,0);
    check(std::all_of(actual.pixels.begin(),actual.pixels.end(),[](auto p){return p==0;}),"hiding restores footprint");
    slider.set_visible(true); compare();
    slider.set_size(1,1); compare(); slider.set_size(0,0); compare();
    slider.set_bounds({10,20,296,32}); compare();
    slider.set_value(50); actual.fail=true;
    check(form.draw_updates(canvas,0)==CALC_ERROR_IO,"paint failure propagated");
    actual.fail=false; compare();
    slider.set_range(std::numeric_limits<std::int32_t>::min(),std::numeric_limits<std::int32_t>::max());
    slider.set_value(std::numeric_limits<std::int32_t>::min()); compare();
    slider.set_value(std::numeric_limits<std::int32_t>::max()); compare();
}
void ticks_and_focus() {
    using namespace calc::ui;
    TerminalRaster raster;
    const calc::sdk::Canvas canvas(&raster.api);
    Slider slider(1,{10,20,200,32}); slider.set_value_position(SliderValuePosition::none); slider.set_tick_count(5);
    slider.draw(canvas);
    std::vector<int> marks;
    for(int x=10;x<210;++x) if(raster.pixels[27*320+x]==slider.style().border) marks.push_back(x);
    check(marks==std::vector<int>({15,62,110,157,204}),"five evenly spaced ticks include endpoints");
    raster.reset_counts(); slider.set_focused(true); slider.draw_updates(canvas);
    check(raster.filled_pixels<300,"focus updates thumb only");
}
void popup_restoration() {
    using namespace calc::ui;
    TerminalRaster actual,expected;
    const calc::sdk::Canvas canvas(&actual.api),reference(&expected.api);
    Slider slider(1,{10,30,296,32});
    ComboBox combo(2,{12,8,110,24});
    constexpr std::string_view items[]{"First","Second","Third"};
    combo.set_items(items);
    Form<2> form; form.add(slider); form.add(combo);
    form.draw(canvas);
    form.focus(2); form.handle(key(CALC_KEY_CONFIRM)); form.draw_updates(canvas,0);
    slider.set_value(87); form.draw_updates(canvas,0);
    form.draw(reference);
    check(actual.pixels==expected.pixels,"popup remains above changing slider");
    form.handle(key(CALC_KEY_BACK)); form.draw_updates(canvas,0);
    reference.clear(0); form.draw(reference);
    check(actual.pixels==expected.pixels,"closing popup restores slider and ticks");
}
void thumb_marker_balance() {
    using namespace calc::ui;
    TerminalRaster raster;
    const calc::sdk::Canvas canvas(&raster.api);
    Style style=default_style;
    style.background=0; style.foreground=0xffffff; style.focus=0x106cff;
    Slider slider(1,{10,20,201,32},style);
    slider.set_value_position(SliderValuePosition::none);
    slider.set_tick_count(0); slider.set_value(50); slider.set_focused(true);
    check(slider.draw(canvas)==CALC_OK,"thumb balance renders");
    // Midpoint of the 201-pixel track, with no readout: x=110, y=36.
    // Inspect the rendered white mask, independently of the drawing rectangles.
    unsigned white_pixels=0;
    for(int dy=-7;dy<=7;++dy) for(int dx=-5;dx<=5;++dx) {
        const auto white=[&](int x,int y) {
            return raster.pixels[static_cast<std::size_t>((36+y)*320+110+x)]==style.foreground;
        };
        const bool ink=white(dx,dy);
        check(ink==white(-dx,dy) && ink==white(dx,-dy),"white marker symmetric on both thumb axes");
        const bool body=dx>=-1 && dx<=1 && dy>=-5 && dy<=5;
        const bool tip=dx==0 && (dy==-6 || dy==6);
        check(ink==(body || tip),"three-pixel pointer has single-pixel tips beyond both circle ends");
        if(ink) {
            ++white_pixels;
        }
    }
    check(white_pixels==35,"vertical marker has an 11-row body and two single-pixel tips");
}
}
int main() { behavior(); painting(); ticks_and_focus(); popup_restoration(); thumb_marker_balance(); std::cout<<"Slider behavior and pixel tests passed\n"; }
