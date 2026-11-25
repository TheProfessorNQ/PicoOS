#include "grinding_model.hpp"

#include <calc/api.h>

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <vector>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

bool near(const std::int64_t left, const std::int64_t right,
          const std::int64_t tolerance = 1) {
    const std::int64_t difference = left > right ? left - right : right - left;
    return difference <= tolerance;
}

struct DialWorkflow {
    std::vector<CalcInputEvent> events;
    std::vector<std::uint8_t> saved;
    std::size_t event_index{};
    unsigned save_attempts{};
    std::string frame;
    std::array<char,26> target_text{};
    std::array<int,7> point_rows{-1,-1,-1,-1,-1,-1,-1};
    bool ordered_rows{}, actual_color{}, recorded_actual_color{}, theoretical_color{};
    bool invalid_dial{}, failed_save{}, updated_target{};
    bool level_line_drawn{}, corners_added{}, corners_already_present{};

    void key(const CalcKey value) {
        events.push_back({sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN,
                          static_cast<std::uint32_t>(value), 0U, 0U, 0U});
    }

    void type(const std::string_view value) {
        for (const char ch : value)
            events.push_back({sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT, CALC_KEY_NONE,
                              0U, static_cast<std::uint8_t>(ch), 0U});
    }

    void run() {
        const CalcCoreApi core{sizeof(CalcCoreApi), this, nullptr, nullptr, [](void*, std::uint32_t) {}};
        const CalcInputApi input{sizeof(CalcInputApi), this,
            [](void* ctx, CalcInputEvent* event) -> CalcResult {
                auto& self = *static_cast<DialWorkflow*>(ctx);
                if (self.event_index == self.events.size()) return CALC_ERROR_EXIT_REQUESTED;
                *event = self.events[self.event_index++];
                return CALC_OK;
            }};
        const CalcDisplayApi display{sizeof(CalcDisplayApi), this, 320U, 320U,
            [](void* ctx, CalcColor) -> CalcResult {
                auto& self = *static_cast<DialWorkflow*>(ctx);
                self.frame.clear();
                self.point_rows.fill(-1);
                return CALC_OK;
            },
            [](void*, std::int32_t, std::int32_t, std::uint32_t, std::uint32_t,
               CalcColor) -> CalcResult { return CALC_OK; },
            [](void* ctx, std::int32_t x, std::int32_t y, const char* data,
               std::size_t size, CalcColor color, std::uint32_t scale) -> CalcResult {
                auto& workflow = *static_cast<DialWorkflow*>(ctx);
                if(y==38 && scale==2U && x>=13) {
                    const auto start=static_cast<std::size_t>((x-13)/12);
                    for(std::size_t i=0;i<size && start+i<workflow.target_text.size();++i)
                        workflow.target_text[start+i]=data[i];
                }
                workflow.frame.append(data, size);
                workflow.frame.push_back('\n');
                const std::string_view cell(data, size);
                constexpr std::string_view names[]{"Point","A P4","A P3","T P5","A P2","A Reference","A P6"};
                for (std::size_t i=0;i<std::size(names);++i)
                    if (cell == names[i]) workflow.point_rows[i] = y;
                workflow.actual_color |= cell == "A P4" && color == CALC_COLOR_RGB(250, 184, 77);
                workflow.recorded_actual_color |=
                    cell == "A Reference" && color == CALC_COLOR_RGB(250, 184, 77);
                workflow.theoretical_color |= cell == "T P5" && color == CALC_COLOR_RGB(64, 211, 232);
                return CALC_OK;
            },
            [](void* ctx) -> CalcResult {
                auto& self = *static_cast<DialWorkflow*>(ctx);
                const auto& frame = self.frame;
                // Verify screen positions, independent of row/column paint order.
                bool ordered = self.point_rows[0] >= 0;
                for (std::size_t i=1;i<self.point_rows.size();++i)
                    ordered = ordered && self.point_rows[i] > self.point_rows[i-1];
                self.ordered_rows |= ordered;
                self.invalid_dial |= frame.find("ENTER A VALID DIAL VALUE") != std::string::npos;
                self.failed_save |= frame.find("SAVE FAILED") != std::string::npos;
                self.updated_target |= std::string_view(self.target_text.data(),self.target_text.size()).starts_with("TARGET 1.25064 IN");
                self.corners_added |= frame.find("CORNER POINTS ADDED") != std::string::npos;
                self.corners_already_present |=
                    frame.find("THEORY CORNERS ALREADY PRESENT") != std::string::npos;
                return CALC_OK;
            },
            [](void* ctx, std::int32_t, std::int32_t, std::uint32_t, std::uint32_t,
               const CalcColor*, std::size_t, const std::uint8_t* pixels, std::size_t size,
               std::int32_t) -> CalcResult {
                auto& self = *static_cast<DialWorkflow*>(ctx);
                self.level_line_drawn |= std::any_of(pixels, pixels + size, [](const auto byte) {
                    return (byte >> 4U) == 4U || (byte & 0x0fU) == 4U;
                });
                return CALC_OK;
            }};
        CalcFilesApi files{};
        files.struct_size = sizeof(files);
        files.context = this;
        files.stat = [](void* ctx, const char*, std::size_t, CalcFileInfo* info) -> CalcResult {
            info->size = static_cast<DialWorkflow*>(ctx)->saved.size();
            return CALC_OK;
        };
        files.open = [](void*, const char*, std::size_t, std::uint32_t,
                        CalcFileHandle* handle) -> CalcResult { *handle = 1U; return CALC_OK; };
        files.close = [](void*, CalcFileHandle) -> CalcResult { return CALC_OK; };
        files.read = [](void* ctx, CalcFileHandle, void* dst, std::size_t size,
                        std::size_t* read) -> CalcResult {
            const auto& saved = static_cast<DialWorkflow*>(ctx)->saved;
            *read = std::min(size, saved.size());
            std::copy_n(saved.data(), *read, static_cast<std::uint8_t*>(dst));
            return CALC_OK;
        };
        files.replace = [](void* ctx, const char*, std::size_t, const void* bytes,
                           std::size_t size) -> CalcResult {
            auto& self = *static_cast<DialWorkflow*>(ctx);
            if (++self.save_attempts == 2U) return CALC_ERROR_IO;
            const auto* data = static_cast<const std::uint8_t*>(bytes);
            self.saved.assign(data, data + size);
            return CALC_OK;
        };
        CalcApi api{};
        api.struct_size = sizeof(api);
        api.abi_version = CALC_ABI_VERSION;
        api.core = &core;
        api.input = &input;
        api.display = &display;
        api.files = &files;
        api.capabilities = CALC_CAPABILITY_CORE | CALC_CAPABILITY_INPUT |
                           CALC_CAPABILITY_DISPLAY | CALC_CAPABILITY_FILES;
        CalcLaunchInfo launch{};
        launch.struct_size = sizeof(launch);
        const auto result=calc_main(&api,&launch);
        if(result!=CALC_OK) std::cerr<<"App result "<<result<<" after event "<<event_index<<'\n';
        require(result == CALC_OK, "resident exit returns normally from dial grid");
    }
};

}  // namespace

