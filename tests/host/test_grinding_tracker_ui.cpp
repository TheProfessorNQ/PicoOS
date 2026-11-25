#include "app_ui_harness.hpp"
#include "grinding_model.hpp"
namespace {
using namespace picoos::grinding;
void seed(Harness& h) {
    Document d{}; d.unit=LengthUnit::millimeter;
    auto* b=add_rectangle(d,"TEST BLOCK",60'000'000,40'000'000);
    for(unsigned i=0;i<12;++i) {
        auto* p=add_point(*b,{static_cast<std::uint16_t>(100+i%4*200),static_cast<std::uint16_t>(100+i/4*300)},PointKind::measured);
        require(p!=nullptr,"seed point"); assign_point_name(*p,"POINT "+std::to_string(i));
        p->profile_nm=static_cast<std::int64_t>(i)*1000;
        p->flags=point_has_profile;
        if(i==0) p->projection_factor=500'000;
        if(i==1) p->projection_factor=750'000;
    }
    add_rectangle(d,"SECOND BLOCK",20'000'000,20'000'000);
    std::array<std::uint8_t,maximum_database_size> bytes{}; std::size_t size{};
    require(encode_document(d,bytes,size),"encode seed");
    h.files["blocks.grnd"]={reinterpret_cast<const char*>(bytes.data()),size};
}
void steady(const Harness& h,std::size_t begin,std::size_t end) {
    for(auto i=begin;i<=end;++i) require(h.frames[i].clears==0,"same-page update must not clear screen");
}
}
int main() {
    Harness list;seed(list);
    list.events={key(CALC_KEY_DOWN),key(CALC_KEY_UP),key(CALC_KEY_TAB)};
    auto reverse=key(CALC_KEY_TAB); reverse.modifiers=CALC_INPUT_MODIFIER_ALT;
    list.events.push_back(reverse);list.events.push_back(key(CALC_KEY_BACKSPACE));list.run();
    only_page_entries_clear(list,{0});
    require(list.frames[0].pixels==list.frames[2].pixels,"block selection restores pixels");
    require(list.frames[0].pixels==list.frames[4].pixels,"Alt Tab reverses block action");
    require(list.frames[5].rectangles.empty(),"Backspace does not redraw list");

    Harness map;seed(map);
    map.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_RIGHT),key(CALC_KEY_LEFT),key(CALC_KEY_TAB),reverse,
                key(CALC_KEY_FUNCTION_3),key(CALC_KEY_BACK)};
    map.run();steady(map,2,5);
    require(map.frames[1].pixels==map.frames[3].pixels,"point highlight restores all map pixels");
    require(map.frames[1].pixels==map.frames[5].pixels,"action navigation leaves map intact");
    require(same_content(map.frames[5],map.frames[7]),"partial map matches fresh restoration");
    for(auto r:map.frames[4].rectangles) require(r.y>=274,"action change only paints buttons");

    Harness point;seed(point);
    point.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_MENU),key(CALC_KEY_RIGHT),key(CALC_KEY_LEFT),key(CALC_KEY_BACKSPACE)};
    point.run();steady(point,3,5);
    require(point.frames[2].pixels==point.frames[4].pixels,"point cursor round trip restores pixels");
    for(auto r:point.frames[3].rectangles) require(r.width<=11 && r.height<=11,"cursor movement uses small patches");
    require(point.frames[5].rectangles.empty(),"unused key leaves point cursor steady");

    Harness dial;seed(dial);
    dial.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_4),text('4'),text('2'),key(CALC_KEY_CONFIRM),
                 key(CALC_KEY_UP),text('9'),text('9'),key(CALC_KEY_BACK)};
    for(unsigned i=0;i<11;++i) dial.events.push_back(key(CALC_KEY_DOWN));
    for(unsigned i=0;i<11;++i) dial.events.push_back(key(CALC_KEY_UP));
    dial.run();steady(dial,3,dial.events.size());
    require(dial.frames[6].pixels==dial.frames[9].pixels,"grid cancel restores saved dial and target");
    require(dial.frames[9].pixels==dial.frames[dial.events.size()].pixels,"vertical scrolling round trip restores grid");
    Document saved{};const auto& data=dial.files.at("blocks.grnd");
    require(decode_document({reinterpret_cast<const std::uint8_t*>(data.data()),data.size()},saved),"decode dial save");
    require(saved.blocks[0].points[11].dial_nm==42'000'000,"grid saves dial in sorted point");

    Harness setup;seed(setup);
    setup.events={key(CALC_KEY_FUNCTION_2),key(CALC_KEY_HOME),text('X'),key(CALC_KEY_END),
                  key(CALC_KEY_FUNCTION_2),key(CALC_KEY_MENU)};
    setup.run();steady(setup,2,6);
    require(same_content(setup.frames[4],setup.frames[6]),"rectangle-square-rectangle restores hidden fields");
    require(shows(setup.frames[4],80,51,"XBLOCK 3",0xe8f1f8U),"Home preserves default name before insertion");

    Harness polygon;seed(polygon);
    polygon.events={key(CALC_KEY_FUNCTION_2),key(CALC_KEY_FUNCTION_3),key(CALC_KEY_TAB),
                    key(CALC_KEY_TAB),key(CALC_KEY_CONFIRM),{},key(CALC_KEY_RIGHT),
                    key(CALC_KEY_LEFT),key(CALC_KEY_CONFIRM),key(CALC_KEY_BACKSPACE)};
    polygon.run();steady(polygon,6,10);
    require(polygon.frames[6].rectangles.empty(),"polygon idle does not paint");
    require(polygon.frames[5].pixels==polygon.frames[8].pixels,"polygon cursor round trip restores map");
    require(polygon.frames[5].pixels==polygon.frames[10].pixels,"adding/removing a vertex restores map and count");
    for(auto r:polygon.frames[7].rectangles) require(r.width<=11 && r.height<=11,"polygon cursor only repaints old/new marker");

    Harness error;seed(error);
    error.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_3),key(CALC_KEY_TAB),key(CALC_KEY_TAB),
                  text('0'),key(CALC_KEY_CONFIRM),key(CALC_KEY_CONFIRM),text('1'),{}};
    error.run();steady(error,3,9);
    require(shows(error.frames[7],8,196,"FACTOR: ABOVE 0 TO 1",0xfab84dU),"validation error displays immediately");
    require(error.frames[9].rectangles.empty(),"cleared error stays paint-free on idle");

    Harness quick; seed(quick);
    quick.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_7),{},text('5'),reverse,
                  key(CALC_KEY_CONFIRM),key(CALC_KEY_DOWN),key(CALC_KEY_BACK),
                  key(CALC_KEY_TAB),key(CALC_KEY_TAB),key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_3)};
    quick.type("Inset Test"); quick.events.push_back(key(CALC_KEY_TAB)); quick.type("0.2");
    quick.events.push_back(key(CALC_KEY_TAB)); quick.type("0.7");
    quick.events.push_back(key(CALC_KEY_TAB)); quick.events.push_back(key(CALC_KEY_CONFIRM));
    quick.run(); steady(quick,3,10);
    require(quick.frames[3].rectangles.empty(),"quick form idle paints nothing");
    require(quick.frames[5].pixels==quick.frames[8].pixels,"quick layout popup cancellation restores controls");
    const auto& quick_bytes=quick.files.at("blocks.grnd"); Document quick_saved{};
    require(decode_document({reinterpret_cast<const std::uint8_t*>(quick_bytes.data()),quick_bytes.size()},quick_saved),"decode quick points");
    const auto& qb=quick_saved.blocks[0];
    require(qb.point_count==16 && qb.points[12].kind==PointKind::measured &&
            qb.points[12].location.x==83 && qb.points[12].location.y==125 &&
            qb.points[12].name_text()=="Inset Test" && qb.points[12].profile_nm==200'000 &&
            qb.points[12].projection_factor==700'000,
            "quick corner actuals can be named and measured with existing editor");

    Harness edge; seed(edge);
    edge.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_7)};edge.type("5 mm");
    edge.events.push_back(reverse);edge.events.push_back(key(CALC_KEY_RIGHT));
    edge.events.push_back(key(CALC_KEY_TAB));edge.events.push_back(key(CALC_KEY_TAB));
    edge.events.push_back(key(CALC_KEY_CONFIRM));edge.run();
    const auto& edge_bytes=edge.files.at("blocks.grnd");
    require(decode_document({reinterpret_cast<const std::uint8_t*>(edge_bytes.data()),edge_bytes.size()},quick_saved) &&
            quick_saved.blocks[0].points[12].location.x==500 &&
            quick_saved.blocks[0].points[12].location.y==125 &&
            quick_saved.blocks[0].points[13].location.x==917 &&
            quick_saved.blocks[0].points[13].location.y==500,"quick edge inset uses selected layout and unit suffix");

    Harness invalid;seed(invalid);const auto unchanged=invalid.files.at("blocks.grnd");
    invalid.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_7),text('2'),text('0'),
                    key(CALC_KEY_TAB),key(CALC_KEY_CONFIRM),{},key(CALC_KEY_BACK)};
    invalid.run();steady(invalid,3,7);
    require(shows(invalid.frames[6],8,240,"INSET TOO SMALL OR AT/PAST BLOCK CENTER",0xfab84dU),
            "invalid physical inset reports immediately");
    require(invalid.frames[7].rectangles.empty(),"error idle does not repaint");
    require(invalid.files.at("blocks.grnd")==unchanged,"invalid inset and cancellation preserve saved blocks");

    Harness manual;seed(manual);
    manual.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_2),key(CALC_KEY_CONFIRM),
                   key(CALC_KEY_TAB),key(CALC_KEY_TAB),key(CALC_KEY_CONFIRM)};
    manual.run();
    require(shows(manual.frames[3],116,119,"0.9375",0xe8f1f8U),"manual theory editor displays the actual-factor mean");
    const auto& manual_bytes=manual.files.at("blocks.grnd");
    require(decode_document({reinterpret_cast<const std::uint8_t*>(manual_bytes.data()),manual_bytes.size()},quick_saved) &&
            quick_saved.blocks[0].points[12].kind==PointKind::theoretical &&
            quick_saved.blocks[0].points[12].projection_factor==937'500,
            "manual theory saves the computed default factor through the form");
    std::cout<<"Grinding Tracker UI passed\n";
}
