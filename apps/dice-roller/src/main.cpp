#include "art.hpp"
#include "storage.hpp"
#include "../../common/text_line.hpp"

namespace {
using namespace dice;
using namespace calc::ui;
struct State {
    History history;
    Roll current, scratch;
    std::array<std::uint8_t, storage_capacity> encoded{};
    std::array<Text<96>, 104> rows{};
    std::array<std::string_view, 104> views{};
    unsigned row_count{},preferred{};
} state;
// Keep the large zero-filled models in BSS rather than storing zeros twice in
// the hybrid package's initialized data segments.
bool history_writable{true};

std::uint64_t now_us(const CalcApi* api) {
    return api->core->monotonic_microseconds ? api->core->monotonic_microseconds(api->core->context) : 0;
}
void log_duration(const CalcApi* api, std::string_view field, std::uint64_t microseconds) {
    if (!api->core->log || !api->core->monotonic_microseconds) return;
    Text<64> message;
    message.add("dice "); message.add(field); message.add("_us="); message.integer(microseconds);
    api->core->log(api->core->context,CALC_LOG_DEBUG,message.bytes.data(),message.size);
}

struct RollEntropy {
    const CalcApi* api;
    // Keep unused hardware bits for the next face, color or roll in this session.
    std::array<std::uint8_t,24> block{};
    std::size_t next = block.size();
    unsigned bits{}, remaining{};
    CalcResult checkpoint = CALC_OK;
    std::uint64_t wait_us{};

    bool refill() {
        checkpoint = calc::sdk::Canvas(api->display).present();
        if (checkpoint != CALC_OK || !calc_secure_random_is_available(api)) return false;
        auto* rng = api->secure_random;
        const auto start = now_us(api);
        const auto result = rng->fill(rng->context, block.data(), block.size());
        wait_us += now_us(api) - start;
        if (result != CALC_OK) return false;
        next = 0;
        return true;
    }

    static bool read(void* context, unsigned width, unsigned& value) {
        auto& source = *static_cast<RollEntropy*>(context);
        while (source.remaining < width) {
            if (source.next == source.block.size() && !source.refill()) return false;
            source.bits |= static_cast<unsigned>(source.block[source.next++]) << source.remaining;
            source.remaining += 8;
        }
        value = source.bits & ((1U << width) - 1U);
        source.bits >>= width;
        source.remaining -= width;
        return true;
    }
};
void row(std::string_view s) {
    if(state.row_count>=state.rows.size())return;
    auto& text=state.rows[state.row_count]; text={};text.add(s);
    state.views[state.row_count++]=text.view();
}
void details(const Roll& roll) {
    state.row_count=0;
    row("COMMAND");
    for(unsigned i=0;i<roll.text().size();i+=46)row(slice(roll.text(),i,46));
    Text<80> text;text.add("RESULT = ");text.number(roll.total);row(text.view());
    row("INDIVIDUAL DICE (in expression order)");
    for(unsigned i=0;i<roll.count;++i) {
        const auto& d=roll.dice[i];
        if(i==0 || d.position!=roll.dice[i-1].position) {
            text={};text.add("Term at character ");text.integer(d.position+1);text.add(": ");
            text.add(slice(roll.text(),d.position,20));row(text.view());
        }
        text={};text.add("  #");text.integer(i+1);if(d.kind==DieKind::tens)text.add("   TENS");else if(d.kind==DieKind::units)text.add("   UNITS");
        else {text.add("   D");text.integer(d.sides);}text.add(" = ");text.add(face_text(d.face,d.kind).view());row(text.view());
    }
    if(!roll.count)row("No dice in this expression.");
    row("Viewing this record does not reroll it.");
}
constexpr std::string_view help[]{
    "Enter a roll below; Enter rolls again.",
    "F1 D20  F2 D6   F3 D8",
    "F4 D10  F5 D12  F6 D4",
    "F1-F6 roll a die. Enter rolls it again.",
    "F7 history   F8 details   F9 / ? help",
    "? opens help without entering the field.",
    "COLOR button: choose your dice scheme.",
    "First of each type uses your color.",
    "Repeats randomly use the other 5 colors.",
    "Tab selects buttons; Enter activates.",
    "Examples: 1D6+3D4   (2D4+3D8)/2",
    "Operators: + - * / and parentheses.",
    "Decimals and unary minus are supported.",
    "D20 is shorthand for 1D20.",
    "MAX(2D20): highest individual face.",
    "MIN(3D6): lowest individual face.",
    "AVG(3D6): average of rolled faces.",
    "MAX(2D6, D8, 4) compares all faces/4.",
    "Arithmetic sums a pool: MAX(2D6+3, 8)",
    "compares the modified total with 8.",
    "ADV = MAX(2D20); DIS = MIN(2D20).",
    "Type ADV or DIS alone, then Enter.",
    "PCT: percentile, 1-100, two D10s.",
    "Tens 00-90 + units 0-9; 00+0 = 100.",
    "PCT also works in arithmetic: PCT+5.",
    "All commands are case insensitive.",
    "64 dice maximum; sides 2 through 1000.",
    "Up to 127 characters; nesting 12 levels.",
    "Totals display rounded to 6 decimals.",
    "History: 20 distinct commands, latest first.",
    "Repeats replace their previous outcome.",
    "Case and spaces do not make a new entry.",
    "Select history + Enter: full saved roll.",
    "F1-F6 roll from any Dice Roller page.",
    "Backspace edits only. F10 exits the app."
};
}

