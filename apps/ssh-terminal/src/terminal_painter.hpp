#pragma once
#include "terminal.hpp"
#include <calc/cpp.hpp>
namespace ssh_terminal {
inline constexpr std::array<CalcColor, 16> terminal_palette{
    CALC_COLOR_RGB(10,17,28), 0xd74655, 0x6ac77c, 0xd8b557, 0x638de0, 0xc578d2, 0x57c5c9, CALC_COLOR_RGB(217,231,242),
    0x77899e, 0xff727e, 0x8af59d, 0xffdc84, 0x92b3ff, 0xf5a5ff, 0x87f4f4, 0xffffff};
inline CalcResult draw_terminal(const calc::sdk::Canvas& canvas, const Terminal& terminal, bool full, bool live) {
        // New output is normally at the bottom. Replace dirty runs in place;
        // never blank the terminal before rendering its contents.
        for (int y = Terminal::rows-1; y >= 0; --y) {
            const auto damage=full ? Terminal::all_cells : terminal.damage(y);
            const auto& row = terminal.row(y);
            for (int x = 0; x < Terminal::columns;) {
                if ((damage & (std::uint64_t{1} << x)) == 0) { ++x; continue; }
                const auto style_cell = row[x];
                int end = x + 1;
                while (end < Terminal::columns && (damage & (std::uint64_t{1} << end)) != 0 && row[end].colors == style_cell.colors &&
                       row[end].flags == style_cell.flags) ++end;
                unsigned fg = style_cell.colors & 15U, bg = style_cell.colors >> 4;
                if ((style_cell.flags & 2U) != 0 && fg < 8) fg += 8;
                if ((style_cell.flags & 1U) != 0) std::swap(fg, bg);
                const auto px = 4 + x * 6, py = 32 + y * 8;
                auto result=canvas.rectangle(px, py, static_cast<unsigned>((end - x) * 6), 8, terminal_palette[bg]);
                if(result!=CALC_OK) return result;
                int last = end;
                while (last > x && row[last-1].glyph == ' ') --last;
                std::array<char, Terminal::columns * 4 + 1> buffer{};
                std::size_t size{};
                for (int cell = x; cell < last; ++cell) {
                    char glyph[5]{};
                    const auto count = calc::font5x7::encode_utf8(row[cell].glyph, glyph);
                    std::copy_n(glyph, count, buffer.begin() + size);
                    size += count;
                }
                if (size != 0) result=canvas.text(px, py, {buffer.data(), size}, terminal_palette[fg]);
                if(result!=CALC_OK) return result;
                if ((style_cell.flags & 4U) != 0) {
                    result=canvas.rectangle(px, py + 7, static_cast<unsigned>((end - x) * 6), 1, terminal_palette[fg]);
                    if(result!=CALC_OK) return result;
                }
                x = end;
            }
        }
        if (terminal.cursor_visible() && live &&
            (full || (terminal.damage(terminal.y()) & (std::uint64_t{1} << terminal.x())) != 0))
            return canvas.rectangle(4 + terminal.x() * 6, 39 + terminal.y() * 8, 5, 1, CALC_COLOR_RGB(91,226,204));
        return CALC_OK;
    }

}
