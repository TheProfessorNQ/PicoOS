#pragma once
#include "engine.hpp"
#include "colors.hpp"
#include "geometry.hpp"
#include "tumble_frames.hpp"
#include <calc/ui.hpp>

namespace dice {
constexpr unsigned max_individual_toss = 5;

// Count physical dice across the complete expression, including repeated terms.
// A zero side count means the normal, individual-die animation.
inline Error choose_toss(const Roll& roll, Random random, void* context, unsigned& sides) {
    sides = 0;
    if (roll.count <= max_individual_toss) return {};
    std::array<std::uint16_t,max_dice> sorted{}, leaders{};
    for (unsigned i=0; i<roll.count; ++i) sorted[i] = roll.dice[i].sides;
    std::sort(sorted.begin(), sorted.begin()+roll.count);
    unsigned highest=0, tied=0;
    for (unsigned first=0; first<roll.count;) {
        unsigned end=first+1;
        while (end<roll.count && sorted[end]==sorted[first]) ++end;
        const unsigned count=end-first;
        if (count>highest) { highest=count; tied=0; }
        if (count==highest) leaders[tied++]=sorted[first];
        first=end;
    }
    if (std::find(leaders.begin(),leaders.begin()+tied,20)!=leaders.begin()+tied) {
        sides=20;
        return {};
    }
    unsigned index=0;
    if (tied>1 && uniform_index(tied,random,context,index)!=SampleResult::ok)
        return {"Animation tie-break unavailable",0};
    sides=leaders[index];
    return {};
}

constexpr CalcColor background = CALC_COLOR_RGB(16, 15, 25);
constexpr CalcColor white = CALC_COLOR_RGB(255, 241, 221);
constexpr CalcColor muted = CALC_COLOR_RGB(175, 162, 166);
constexpr CalcColor gold = CALC_COLOR_RGB(244, 188, 94);
struct Point { int x, y; };
// Build the visible faces and edges in one reusable packed tile. All supported
// poses fit the largest (80 px) splash die. Only one foreground renderer runs.
class DieTile {
public:
    static constexpr int max_size = 80;
    void clear(int size) {
        size_ = size;
        width_ = (size + 1) & ~1; // Whole bytes per row, including odd-sized dice.
        std::fill_n(pixels_.begin(), bytes(), std::uint8_t{0});
    }
    void pixel(int x, int y, unsigned color) {
        const unsigned i = static_cast<unsigned>(y * width_ + x);
        auto& b = pixels_[i / 2];
        b = static_cast<std::uint8_t>((i & 1) ? (b & 0xf0) | color : (b & 0x0f) | (color << 4));
    }
    CalcResult draw(const calc::sdk::Canvas& c, int x, int y, std::span<const CalcColor> palette) const {
        const auto result = c.indexed4(x,y,width_,size_,palette,{pixels_.data(),bytes()});
        if (result != CALC_ERROR_INCOMPATIBLE_ABI) return result;
        for (int row = 0; row < size_; ++row) {
            for (int col = 0; col < size_;) {
                const unsigned i = static_cast<unsigned>(row * width_ + col);
                const auto color = at(i);
                int width = 1;
                while (col + width < size_ && at(i + width) == color) ++width;
                if (color != 0) {
                    const auto r = c.rectangle(x + col, y + row, width, 1, palette[color]);
                    if (r != CALC_OK) return r;
                }
                col += width;
            }
        }
        return CALC_OK;
    }
private:
    std::size_t bytes() const { return static_cast<std::size_t>(width_ * size_) / 2; }
    unsigned at(unsigned i) const { return (i & 1) ? pixels_[i / 2] & 15U : pixels_[i / 2] >> 4; }
    int size_{};
    int width_{};
    std::array<std::uint8_t, max_size * max_size / 2> pixels_{};
};
inline void line(DieTile& tile, Point a, Point b, unsigned color) {
    const int dx = a.x < b.x ? b.x-a.x : a.x-b.x, sx = a.x < b.x ? 1 : -1;
    const int dy = -(a.y < b.y ? b.y-a.y : a.y-b.y), sy = a.y < b.y ? 1 : -1;
    int error = dx+dy;
    for (;;) {
        tile.pixel(a.x, a.y, color);
        if (a.x == b.x && a.y == b.y) return;
        const int twice = error * 2;
        if (twice >= dy) { error += dy; a.x += sx; }
        if (twice <= dx) { error += dx; a.y += sy; }
    }
}
inline void triangle(DieTile& tile, Point a, Point b, Point d, unsigned color) {
    const auto edge = [](Point p, Point q, Point r) { return (r.x-p.x)*(q.y-p.y)-(r.y-p.y)*(q.x-p.x); };
    const int left = std::min({a.x,b.x,d.x}), right = std::max({a.x,b.x,d.x});
    const int top = std::min({a.y,b.y,d.y}), bottom = std::max({a.y,b.y,d.y});
    for (int y=top; y<=bottom; ++y) {
        int first = right+1, last = left-1;
        for (int x=left; x<=right; ++x) {
            const Point p{x,y}; const auto u=edge(a,b,p), v=edge(b,d,p), w=edge(d,a,p);
            if ((u>=0 && v>=0 && w>=0) || (u<=0 && v<=0 && w<=0)) { first=std::min(first,x); last=x; }
        }
        for (int x=first; x<=last; ++x) tile.pixel(x,y,color);
    }
}
inline CalcColor shade(CalcColor color,unsigned light) {
    return CALC_COLOR_RGB(((color>>16)&255)*light/255,((color>>8)&255)*light/255,(color&255)*light/255);
}
inline unsigned shown_face(const Die& d) {
    return d.kind==DieKind::tens ? (d.face%10)*10 : d.kind==DieKind::units ? d.face%10 : d.face;
}
inline Text<16> face_text(unsigned face,DieKind kind) {
    Text<16> t;
    if(kind==DieKind::tens){if(face%10==0)t.add("00");else t.integer((face%10)*10);}
    else t.integer(kind==DieKind::units?face%10:face);
    return t;
}
inline CalcResult die(const calc::sdk::Canvas& c,int x,int y,unsigned sides,unsigned face,int size,
                      unsigned color=0,DieKind kind=DieKind::ordinary) {
    const auto& scheme=schemes[color<scheme_count?color:0];
    const geometry::Mesh* mesh=nullptr;
    switch(sides){
        case 4:mesh=&geometry::d4;break;case 6:mesh=&geometry::d6;break;
        case 8:mesh=&geometry::d8;break;case 10:mesh=&geometry::d10;break;
        case 12:mesh=&geometry::d12;break;case 20:mesh=&geometry::d20;break;
        default:break;
    }
    const auto t=face_text(face,kind);
    if(!mesh){
        // Nonstandard side counts get a neutral token, not a fictitious solid.
        auto r=c.rectangle(x+3,y+size/4,static_cast<unsigned>(size-6),static_cast<unsigned>(size/2),shade(scheme.body,210));
        if(r!=CALC_OK)return r;
        return c.text(x+(size-static_cast<int>(t.size)*6)/2,y+size/2-3,t.view(),scheme.ink);
    }
    if (size <= 0 || size > DieTile::max_size) return CALC_ERROR_INVALID_ARGUMENT;
    static DieTile tile;
    tile.clear(size);
    std::array<CalcColor,12> palette{background,scheme.edge};
    const auto project=[&](geometry::Point p){return Point{p.x*size/100,p.y*size/100};};
    for(unsigned f=0;f<mesh->count;++f){
        const auto& polygon=mesh->faces[f];
        palette[f+2]=shade(scheme.body,polygon.shade);
        for(unsigned i=1;i+1<polygon.count;++i){
            triangle(tile,project(polygon.points[0]),project(polygon.points[i]),project(polygon.points[i+1]),f+2);
        }
    }
    for(unsigned f=0;f<mesh->count;++f){
        const auto& polygon=mesh->faces[f];
        for(unsigned i=0;i<polygon.count;++i){
            line(tile,project(polygon.points[i]),project(polygon.points[(i+1)%polygon.count]),1);
        }
    }
    const auto r=tile.draw(c,x,y,{palette.data(),mesh->count+2});
    if(r!=CALC_OK)return r;
    // Small triangular/kite faces need scale 1 for a two-digit result.
    const unsigned scale=size>=60 && (t.size==1 || sides==6 || sides==12)?2U:1U;
    const auto anchor=project(mesh->label);
    return c.text(x+anchor.x-static_cast<int>(t.size*6*scale)/2,y+anchor.y-static_cast<int>(7*scale)/2,t.view(),scheme.ink,scale);
}
class ColorPreview : public calc::ui::Control {
public:
    ColorPreview():Control(44,{8,202,304,68}){}
    unsigned color{};
    void set_color(unsigned value){if(value!=color){color=value;invalidate();}}
    bool focusable()const{return false;}
    calc::ui::Action handle(const CalcInputEvent&){return calc::ui::Action::ignored;}
    CalcResult draw(const calc::sdk::Canvas& c)const{
        auto r=c.rectangle(x(),y(),width(),height(),background);if(r!=CALC_OK)return r;
        r=die(c,86,202,20,20,64,color);if(r!=CALC_OK)return r;
        return die(c,172,202,6,6,64,color);
    }
};
class ResultArt : public calc::ui::Control {
public:
    ResultArt() : Control(30,{8,62,304,168}) {}
    const Roll* roll{};
    unsigned preferred{};
    static constexpr unsigned resting = 6;
    unsigned pose = resting;
    unsigned representative_sides{};
    CalcResult draw_tumble(const calc::sdk::Canvas& canvas) const {
        const unsigned count = representative_sides ? 1U : roll->count;
        const unsigned size = count <= 3 ? 64U : 32U;
        const int spacing = count <= 3 ? 73 : 50;
        constexpr std::array<unsigned,6> sides{4,6,8,10,12,20};
        std::array<std::uint8_t,2048> doubled;
        for (unsigned i=0; i<count; ++i) {
            const auto die_sides = representative_sides ? representative_sides : roll->dice[i].sides;
            const auto shape = std::find(sides.begin(),sides.end(),die_sides) - sides.begin();
            const auto& tile = geometry::tumble[shape][pose];
            const auto& scheme = schemes[representative_sides ? preferred : roll->dice[i].color];
            const std::array<CalcColor,8> palette{background, shade(scheme.body,110),
                shade(scheme.body,137),shade(scheme.body,164),shade(scheme.body,191),
                shade(scheme.body,218),shade(scheme.body,245),scheme.edge};
            std::span<const std::uint8_t> pixels = tile;
            if (size==64) {
                for (unsigned y=0; y<32; ++y) {
                    auto* dst = doubled.data()+y*64;
                    for (unsigned j=0; j<16; ++j) {
                        const auto pair = tile[y*16+j];
                        dst[2*j] = static_cast<std::uint8_t>((pair>>4)*17);
                        dst[2*j+1] = static_cast<std::uint8_t>((pair&15)*17);
                    }
                    std::copy_n(dst,32,dst+32);
                }
                pixels = doubled;
            }
            const int x = (320-static_cast<int>(size)-static_cast<int>(count-1)*spacing)/2
                + static_cast<int>(i)*spacing;
            const auto result = canvas.indexed4(x,104,size,size,palette,pixels);
            if (result!=CALC_OK) return result;
        }
        return CALC_OK;
    }
    bool focusable() const { return false; }
    calc::ui::Action handle(const CalcInputEvent&) { return calc::ui::Action::ignored; }
    CalcResult draw(const calc::sdk::Canvas& c) const {
        auto r=c.rectangle(x(),y(),width(),height(),background);if(r!=CALC_OK)return r;
        if (!roll) {
            r=die(c,120,79,20,20,80,preferred);if(r!=CALC_OK)return r;
            r=c.text(61,181,"YOUR NEXT ADVENTURE AWAITS",gold);if(r!=CALC_OK)return r;
            return c.text(49,204,"Type a roll or choose a die above",muted);
        }
        if (pose != resting) {
            Text<24> label; label.add("Rolling");
            if (representative_sides) { label.add(" D"); label.integer(representative_sides); }
            r=c.text(160-static_cast<int>(label.size)*6,67,label.view(),gold,2);
            if (r!=CALC_OK) return r;
            return draw_tumble(c);
        }
        Text<40> total; total.add("= ");total.number(roll->total);
        const auto scale=total.size<=24 ? 2U:1U;
        r=c.text(160-static_cast<int>(total.size*6*scale)/2,67,total.view(),gold,scale);if(r!=CALC_OK)return r;
        if (roll->count && roll->count<=max_result_drawings) {
            const int size=roll->count<=3?66:43;
            const int step=size+7;
            const int start=(320-static_cast<int>(roll->count)*step+7)/2;
            for(unsigned i=0;i<roll->count;++i) {
                const int dx=start+static_cast<int>(i)*step;
                r=die(c,dx,104,roll->dice[i].sides,roll->dice[i].face,size,roll->dice[i].color,roll->dice[i].kind);if(r!=CALC_OK)return r;
                Text<16> label; if(roll->dice[i].kind==DieKind::tens)label.add("TENS");
                else if(roll->dice[i].kind==DieKind::units)label.add("UNITS");
                else {label.add("D");label.integer(roll->dice[i].sides);}
                r=c.text(dx+(size-static_cast<int>(label.size)*6)/2,104+size+9,label.view(),muted);if(r!=CALC_OK)return r;
            }
        } else {
            Text<48> summary;summary.integer(roll->count);summary.add(" DICE / individual values");
            r=c.text(12,99,summary.view(),muted);if(r!=CALC_OK)return r;
            for(unsigned i=0;i<roll->count && i<36;++i){
                Text<16> face;face.integer(i+1);face.add(":");face.add(face_text(roll->dice[i].face,roll->dice[i].kind).view());
                r=c.text(12+static_cast<int>(i%6)*49,118+static_cast<int>(i/6)*13,face.view(),white);if(r!=CALC_OK)return r;
            }
            r=c.text(12,204,roll->count>36?"F8 DETAILS: remaining dice and full roll":"F8 DETAILS: die types and full expression",muted);if(r!=CALC_OK)return r;
            return c.text(12,219,"Enter: roll again",muted);
        }
        Text<80> values; values.add("Faces: ");
        for(unsigned i=0;i<roll->count && i<8;++i) { if(i)values.add(", ");values.add(face_text(roll->dice[i].face,roll->dice[i].kind).view()); }
        if(roll->count>8)values.add(" ...");
        r=c.text(12,204,slice(values.view(),0,49),white);if(r!=CALC_OK)return r;
        return c.text(12,219,"F8: full roll     Enter: roll again",muted);
    }
};
}
