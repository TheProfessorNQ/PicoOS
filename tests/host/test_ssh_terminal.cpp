#include "terminal.hpp"
#include "terminal_painter.hpp"
#include "terminal_raster.hpp"
#include "../../apps/common/text_line.hpp"

#include <cstdlib>
#include <iostream>

namespace {
void require(bool condition, const char* label) {
    if (condition) return;
    std::cerr << label << '\n';
    std::exit(1);
}
void feed(ssh_terminal::Terminal& term, std::string_view bytes) {
    term.feed({bytes.data(), bytes.size()});
}
void test_incremental_paint() {
    ssh_terminal::Terminal term;
    term.reset();
    TerminalRaster incremental, reference;
    const calc::sdk::Canvas canvas(&incremental.api), fresh(&reference.api);
    auto compare=[&]() {
        require(ssh_terminal::draw_terminal(canvas,term,false,true)==CALC_OK,"incremental paint succeeds");
        require(ssh_terminal::draw_terminal(fresh,term,true,true)==CALC_OK,"full reference paint succeeds");
        require(incremental.pixels==reference.pixels,"incremental terminal matches fresh pixels including cursor and attributes");
        term.acknowledge_draw();
    };
    compare();
    incremental.reset_counts();
    compare();
    require(incremental.rectangles==0 && incremental.texts==0,"unchanged terminal does not repaint");
    feed(term,"A"); compare();
    require(incremental.filled_pixels<=101,"one character redraws only written and cursor cells");
    constexpr std::string_view operations[]{
        "BCDE", "\r", "\x1b[31;44;4mZ", "\x1b[0m\x1b[K", "\x1b[?25l", "\x1b[?25h",
        "\x1b[2;1Hhello", "\x1b[2;2H\x1b[2@", "\x1b[2P", "\x1b[2X",
        "\x1b[1;3H\x1b[J", "\x1b[3;3H\x1b[1J", "\x1b[2J",
        "\x1b[?1049hfull screen", "\x1b[?1049l", "\x1b[32;1Hlast\r\nnew",
        "\x1b[3;8r\x1b[8;1Hscroll\n", "\x1b[T", "\x1b[S", "\x1b[4;1H\x1b[L", "\x1b[M",
        "\x1b[7;1mreverse bold", "\x1b[0m\x1b[7m\x1b[K", "\x1b[r",
        "\xc2", "\xb1", "\x1b" "c"
    };
    for(auto bytes:operations) { feed(term,bytes); compare(); }
    for(int i=0;i<100;++i) { feed(term,"history\r\n"); compare(); }
    term.scroll_view(16); compare();
    feed(term,"new output while scrolled\r\n"); compare();
    term.scroll_view(-8); compare();
    term.live(); compare();
    term.invalidate(); incremental.fail=true;
    require(ssh_terminal::draw_terminal(canvas,term,false,true)==CALC_ERROR_IO,"display error propagates");
    require(term.damage(0)!=0,"failed paint retains damage for caller");
}
void test_status_damage() {
    TerminalRaster incremental,reference;
    const calc::sdk::Canvas canvas(&incremental.api),fresh(&reference.api);
    picoos::terminal_ui::TextLine<> label(1,{0,0,300,8},0xffffff,0);
    calc::ui::Form<1> form;
    form.add(label);
    label.set_text("CONNECTED 123"); form.draw(canvas);
    incremental.reset_counts();
    label.set_text("CONNECTED 124");
    require(form.draw_updates(canvas,0)==CALC_OK,"status update renders");
    label.draw(fresh);
    require(incremental.pixels==reference.pixels && incremental.filled_pixels==48,
            "status number updates only its changed final character");
    incremental.reset_counts(); label.set_text("CONNECTED 124"); form.draw_updates(canvas,0);
    require(incremental.rectangles==0 && incremental.texts==0,"same status does not invalidate");
    for(auto value:{std::string_view("\xc2\xb1"),std::string_view("\xc2\xb0"),std::string_view("")}) {
        label.set_text(value); form.draw_updates(canvas,0); label.draw(fresh);
        require(incremental.pixels==reference.pixels,"status shrink and shared UTF-8 prefix leave no stale pixels");
    }
}
}

int main() {
    test_incremental_paint();
    test_status_damage();
    using T = ssh_terminal::Terminal;
    T term;
    term.reset();
    feed(term, "A\xc2");
    feed(term, "\xb0\x1b[31mB\x1b[0m\r\n");
    require(term.row(0)[0].glyph == 'A' && term.row(0)[1].glyph == 0xb0 &&
            term.row(0)[2].glyph == 'B' && term.row(0)[2].colors == 1,
            "fragmented UTF-8 and colors");
    feed(term, "\x1b]0;untrusted title\x1b\\\x1b[?1049hX\x1b[?1049l");
    require(term.row(0)[0].glyph == 'A' && term.y() == 1, "alternate screen restores primary");
    feed(term, "\x1b[3;5H\x1b[6n");
    require(term.reply() == "\x1b[03;05R", "cursor reporting");
    feed(term, "\x1b[?1h");
    CalcInputEvent event{};
    event.type = CALC_INPUT_EVENT_KEY_DOWN;
    event.key = CALC_KEY_UP;
    std::array<char, 16> bytes{};
    auto n = term.key(event, bytes);
    require(std::string_view(bytes.data(), n) == "\x1bOA", "application cursor");
    event.modifiers = CALC_INPUT_MODIFIER_ALT | CALC_INPUT_MODIFIER_CONTROL;
    n = term.key(event, bytes);
    require(std::string_view(bytes.data(), n) == "\x1b[1;7A", "modified cursor");
    event.type = CALC_INPUT_EVENT_TEXT;
    event.codepoint = 'c';
    n = term.key(event, bytes);
    require(n == 2 && bytes[0] == '\x1b' && bytes[1] == '\x03', "Alt and Ctrl text");
    event.type = CALC_INPUT_EVENT_KEY_DOWN;
    event.modifiers = 0;
    event.key = CALC_KEY_BACKSPACE;
    n = term.key(event, bytes);
    require(n == 1 && bytes[0] == '\x7f', "Backspace edits remote terminal");
    for (const auto pair : {std::pair{CALC_KEY_HOME,std::string_view("\x1b[H")},
                           std::pair{CALC_KEY_END,std::string_view("\x1b[F")},
                           std::pair{CALC_KEY_DELETE,std::string_view("\x1b[3~")}}) {
        event.key=pair.first; n=term.key(event,bytes);
        require(std::string_view(bytes.data(),n)==pair.second,"native Home/End/Delete reach remote shell");
    }
    term.reset();
    feed(term, "A\r\n");
    for (int i = 0; i < 40; ++i) feed(term, "B\r\n");
    term.scroll_view(1000);
    require(term.history_view() && term.row(0)[0].glyph == 'A' && !term.cursor_visible(),
            "scrollback preserves earliest available line");
    for (int i = 0; i < 100; ++i) feed(term, "C\r\n");
    require(term.row(0)[0].glyph == 'C', "history ring wraps while viewing");
    term.live();
    require(term.row(0)[0].glyph == 'C' && term.cursor_visible(), "return to live cursor");
}