static CalcResult run_dice(const CalcApi* api,const CalcLaunchInfo* launch, bool& back_to_menu) {
    if(!launch || launch->struct_size<sizeof(CalcLaunchInfo) ||
       !calc::sdk::compatible(api,CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY | CALC_CAPABILITY_INPUT,27U) ||
       !api->core || !api->core->sleep_milliseconds || !api->input || !api->input->poll_event ||
       !api->display || api->display->width<320 || api->display->height<320)return CALC_ERROR_INCOMPATIBLE_ABI;
    calc::sdk::Canvas canvas(api->display);
    state.history.count=0;state.current.count=0;state.preferred=0;
    calc::sdk::VersionedSettings<storage_capacity> store(api->files,"history.pset");
    history_writable=true;
    auto& save_allowed=history_writable;
    auto loaded=store.load();
    const char* initial_status="F1-F6: roll a die   Enter: roll expression";
    if(loaded.state==calc::sdk::SettingsLoadState::loaded) {
        if(loaded.schema!=2 || !decode(loaded.payload,state.history,state.preferred)) {
            state.history.count=0;save_allowed=false;initial_status="Saved history invalid; session only";
        }
    } else if(loaded.state!=calc::sdk::SettingsLoadState::missing) {
        save_allowed=false;initial_status="History unavailable; session only";
    }
    Label title(1,{12,10,200,16},"DICE ROLLER");title.set_foreground(gold);{auto s=title.style();s.text_scale=2;title.set_style(s);}
    TextBox<max_command> command(2,{8,279,304,28});(void)command.assign("1D20");
    Label prompt(3,{12,265,296,10},"ROLL EXPRESSION");prompt.set_foreground(muted);
    Button d20(10,{8,34,47,22},"F1 D20"),d6(11,{59,34,47,22},"F2 D6"),d8(12,{110,34,47,22},"F3 D8"),
        d10(13,{161,34,47,22},"F4 D10"),d12(14,{212,34,47,22},"F5 D12"),d4(15,{263,34,49,22},"F6 D4");
    Button roll_button(4,{8,236,46,22},"ROLL"),history_button(5,{58,236,83,22},"F7 HISTORY"),
        detail_button(6,{145,236,83,22},"F8 DETAILS"),help_button(7,{232,236,80,22},"F9 HELP");
    for(auto* b:{&d20,&d6,&d8,&d10,&d12,&d4}) {auto s=b->style();s.padding=2;b->set_style(s);}
    Button color_button(9,{244,7,68,22},"COLOR");
    ResultArt art;art.preferred=state.preferred;
    std::uint64_t toss_start{};
    picoos::terminal_ui::TextLine<96> status(8,{8,311,304,8},muted,background);status.set_text(initial_status);
    Form<16> form;
    form.add(command);form.add(title);form.add(prompt);form.add(art);
    for(auto* b:{&roll_button,&history_button,&detail_button,&help_button,&d20,&d6,&d8,&d10,&d12,&d4})form.add(*b);
    form.add(status);form.add(color_button);
    Label page_title(40,{12,12,296,20},"HISTORY");page_title.set_foreground(gold);{auto s=page_title.style();s.text_scale=2;page_title.set_style(s);}
    ListBox list(41,{8,42,304,228});
    Button back(42,{8,279,304,28},"ESC: BACK");
    Label page_hint(43,{8,311,304,8},"ARROWS: scroll    Enter: open saved roll");page_hint.set_foreground(muted);
    ColorPreview preview;preview.set_visible(false);
    Form<5> page;page.add(preview);page.add(list);page.add(page_title);page.add(back);page.add(page_hint);
    enum class Page { main, history, detail, help, colors };
    Page mode=Page::main,detail_parent=Page::main,help_parent=Page::main;
    unsigned history_selection=0;
    bool has_current=false,full=true;
    const Roll* detail_roll=&state.current;
    const auto set_page=[&](Page next) {
        art.pose=ResultArt::resting;
        mode=next;full=true;
        if(next==Page::main){form.focus(2);return;}
        preview.set_visible(next==Page::colors);
        list.set_size(304,next==Page::colors?148:228);
        back.set_text(next==Page::colors?"ESC: CANCEL":"ESC: BACK");
        if(next==Page::history) {
            page_title.set_text("ROLL HISTORY");page_hint.set_text("ARROWS: select   Enter: view   Esc: return");
            state.row_count=0;
            for(unsigned i=0;i<state.history.count;++i){
                const auto& r=state.history.rolls[i];Text<96> text;
                text.number(r.total);text.add("  |  ");
                const unsigned room=text.size<44?44-text.size:0;
                text.add(slice(r.text(),0,room));if(r.text().size()>room)text.add("...");row(text.view());
            }
            if(!state.history.count)row("No rolls yet. Escape returns to the field.");
        } else if(next==Page::colors) {
            page_title.set_text("DICE COLOR");page_hint.set_text("ARROWS: preview   Enter: use   Esc: cancel");
            state.row_count=0;for(const auto& scheme:schemes)row(scheme.name);
            preview.set_color(state.preferred);
        } else if(next==Page::help) {
            page_title.set_text("DICE GUIDE");page_hint.set_text("ARROWS: scroll   Esc: return to roll");
            state.row_count=0;for(auto s:help)row(s);
        } else {
            page_title.set_text("FULL ROLL");page_hint.set_text("ARROWS: every die   Esc: back");details(*detail_roll);
        }
        list.set_items({state.views.data(),state.row_count});
        list.set_selected(next==Page::history?history_selection:next==Page::colors?state.preferred:0);page.focus(41);
    };
    const auto fill_die=[&](unsigned i) {
        constexpr std::string_view choices[]{"1D20","1D6","1D8","1D10","1D12","1D4"};
        (void)command.assign(choices[i]);if(mode!=Page::main)set_page(Page::main);form.focus(2);
    };
    RollEntropy entropy{api};
    const auto perform_roll=[&]() -> CalcResult {
        const bool animate = api->core->monotonic_microseconds &&
            api->display->struct_size >= CALC_DISPLAY_API_V0_6_SIZE && api->display->draw_indexed4;
        entropy.wait_us = 0;
        auto error=evaluate(command.text(),state.scratch,RollEntropy::read,&entropy);
        unsigned representative_sides{};
        if(!error)error=assign_colors(state.scratch,state.preferred,RollEntropy::read,&entropy);
        if(!error && animate)error=choose_toss(state.scratch,RollEntropy::read,&entropy,representative_sides);
        if (entropy.checkpoint != CALC_OK) return entropy.checkpoint;
        log_duration(api,"rng",entropy.wait_us);
        if(error){Text<96> text;text.add(error.message);text.add(" @");text.integer(error.position+1);status.set_text(text.view());form.focus(2);return CALC_OK;}
        state.current=state.scratch;has_current=true;art.roll=&state.current;
        art.representative_sides=representative_sides;art.invalidate();
        const auto save_start = now_us(api);
        state.history.add(state.current);history_selection=0;
        const auto size=encode(state.history,state.encoded,state.preferred);
        if(save_allowed && store.save(2,{state.encoded.data(),size})==CALC_OK)status.set_text("Saved to history   Enter: roll again");
        else status.set_text("Roll kept this session; history not saved");
        log_duration(api,"history",now_us(api)-save_start);
        art.pose=ResultArt::resting;
        if(state.current.count && animate) {
            toss_start=api->core->monotonic_microseconds(api->core->context);
            art.pose=0;
        }
        form.focus(2);
        return CALC_OK;
    };
    for(;;){
        CalcResult result=CALC_OK;
        bool settling_frame = false;
        std::uint64_t settle_start{};
        if (mode==Page::main && art.pose!=ResultArt::resting) {
            constexpr std::array<unsigned,6> deadlines{60,120,185,255,335,430};
            const auto elapsed=(api->core->monotonic_microseconds(api->core->context)-toss_start)/1000U;
            const auto pose=static_cast<unsigned>(std::upper_bound(deadlines.begin(),deadlines.end(),elapsed)-deadlines.begin());
            if (pose!=art.pose) {
                art.pose=pose;
                if (pose==ResultArt::resting) {
                    settle_start=now_us(api);
                    settling_frame=true;
                    art.invalidate();
                }
                else if (!art.full_damage()) result=art.draw_tumble(canvas);
            }
        }
        if(result!=CALC_OK)return result==CALC_ERROR_EXIT_REQUESTED?static_cast<CalcResult>(CALC_OK):result;
        if(full){result=canvas.clear(background);if(result==CALC_OK)result=mode==Page::main?form.draw(canvas):page.draw(canvas);full=false;}
        else result=mode==Page::main?form.draw_updates(canvas,background):page.draw_updates(canvas,background);
        if(result==CALC_OK)result=canvas.present();
        if(result!=CALC_OK)return result==CALC_ERROR_EXIT_REQUESTED?static_cast<CalcResult>(CALC_OK):result;
        if (settling_frame) {
            const auto end=now_us(api);
            log_duration(api,"toss_elapsed",settle_start-toss_start);
            log_duration(api,"settled_draw",end-settle_start);
        }
        if((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST)!=0)return CALC_OK;
        CalcInputEvent event{};event.struct_size=sizeof(event);
        result=api->input->poll_event(api->input->context,&event);
        if(result==CALC_ERROR_EXIT_REQUESTED)return CALC_OK;
        if(result!=CALC_OK && result!=CALC_ERROR_WOULD_BLOCK)return result;
        if(result==CALC_ERROR_WOULD_BLOCK){api->core->sleep_milliseconds(api->core->context,10);continue;}
        if(event.type==CALC_INPUT_EVENT_TEXT && event.codepoint=='?'){
            if(mode!=Page::help){help_parent=mode;set_page(Page::help);}continue;
        }
        std::uint16_t die_button{};
        if(event.type==CALC_INPUT_EVENT_KEY_DOWN){
            if(event.key==CALC_KEY_MENU)die_button=d20.id();
            else if(event.key>=CALC_KEY_FUNCTION_2 && event.key<=CALC_KEY_FUNCTION_6)
                die_button=static_cast<std::uint16_t>(d6.id()+event.key-CALC_KEY_FUNCTION_2);
            if(event.key==CALC_KEY_FUNCTION_7){set_page(Page::history);continue;}
            if(event.key==CALC_KEY_FUNCTION_8 && has_current){detail_parent=Page::main;detail_roll=&state.current;set_page(Page::detail);continue;}
            if(event.key==CALC_KEY_FUNCTION_9){if(mode!=Page::help){help_parent=mode;set_page(Page::help);}continue;}
        }
        if(mode!=Page::main && !die_button){
            auto action=page.handle(event);
            if(action.action==Action::cancelled || (action.action==Action::activated && action.control_id==42)){
                set_page(mode==Page::detail?detail_parent:mode==Page::help?help_parent:Page::main);continue;
            }
            if(mode==Page::colors){
                preview.set_color(static_cast<unsigned>(list.selected_index()));
                if(action.action==Action::activated && action.control_id==41){
                    state.preferred=static_cast<unsigned>(list.selected_index());art.preferred=state.preferred;art.invalidate();
                    const auto size=encode(state.history,state.encoded,state.preferred);
                    if(save_allowed && store.save(2,{state.encoded.data(),size})==CALC_OK)status.set_text("Color saved; applies to new rolls");
                    else status.set_text("Color changed this session; not saved");
                    set_page(Page::main);
                }
                continue;
            }
            if(mode==Page::history && action.action==Action::activated && action.control_id==41 && state.history.count){
                history_selection=static_cast<unsigned>(list.selected_index());
                detail_roll=&state.history.rolls[history_selection];
                detail_parent=Page::history;set_page(Page::detail);
            }
            continue;
        }
        const auto action=die_button ? EventResult{Action::activated,die_button} : form.handle(event);
        if(action.action==Action::cancelled){back_to_menu=true;return CALC_OK;}
        if(action.action!=Action::activated)continue;
        const bool preset=action.control_id>=d20.id() && action.control_id<=d4.id();
        if(preset)fill_die(action.control_id-d20.id());
        if(preset || action.control_id==2 || action.control_id==4) {
            result=perform_roll();
            if(result!=CALC_OK)return result==CALC_ERROR_EXIT_REQUESTED?static_cast<CalcResult>(CALC_OK):result;
        }
        else if(action.control_id==5)set_page(Page::history);
        else if(action.control_id==6 && has_current){detail_parent=Page::main;detail_roll=&state.current;set_page(Page::detail);}
        else if(action.control_id==7){help_parent=Page::main;set_page(Page::help);}
        else if(action.control_id==9)set_page(Page::colors);
    }
}

