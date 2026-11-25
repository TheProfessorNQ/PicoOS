#pragma once
#include "engine.hpp"
#include "colors.hpp"
#include "geometry.hpp"
#include "tumble_frames.hpp"
#include <calc/ui.hpp>

namespace dice {
constexpr CalcColor background = CALC_COLOR_RGB(16, 15, 25);
constexpr CalcColor white = CALC_COLOR_RGB(255, 241, 221);
constexpr CalcColor muted = CALC_COLOR_RGB(175, 162, 166);
constexpr CalcColor gold = CALC_COLOR_RGB(244, 188, 94);
struct Point { int x, y; };
inline CalcResult line(const calc::sdk::Canvas& c, Point a, Point b, CalcColor color) {
    const int dx = a.x < b.x ? b.x-a.x : a.x-b.x, sx = a.x < b.x ? 1 : -1;
    const int dy = -(a.y < b.y ? b.y-a.y : a.y-b.y), sy = a.y < b.y ? 1 : -1;
    int error = dx+dy;
    for (;;) {
        auto r = c.rectangle(a.x, a.y, 1, 1, color); if (r != CALC_OK) return r;
        if (a.x == b.x && a.y == b.y) return CALC_OK;
        const int twice = error * 2;
        if (twice >= dy) { error += dy; a.x += sx; }
        if (twice <= dx) { error += dx; a.y += sy; }
    }
}
inline CalcResult triangle(const calc::sdk::Canvas& c, Point a, Point b, Point d, CalcColor color) {
    const auto edge = [](Point p, Point q, Point r) { return (r.x-p.x)*(q.y-p.y)-(r.y-p.y)*(q.x-p.x); };
    const int left = std::min({a.x,b.x,d.x}), right = std::max({a.x,b.x,d.x});
    const int top = std::min({a.y,b.y,d.y}), bottom = std::max({a.y,b.y,d.y});
    for (int y=top; y<=bottom; ++y) {
        int first = right+1, last = left-1;
        for (int x=left; x<=right; ++x) {
            const Point p{x,y}; const auto u=edge(a,b,p), v=edge(b,d,p), w=edge(d,a,p);
            if ((u>=0 && v>=0 && w>=0) || (u<=0 && v<=0 && w<=0)) { first=std::min(first,x); last=x; }
        }
        if (last >= first) { const auto r=c.rectangle(first,y,static_cast<unsigned>(last-first+1),1,color); if (r!=CALC_OK) return r; }
    }
    return CALC_OK;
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
    const auto project=[&](geometry::Point p){return Point{x+p.x*size/100,y+p.y*size/100};};
    for(unsigned f=0;f<mesh->count;++f){
        const auto& polygon=mesh->faces[f];
        for(unsigned i=1;i+1<polygon.count;++i){
            auto r=triangle(c,project(polygon.points[0]),project(polygon.points[i]),project(polygon.points[i+1]),shade(scheme.body,polygon.shade));
            if(r!=CALC_OK)return r;
        }
    }
    for(unsigned f=0;f<mesh->count;++f){
        const auto& polygon=mesh->faces[f];
        for(unsigned i=0;i<polygon.count;++i){
            auto r=line(c,project(polygon.points[i]),project(polygon.points[(i+1)%polygon.count]),scheme.edge);
            if(r!=CALC_OK)return r;
        }
    }
    // Small triangular/kite faces need scale 1 for a two-digit result.
    const unsigned scale=size>=60 && (t.size==1 || sides==6 || sides==12)?2U:1U;
    const auto anchor=project(mesh->label);
    return c.text(anchor.x-static_cast<int>(t.size*6*scale)/2,anchor.y-static_cast<int>(7*scale)/2,t.view(),scheme.ink,scale);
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
    CalcResult draw_tumble(const calc::sdk::Canvas& canvas) const {
        const unsigned count = std::min(roll->count, 6U);
        const unsigned size = count <= 3 ? 64U : 32U;
        const int spacing = count <= 3 ? 73 : 50;
        constexpr std::array<unsigned,6> sides{4,6,8,10,12,20};
        std::array<std::uint8_t,2048> doubled;
        for (unsigned i=0; i<count; ++i) {
            const auto& d = roll->dice[i];
            const auto shape = std::find(sides.begin(),sides.end(),d.sides) - sides.begin();
            const auto& tile = geometry::tumble[shape][pose];
            const auto& scheme = schemes[d.color];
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
            r=c.text(118,67,"Rolling",gold,2);
            if (r!=CALC_OK) return r;
            return draw_tumble(c);
        }
        Text<40> total; total.add("= ");total.number(roll->total);
        const auto scale=total.size<=24 ? 2U:1U;
        r=c.text(160-static_cast<int>(total.size*6*scale)/2,67,total.view(),gold,scale);if(r!=CALC_OK)return r;
        if (roll->count<=6 && roll->count) {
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
