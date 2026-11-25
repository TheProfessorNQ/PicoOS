#include "app_ui_harness.hpp"
#include "gage_model.hpp"

namespace {
using namespace picoos::gage;
void seed(Harness& h) {
    Document d{};
    auto* sheet=add_worksheet(d,"TEST JOB",LengthUnit::millimeter);
    for(unsigned i=0;i<10;++i) {
        Feature f{};
        set_name(f,"FEATURE "+std::to_string(i));
        f.shape=ShapeKind::slot; f.part_type=PartType::inside; f.pin_plan=PinPlan::both;
        f.size_a_nm=8'100'000; f.size_b_nm=10'100'000;
        f.size_tolerance_a_nm=50'000; f.size_tolerance_b_nm=100'000;
        f.position_tolerance_nm=200'000;
        f.acceptance_tolerance_a_nm=10'000; f.acceptance_tolerance_b_nm=10'000;
        require(add_feature(*sheet,f)!=nullptr,"seed feature");
    }
    add_worksheet(d,"SECOND JOB",LengthUnit::millimeter);
    std::array<std::uint8_t,maximum_database_size> bytes{}; std::size_t size{};
    require(encode_document(d,bytes,size),"encode seed");
    h.files["gage-worksheets.gws"]={reinterpret_cast<const char*>(bytes.data()),size};
}
void steady(const Harness& h,std::size_t begin,std::size_t end) {
    for(auto i=begin;i<=end;++i) require(h.frames[i].clears==0,"same-page update must not clear screen");
}
}
int main() {
    Harness list; seed(list);
    list.events={key(CALC_KEY_DOWN),key(CALC_KEY_UP),key(CALC_KEY_TAB)};
    auto reverse=key(CALC_KEY_TAB); reverse.modifiers=CALC_INPUT_MODIFIER_ALT;
    list.events.push_back(reverse); list.events.push_back(key(CALC_KEY_BACKSPACE));
    list.run();
    only_page_entries_clear(list,{0});
    require(list.frames[0].pixels==list.frames[2].pixels,"list selection restores exact pixels");
    require(list.frames[0].pixels==list.frames[4].pixels,"Alt Tab reverses actions");
    require(list.frames[5].rectangles.empty(),"Backspace is a paint-free no-op in list");

    Harness pages; seed(pages);
    pages.events.push_back(key(CALC_KEY_CONFIRM));
    for(unsigned i=0;i<8;++i) pages.events.push_back(key(CALC_KEY_DOWN));
    for(unsigned i=0;i<8;++i) pages.events.push_back(key(CALC_KEY_UP));
    pages.events.push_back(key(CALC_KEY_FUNCTION_3)); // edit setup, then cancel for fresh page
    pages.events.push_back(key(CALC_KEY_BACK));
    pages.run();
    steady(pages,2,17);
    require(pages.frames[1].pixels==pages.frames[17].pixels,"paged feature list restores first page");
    require(same_content(pages.frames[17],pages.frames[19]),"partial feature page matches fresh rendering");

    Harness setup; seed(setup);
    setup.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_3),key(CALC_KEY_HOME),text('X'),key(CALC_KEY_END),
                  key(CALC_KEY_TAB),reverse};
    setup.run(); steady(setup,3,7);
    require(setup.frames[4].rectangles.size()>0,"name edit paints");
    for(const auto r:setup.frames[4].rectangles) require(r.y>=32 && r.y<56,"typing only repaints name field");

    Harness shape; seed(shape);
    shape.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_3),{},key(CALC_KEY_FUNCTION_3),
                  key(CALC_KEY_FUNCTION_4),{}};
    shape.run(); steady(shape,3,6);
    require(shape.frames[3].rectangles.empty() && shape.frames[6].rectangles.empty(),"idle feature editor does not paint");
    require(shape.frames[2].pixels==shape.frames[5].pixels,"round/slot restores labels and fields exactly");

    Harness measure; seed(measure);
    measure.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_MENU),text('8'),text('.'),text('2'),
                    key(CALC_KEY_CONFIRM),text('1'),text('0'),key(CALC_KEY_CONFIRM),
                    key(CALC_KEY_UP),key(CALC_KEY_DOWN),key(CALC_KEY_FUNCTION_2),key(CALC_KEY_BACK)};
    measure.run(); steady(measure,3,11);
    require(same_content(measure.frames[11],measure.frames[13]),"measurement partial updates match fresh detail return");
    Document saved{}; const auto& data=measure.files.at("gage-worksheets.gws");
    require(decode_document({reinterpret_cast<const std::uint8_t*>(data.data()),data.size()},saved),"decode saved measurements");
    require(saved.worksheets[0].features[0].measurements[0].actual_a_nm==8'200'000 &&
            saved.worksheets[0].features[0].measurements[0].actual_b_nm==10'000'000,"both measurement dimensions persist");
    require(shows(measure.frames[2],8,37,"FEATURE / ELEMENT",0x91a6b9U),"measurement heading stays intact");

    Harness invalid; seed(invalid);
    invalid.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_MENU),text('x'),key(CALC_KEY_CONFIRM),
                    key(CALC_KEY_BACK),{},key(CALC_KEY_BACKSPACE)};
    invalid.run(); steady(invalid,3,7);
    require(shows(invalid.frames[4],8,267,"ENTER A VALID WIDTH OR DIAMETER",0x91a6b9U),"measurement rejection is visible immediately");
    require(invalid.frames[6].rectangles.empty() && invalid.frames[7].rectangles.empty(),"idle and Backspace outside editing do not repaint");
    require(std::equal(invalid.frames[2].pixels.begin(),invalid.frames[2].pixels.begin()+320*265,
                       invalid.frames[5].pixels.begin()),"Escape restores committed measurement field");

    struct Export {
        unsigned poll{}, releases{}, cancels{};
        bool cancelled{};
        CalcNetworkExportApi api{sizeof(CalcNetworkExportApi),this,
            [](void*,const char*,std::size_t,const char*,std::size_t,CalcNetworkExportHandle* h)->CalcResult {
                *h=1;return CALC_OK;
            },
            [](void* c,CalcNetworkExportHandle,CalcNetworkExportStatus* s)->CalcResult {
                auto& job=*static_cast<Export*>(c); const auto p=job.poll++;
                s->state=job.cancelled ? CALC_NETWORK_EXPORT_CANCELLED : p<2 ? CALC_NETWORK_EXPORT_CONNECTING :
                    p<5 ? CALC_NETWORK_EXPORT_TRANSFERRING : p==5 ? CALC_NETWORK_EXPORT_PUBLISHING : CALC_NETWORK_EXPORT_COMPLETED;
                s->result=job.cancelled ? CALC_ERROR_CANCELLED : CALC_OK;
                s->bytes_total=100; s->bytes_transferred=p<2 ? 0 : p<4 ? 10 : 100;
                return CALC_OK;
            },
            [](void* c,CalcNetworkExportHandle)->CalcResult {
                auto& job=*static_cast<Export*>(c);job.cancelled=true;++job.cancels;return CALC_OK;
            },
            [](void* c,CalcNetworkExportHandle)->CalcResult {++static_cast<Export*>(c)->releases;return CALC_OK;}};
    } job;
    Harness progress;seed(progress);
    progress.configure_api=[&](CalcApi& api){api.capabilities|=CALC_CAPABILITY_NETWORK;api.network=&job.api;};
    progress.events={key(CALC_KEY_FUNCTION_4),{},{},{},{},{},{}};
    progress.run();steady(progress,2,6);
    require(job.releases==1 && job.cancels==0,"completed export releases one job");
    require(progress.frames[2].rectangles.empty() && progress.frames[4].rectangles.empty(),"unchanged progress polls paint nothing");
    for(const auto r:progress.frames[5].rectangles)
        require(r.y>=126 && r.y+static_cast<int>(r.height)<=142,"byte-only progress updates only the bar fill");
    require(progress.files.contains("exports/test-job.csv"),"network export retains local CSV");
    Export cancelled;
    Harness cancel;seed(cancel);
    cancel.configure_api=[&](CalcApi& api){api.capabilities|=CALC_CAPABILITY_NETWORK;api.network=&cancelled.api;};
    cancel.events={key(CALC_KEY_FUNCTION_4),key(CALC_KEY_BACK)};cancel.run();
    require(cancelled.releases==1 && cancelled.cancels==1,"Escape cancels and releases export without losing local CSV");
    std::cout<<"Gage Worksheet UI passed\n";
}