#include "catalog.hpp"

namespace companion {
using namespace calc::ui;
using dice::background;
using dice::gold;
using dice::muted;
using dice::white;
using dice::Text;
using Canvas = calc::sdk::Canvas;

CalcResult next_event(const CalcApi* api, CalcInputEvent& event) {
    for (;;) {
        event.struct_size = sizeof(event);
        const auto result = api->input->poll_event(api->input->context, &event);
        if (result != CALC_ERROR_WOULD_BLOCK) return result;
        api->core->sleep_milliseconds(api->core->context, 10);
    }
}

CalcResult read_article(const CalcApi* api, Catalog& catalog, const Article& article, Bookmarks& bookmarks) {
    Canvas canvas(api->display);
    unsigned page = 0;
    bool repaint = true, footer = true;
    std::string_view message;
    auto result = canvas.clear(background);
    const auto title = article.title.view();
    if (result == CALC_OK && title.size() <= 50) {
        result = canvas.text(10, 8, title, gold, title.size() <= 25 ? 2U : 1U);
    } else if (result == CALC_OK) {
        auto split = title.rfind(' ', 50);
        if (split == title.npos || title.size()-split-1 > 50) split = 50;
        result = canvas.text(10, 5, title.substr(0,split), gold);
        if (result == CALC_OK) result = canvas.text(10, 16, title.substr(split + (title[split]==' ')), gold);
    }
    Text<32> subtitle;
    subtitle.integer(article.year); subtitle.add(" / "); subtitle.add(article.category.view());
    if (result == CALC_OK) result = canvas.text(10, 30, subtitle.view(), muted);
    while (result == CALC_OK) {
        if (repaint) {
            std::array<Byte, 1000> buffer;
            unsigned size{};
            if (!catalog.page(article, page, buffer, size)) return CALC_ERROR_IO;
            std::string_view remaining{reinterpret_cast<const char*>(buffer.data()),size};
            result = canvas.rectangle(8, 45, 304, 233, background);
            for (unsigned line = 0; result == CALC_OK && line < 20 && !remaining.empty(); ++line) {
                const auto next = remaining.find('\n');
                result = canvas.text(10, 47 + static_cast<int>(line)*11, remaining.substr(0,next), white);
                if (next == remaining.npos) break;
                remaining.remove_prefix(next+1);
            }
            repaint = false;
            footer = true;
        }
        if (result == CALC_OK && footer) {
            Text<80> status;
            status.add("Page "); status.integer(page+1); status.add("/"); status.integer(article.pages);
            status.add("   ");
            if (!message.empty()) status.add(message);
            else status.add(bookmarks.contains(article.id) ? "F4 Remove bookmark" : "F4 Add bookmark");
            result = canvas.rectangle(8, 280, 304, 36, background);
            if (result == CALC_OK) result = canvas.text(10, 282, status.view(), gold);
            if (result == CALC_OK) result = canvas.text(10, 304, "Arrows: page     Esc: back", muted);
            footer = false;
        }
        if (result == CALC_OK) result = canvas.present();
        CalcInputEvent event{};
        if (result == CALC_OK) result = next_event(api,event);
        if (result != CALC_OK || event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
        if (event.key == CALC_KEY_BACK) return CALC_OK;
        if (event.key == CALC_KEY_FUNCTION_4) {
            message = bookmarks.toggle(article.id);
            footer = true;
        }
        if ((event.key == CALC_KEY_DOWN || event.key == CALC_KEY_RIGHT) && page+1 < article.pages) {
            ++page; repaint = true;
        }
        if ((event.key == CALC_KEY_UP || event.key == CALC_KEY_LEFT) && page) {
            --page; repaint = true;
        }
    }
    return result;
}

std::array<std::uint16_t, Catalog::maximum> matches;

constexpr unsigned editions[]{0, 2014, 2024};
constexpr std::string_view edition_labels[]{"F1: Both editions", "F1: 2014 rules", "F1: 2024 rules"};

enum class Library { references, bookmarks, monsters };

CalcResult browse(const CalcApi* api, Library library, unsigned& edition_index) {
    const bool saved = library == Library::bookmarks;
    const bool monsters = library == Library::monsters;
    Canvas canvas(api->display);
    Catalog catalog(api);
    Bookmarks bookmarks(api->files);
    const bool ready = catalog.open();
    TextBox<48> search(1,{8,60,184,25});
    Button edition(4,{196,60,116,25},edition_labels[edition_index]);
    ListBox list(2,{8,93,304,179});
    picoos::terminal_ui::TextLine<64> status(3,{10,280,300,10},gold,background);
    Form<4> form;
    form.add(search); form.add(list); form.add(edition); form.add(status); form.focus(1);
    constexpr unsigned per_page = 10;
    std::array<Text<150>,per_page> labels{};
    std::array<std::string_view,per_page> views{};
    unsigned found = 0, first = 0, selected = 0;
    Text<50> applied;
    bool full = true, filter = true, fill = true, focus_results = false;
    for (;;) {
        if (filter) {
            found = 0;
            if (!ready || (saved && !bookmarks.available()) ||
                !catalog.search(applied.view(), saved ? &bookmarks : nullptr, matches, found, editions[edition_index],
                                monsters ? "Creature" : "")) {
                found = 0;
                status.set_text(saved && !bookmarks.available() ? "Bookmarks unavailable" : "Reference data unavailable");
            } else if (!found) {
                status.set_text(saved && !edition_index && applied.view().empty() ? "No bookmarks yet. Use F4 in an article." :
                    saved ? "No matching bookmarks" : monsters ? "No matching creatures" : "No matching titles");
            }
            if (first >= found) first = found ? ((found-1)/per_page)*per_page : 0;
            filter = false; fill = true;
        }
        if (fill) {
            const auto n = std::min(per_page, found-first);
            for (unsigned i=0; i<n; ++i) {
                Article a;
                if (!catalog.get(matches[first+i],a)) return CALC_ERROR_IO;
                auto& label = labels[i];
                label = {}; label.integer(a.year); label.add("  "); label.add(a.title.view());
                if (!monsters) { label.add(" / "); label.add(a.category.view()); }
                views[i]=label.view();
            }
            list.set_items({views.data(),n});
            list.set_selected(selected);
            if (focus_results) { form.focus(n ? 2 : 1); focus_results = false; }
            if (n) {
                Text<64> range;
                range.integer(first+1); range.add("-"); range.integer(first+n);
                range.add(" of "); range.integer(found); range.add(monsters ? " creatures" : " articles");
                status.set_text(range.view());
            }
            fill = false;
        }
        CalcResult draw = CALC_OK;
        if (full) {
            draw = canvas.clear(background);
            if (draw == CALC_OK) draw = canvas.text(10,9,saved ? "BOOKMARKED ARTICLES" :
                monsters ? "MONSTER MANUAL" : "REFERENCES",gold,2);
            if (draw == CALC_OK) draw = canvas.text(10,44,monsters ? "Creature name   Enter: show matches" :
                "Search titles   Enter: show matches",muted);
            if (draw == CALC_OK) draw = canvas.text(10,304,"F2/F3: prev/next   Tab: focus   Esc: back",muted);
            if (draw == CALC_OK) draw = form.draw(canvas);
            full = false;
        } else draw = form.draw_updates(canvas,background);
        if (draw == CALC_OK) draw = canvas.present();
        if (draw != CALC_OK) return draw;
        CalcInputEvent event{};
        draw = next_event(api,event);
        if (draw != CALC_OK) return draw;
        if (event.type == CALC_INPUT_EVENT_KEY_DOWN) {
            if (event.key == CALC_KEY_BACK) return CALC_OK;
            if (event.key == CALC_KEY_FUNCTION_2 || event.key == CALC_KEY_FUNCTION_3) {
                unsigned target = first;
                if (event.key == CALC_KEY_FUNCTION_2 && first) target -= per_page;
                if (event.key == CALC_KEY_FUNCTION_3 && first+per_page<found) target += per_page;
                if (target != first) { first=target; selected=0; fill=true; form.focus(2); }
                continue;
            }
        }
        const bool edition_key = event.type == CALC_INPUT_EVENT_KEY_DOWN && event.key == CALC_KEY_MENU;
        const auto action = edition_key ? EventResult{} : form.handle(event);
        if (edition_key || (action.action == Action::activated && action.control_id == 4)) {
            edition_index = (edition_index+1) % std::size(editions);
            edition.set_text(edition_labels[edition_index]);
            applied = {}; applied.add(search.text());
            first = selected = 0; filter = true;
            continue;
        }
        if (action.action != Action::activated) continue;
        if (action.control_id == 1) {
            applied = {}; applied.add(search.text());
            first = selected = 0; filter = true; focus_results = true;
        } else if (action.control_id == 2 && found) {
            selected = static_cast<unsigned>(list.selected_index());
            Article a;
            if (!catalog.get(matches[first+selected],a)) return CALC_ERROR_IO;
            draw = read_article(api,catalog,a,bookmarks);
            if (draw != CALC_OK) return draw;
            full = true; filter = saved;
        }
    }
}

CalcResult home(const CalcApi* api, const CalcLaunchInfo* launch) {
    Canvas canvas(api->display);
    constexpr std::array<std::string_view,4> options{"Dice Roller", "References", "Bookmarked articles", "Monster Manual"};
    ListBox menu(1,{12,55,296,90});
    menu.set_items(options);
    Form<1> form; form.add(menu); form.focus(1);
    bool full = true;
    bool reference_error = false;
    unsigned edition_index = 0;
    for (;;) {
        CalcResult result = CALC_OK;
        if (full) {
            result = canvas.clear(background);
            if (result == CALC_OK) result = canvas.text(12,15,"D&D Companion",gold,2);
            if (result == CALC_OK) result = form.draw(canvas);
            if (result == CALC_OK && reference_error)
                result = canvas.text(12, 165, "Could not read reference data.", gold, 1);
            full = false;
        } else result = form.draw_updates(canvas,background);
        if (result == CALC_OK) result = canvas.present();
        if (result != CALC_OK || (launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST)) return result;
        CalcInputEvent event{};
        result = next_event(api,event);
        if (result != CALC_OK) return result;
        const auto action = form.handle(event);
        if (action.action == Action::cancelled) return CALC_OK;
        if (action.action != Action::activated) continue;
        if (!menu.selected_index()) {
            bool back = false;
            result = run_dice(api,launch,back);
            if (!back) return result;
        } else {
            const auto library = menu.selected_index()==1 ? Library::references :
                menu.selected_index()==2 ? Library::bookmarks : Library::monsters;
            result = browse(api,library,edition_index);
            reference_error = result == CALC_ERROR_IO;
            if (reference_error) result = CALC_OK;
        }
        if (result != CALC_OK) return result;
        full = true;
    }
}
}

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,const CalcLaunchInfo* launch) {
    if (!launch || launch->struct_size < sizeof(CalcLaunchInfo) ||
        !calc::sdk::compatible(api,CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT,28U) ||
        !api->input || !api->input->poll_event || !api->core || !api->core->sleep_milliseconds ||
        !calc::sdk::Canvas(api->display).valid()) return CALC_ERROR_INCOMPATIBLE_ABI;
    const auto result = companion::home(api,launch);
    return result == CALC_ERROR_EXIT_REQUESTED ? static_cast<CalcResult>(CALC_OK) : result;
}