int main() {
    using namespace picoos::grinding;

    auto parsed = parse_length("1.25000", LengthUnit::inch);
    require(parsed.error == ParseError::none && parsed.nanometers == 31'750'000,
            "inch entry converts exactly to nanometers");
    parsed = parse_length("-0.0254 mm", LengthUnit::inch);
    require(parsed.error == ParseError::none && parsed.nanometers == -25'400,
            "signed suffix override is supported");
    require(parse_length("-1", LengthUnit::inch, false).error == ParseError::range,
            "nominal dimensions reject negative values");
    char formatted[32]{};
    require(format_length(25'400, LengthUnit::inch, formatted, sizeof(formatted), true) &&
                std::string(formatted) == "+0.00100",
            "signed profile formatter retains shop resolution");

    Document document{};
    Block* block = add_rectangle(document, "PLANE BLOCK", 152'400'000, 101'600'000);
    require(block != nullptr && block->vertex_count == 4U,
            "quick rectangle has nominal dimensions and four vertices");
    require(point_inside_block(*block, {500U, 500U}) &&
                point_inside_block(*block, {0U, 500U}),
            "block interior and boundary accept clicked points");

    // Exact plane in normalized coordinates: z = 1000*x + 2000*y + 3000 nm.
    struct Sample { Point location; std::int64_t profile; };
    constexpr std::array<Sample, 4U> samples{{
        {{0U, 0U}, 0},       // x=-1, y=-1
        {{1000U, 0U}, 2000}, // x=+1, y=-1
        {{0U, 1000U}, 4000}, // x=-1, y=+1
        {{1000U, 1000U}, 6000},
    }};
    for (const Sample& sample : samples) {
        GrindPoint* point = add_point(*block, sample.location, PointKind::measured);
        require(point != nullptr, "measured point is added");
        point->profile_nm = sample.profile;
        point->flags = point_has_profile;
    }
    const BestFitPlane plane = best_fit_plane(*block);
    require(plane.valid && plane.sample_count == 4U,
            "distributed measured points produce a valid best-fit plane");
    std::int64_t expected{};
    require(plane_profile(plane, {500U, 500U}, expected) && near(expected, 3000),
            "theoretical center point evaluates from the fitted plane");
    const auto line = center_level_line(*block, plane);
    require(line.visible && line.start.x == 0U && line.start.y == 750U &&
            line.end.x == 1000U && line.end.y == 250U &&
            plane_profile(plane, line.start, expected) && near(expected, 3000) &&
            plane_profile(plane, line.end, expected) && near(expected, 3000),
            "the level line crosses the rectangle center at a constant fitted height");
    require(!center_level_line(*block, {true, 0.0, 0.0, 3000.0, 4U}).visible,
            "parallel planes have no unique intersection line");

    GrindPoint* theoretical = add_point(*block, {500U, 500U}, PointKind::theoretical);
    require(theoretical != nullptr, "theoretical point is added separately");
    theoretical->dial_nm = 31'750'000;
    theoretical->flags = point_has_dial;
    block->points[0].dial_nm = 31'751'000;
    block->points[0].flags |= point_has_dial;
    // Targets: measured 31,751,000 + 0; theoretical 31,750,000 + 3,000.
    const TargetSummary summary = target_summary(*block);
    require(summary.completed == 2U && summary.average_nm() == 31'752'000,
            "grind target averages measured and theoretical point targets");
    const auto factor = parse_projection_factor("0.7071");
    require(factor == 707'100U && parse_projection_factor(".5") == 500'000U &&
            parse_projection_factor("0") == 0U && parse_projection_factor("1.01") == 0U &&
            parse_projection_factor("0.7mm") == 0U,
            "projection factors are unitless decimals in the range 0 < factor <= 1");
    char factor_text[9]{};
    format_projection_factor(factor, factor_text);
    require(std::string_view(factor_text) == "0.7071", "factor formatting preserves input precision");
    std::int64_t projected{};
    require(project_profile(-25'400, factor, projected) && projected == -35'921 &&
            !project_profile(INT64_MAX, factor, projected), "projection preserves sign and rejects overflow");
    theoretical->projection_factor = factor;
    require(point_target(*theoretical, plane, projected) && projected == 31'754'243 &&
            target_summary(*block).average_nm() == 31'752'622,
            "the theoretical point uses its own factor before adding dial and averaging");
    theoretical->projection_factor = projection_scale;

    Block collinear{};
    collinear.set_name("LINE");
    collinear.vertex_count = 4U;
    collinear.vertices[0] = {0U, 0U};
    collinear.vertices[1] = {1000U, 0U};
    collinear.vertices[2] = {1000U, 1000U};
    collinear.vertices[3] = {0U, 1000U};
    for (const std::uint16_t coordinate :
         std::array<std::uint16_t, 3U>{100U, 500U, 900U}) {
        GrindPoint* point = add_point(collinear, {coordinate, coordinate}, PointKind::measured);
        require(point != nullptr, "collinear fixture point remains inside its block");
        point->flags = point_has_profile;
        point->profile_nm = coordinate;
    }
    require(!best_fit_plane(collinear).valid,
            "collinear measured locations do not pretend to define a plane");
    require(!center_level_line(collinear, best_fit_plane(collinear)).visible,
            "an underdetermined fit does not draw a line");

    Document corner_document{};
    auto* square = add_rectangle(corner_document, "SQUARE", 100'000'000, 100'000'000);
    require(square != nullptr && square->point_count == 0U, "corner generation is opt-in");
    auto* existing_corner = add_point(*square, {0U, 0U}, PointKind::measured);
    require(existing_corner != nullptr, "manual corner can be added before the shortcut");
    existing_corner->profile_nm = 17;
    existing_corner->flags = point_has_profile;
    require(add_corner_points(*square) == AddPointsResult::added &&
            square->point_count == 5U && square->points[0].profile_nm == 17 &&
            square->points[1].name_text() == "Top Left" && square->points[1].flags == 0U &&
            square->points[1].kind == PointKind::theoretical &&
            square->points[3].location.x == 1000U && square->points[3].location.y == 1000U &&
            add_corner_points(*square) == AddPointsResult::already_present,
            "the shortcut adds theoretical corners without converting or overwriting actual points");
    require(!center_level_line(*square, best_fit_plane(*square)).visible,
            "theoretical corners do not become measured fit samples");

    constexpr std::array<Point, 3U> vertices{{{100U, 100U}, {700U, 100U}, {100U, 700U}}};
    auto* triangle = add_polygon(corner_document, "TRIANGLE", vertices);
    require(triangle != nullptr && add_corner_points(*triangle) == AddPointsResult::unsupported,
            "drawn polygons do not generate corners");
    const auto polygon_line = center_level_line(*triangle, {true, 1000.0, 0.0, 0.0, 3U});
    require(polygon_line.visible && polygon_line.start.x == 300U && polygon_line.end.x == 300U,
            "the polygon level line passes through the area centroid");

    std::array<std::uint8_t, maximum_database_size> encoded{};
    std::size_t encoded_size{};
    require(encode_document(document, encoded, encoded_size) && encoded_size > 24U,
            "bounded database encodes");
    Document decoded{};
    require(decode_document(std::span<const std::uint8_t>(encoded.data(), encoded_size), decoded),
            "encoded database decodes");
    require(decoded.block_count == 1U && decoded.blocks[0].point_count == 5U &&
                decoded.blocks[0].points[4].kind == PointKind::theoretical,
            "geometry and both point types survive persistence");
    encoded[encoded_size - 1U] ^= 0x80U;
    require(!decode_document(std::span<const std::uint8_t>(encoded.data(), encoded_size), decoded),
            "database CRC rejects corruption");
    // Version 1 record from the previous simulator workflow: one block, one measured point.
    constexpr std::uint8_t v1[]{
        0x47, 0x52, 0x4e, 0x44, 1, 0, 0, 0, 0x60, 0, 0, 0, 1, 0, 0, 0,
        2, 0, 0, 0, 0xe7, 0x3f, 0xe0, 0x46, 0x48, 0, 0, 4, 1, 4, 0, 0,
        1, 0, 0, 0, 0x80, 0x70, 0x15, 9, 0, 0, 0, 0, 0x80, 0x70, 0x15, 9,
        0, 0, 0, 0, 0x54, 0x45, 0x53, 0x54, 0, 0, 0, 0, 0xe8, 3, 0, 0,
        0xe8, 3, 0xe8, 3, 0, 0, 0xe8, 3, 0xf4, 1, 0xf4, 1, 0, 3, 0, 0,
        0x70, 0xc6, 0, 0, 0, 0, 0, 0, 0x70, 0x77, 0xe4, 1, 0, 0, 0, 0,
    };
    require(decode_document(v1, decoded) &&
            decoded.blocks[0].points[0].name_text() == "P1" &&
            decoded.blocks[0].points[0].projection_factor == projection_scale &&
            decoded.blocks[0].points[0].profile_nm == 50'800 &&
            decoded.blocks[0].points[0].dial_nm == 31'750'000,
            "previous saves load with flat factors, generated names, and original readings");

    require(add_point(*block, {500U, 200U}, PointKind::measured) != nullptr,
            "an unmeasured point can be placed");
    const auto rows = points_by_profile(*block);
    require(rows[0].point_index == 3U && rows[2].point_index == 4U &&
            rows[4].point_index == 0U && !rows[5].available, "profiles sort high to low, missing last");
    require(encode_document(document, encoded, encoded_size), "dial fixture encodes");
    DialWorkflow workflow;
    workflow.saved.assign(encoded.data(), encoded.data() + encoded_size);
    workflow.key(CALC_KEY_MENU);
    workflow.key(CALC_KEY_FUNCTION_5);
    workflow.key(CALC_KEY_BACKSPACE);
    workflow.key(CALC_KEY_RIGHT);
    workflow.key(CALC_KEY_CONFIRM);
    workflow.key(CALC_KEY_FUNCTION_3);
    workflow.type("Reference");
    workflow.key(CALC_KEY_CONFIRM);
    workflow.key(CALC_KEY_CONFIRM);
    workflow.type("0");
    workflow.key(CALC_KEY_CONFIRM);
    workflow.key(CALC_KEY_CONFIRM);
    workflow.key(CALC_KEY_BACKSPACE);
    workflow.type("0.7071");
    workflow.key(CALC_KEY_CONFIRM);
    workflow.key(CALC_KEY_CONFIRM);
    workflow.key(CALC_KEY_FUNCTION_4);
    workflow.key(CALC_KEY_BACKSPACE);
    workflow.key(CALC_KEY_BACKSPACE);
    workflow.type("oops");
    workflow.key(CALC_KEY_CONFIRM);
    workflow.key(CALC_KEY_BACK);
    workflow.type("1.251");
    workflow.key(CALC_KEY_CONFIRM);
    workflow.key(CALC_KEY_CONFIRM);
    workflow.type("1.251");
    workflow.key(CALC_KEY_CONFIRM);
    workflow.run();
    require(workflow.level_line_drawn &&
            workflow.ordered_rows && workflow.actual_color && workflow.recorded_actual_color &&
            workflow.theoretical_color &&
            workflow.invalid_dial && workflow.failed_save &&
            workflow.updated_target && workflow.save_attempts == 4U,
            "grid orders names, retains rejected drafts, and updates the target after saving");
    require(decode_document(workflow.saved, decoded), "the workflow writes a valid record");
    const auto& saved_block = decoded.blocks[0];
    require(saved_block.points[0].name_text() == "Reference" &&
            saved_block.points[0].projection_factor == factor &&
            saved_block.points[3].dial_nm == 31'775'400 &&
            saved_block.points[2].dial_nm == 31'775'400 &&
            saved_block.points[1].flags == point_has_profile,
            "Enter follows sorted rows and saves to the original points");

    Document empty_rectangle{};
    require(add_rectangle(empty_rectangle, "RECTANGLE", 152'400'000, 101'600'000) &&
            encode_document(empty_rectangle, encoded, encoded_size), "empty rectangle fixture encodes");
    DialWorkflow corner_workflow;
    corner_workflow.saved.assign(encoded.data(), encoded.data() + encoded_size);
    corner_workflow.key(CALC_KEY_MENU);
    corner_workflow.key(CALC_KEY_FUNCTION_6);
    corner_workflow.key(CALC_KEY_FUNCTION_6);
    corner_workflow.run();
    require(corner_workflow.corners_added && corner_workflow.corners_already_present &&
            corner_workflow.save_attempts == 1U && !corner_workflow.level_line_drawn &&
            decode_document(corner_workflow.saved, decoded) && decoded.blocks[0].point_count == 4U &&
            decoded.blocks[0].points[0].kind == PointKind::theoretical,
            "F6 saves four points once and leaves the line hidden until actual profiles are entered");

    Document inset_document{};
    auto& inset_block=*add_rectangle(inset_document,"INSETS",100'000'000,50'000'000);
    auto* a=add_point(inset_block,{100,100},PointKind::measured);
    a->projection_factor=500'000; a->profile_nm=1000; a->flags=point_has_profile;
    a=add_point(inset_block,{900,100},PointKind::measured);
    a->projection_factor=750'000; a->profile_nm=1000; a->flags=point_has_profile;
    a=add_point(inset_block,{100,900},PointKind::measured);
    a->projection_factor=1'000'000; a->profile_nm=1000; a->flags=point_has_profile;
    auto* theory=add_point(inset_block,{500,500},PointKind::theoretical);
    require(theory && theory->projection_factor==750'000,"manual theory averages actual factors");
    theory->projection_factor=100'000; // Excluded from the average for later theory.
    require(add_corner_points(inset_block)==AddPointsResult::added,"generate theoretical corners");
    const auto fitted=best_fit_plane(inset_block);
    for(std::size_t i=4;i<8;++i) {
        std::int64_t profile{};
        require(inset_block.points[i].kind==PointKind::theoretical &&
                inset_block.points[i].projection_factor==750'000 &&
                point_profile(inset_block.points[i],fitted,profile) && profile==1000,
                "corner theories get average actual factor and fitted profile");
    }
    require(add_inset_points(inset_block,InsetLayout::corners,5'000'000,PointKind::measured)==AddPointsResult::added,
            "corner inset creates four actual points");
    require(inset_block.points[8].location.x==50 && inset_block.points[8].location.y==100 &&
            inset_block.points[10].location.x==950 && inset_block.points[10].location.y==900 &&
            inset_block.points[8].kind==PointKind::measured && inset_block.points[8].flags==0 &&
            inset_block.points[8].projection_factor==projection_scale,
            "same physical inset uses independent width/height scaling and blank actual measurements");
    inset_block.points[8].profile_nm=123; inset_block.points[8].flags=point_has_profile;
    require(add_inset_points(inset_block,InsetLayout::corners,5'000'000,PointKind::measured)==AddPointsResult::already_present &&
            inset_block.points[8].profile_nm==123,"duplicate quick points preserve measurements");
    require(add_inset_points(inset_block,InsetLayout::edges,5'000'000,PointKind::measured)==AddPointsResult::added &&
            inset_block.points[12].location.x==500 && inset_block.points[12].location.y==100 &&
            inset_block.points[13].location.x==950 && inset_block.points[13].location.y==500 &&
            inset_block.points[14].location.x==500 && inset_block.points[14].location.y==900 &&
            inset_block.points[15].location.x==50 && inset_block.points[15].location.y==500,
            "edge midpoint points move inward by the requested distance");
    for(const std::int64_t invalid : {-1LL,1LL,25'000'000LL,30'000'000LL,INT64_MAX}) {
        require(add_inset_points(inset_block,InsetLayout::corners,invalid,PointKind::measured)==AddPointsResult::invalid_inset &&
                inset_block.point_count==16,"invalid/unrepresentable inset adds nothing");
    }
    while(inset_block.point_count<max_stations-2) add_point(inset_block,{333,333},PointKind::measured);
    const auto before=inset_block.point_count;
    require(add_inset_points(inset_block,InsetLayout::corners,8'000'000,PointKind::measured)==AddPointsResult::no_room &&
            inset_block.point_count==before,"insufficient capacity is atomic");
    require(add_inset_points(*triangle,InsetLayout::edges,0,PointKind::measured)==AddPointsResult::unsupported,
            "undimensioned polygons do not pretend to support physical insets");
    Block empty=*square; empty.point_count=0;
    require(add_point(empty,{500,500},PointKind::theoretical)->projection_factor==projection_scale,
            "no actual factors has explicit editable default one");
    empty.point_count=0;
    add_point(empty,{0,0},PointKind::measured)->projection_factor=500'000;
    add_point(empty,{1000,0},PointKind::measured)->projection_factor=500'001;
    require(add_point(empty,{500,500},PointKind::theoretical)->projection_factor==500'001,
            "average rounds to nearest stored millionth, including blank-profile actual points");
    require(encode_document(inset_document,encoded,encoded_size) &&
            decode_document(std::span(encoded).first(encoded_size),decoded) &&
            decoded.blocks[0].points[4].projection_factor==750'000 &&
            decoded.blocks[0].points[8].name_text()=="Inset TL" &&
            decoded.blocks[0].points[8].profile_nm==123,"generated point properties persist");

    std::cout << "grinding tracker tests passed\n";
    return 0;
}
