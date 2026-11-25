#pragma once

#include <calc/api.h>
#include <calc/font5x7.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace ssh_terminal {

class Terminal {
public:
    static constexpr int columns = 52;
    static constexpr int rows = 32;
    static constexpr int history_rows = 64;
    struct Cell {
        std::uint16_t glyph{};
        std::uint8_t colors{}; // low nibble foreground, high nibble background
        std::uint8_t flags{};  // reverse, bold, underline
    };
    using Row = std::array<Cell, columns>;
    static constexpr std::uint64_t all_cells = (std::uint64_t{1} << columns) - 1;
    std::uint64_t damage(int row) const { return damage_[row]; }
    void invalidate() { damage_.fill(all_cells); }
    void acknowledge_draw() { damage_.fill(0); }

    void reset() {
        reset_page(primary_);
        reset_page(secondary_);
        reply_size_ = 0;
        head_ = history_count_ = view_ = utf_remaining_ = 0;
        colors_ = 7; flags_ = 0;
        cursor_ = wrap_ = true;
        alternate_ = application_cursor_ = false;
        state_ = State::ground;
        invalidate();
    }
    void feed(const std::span<const char> bytes) {
        const auto old_x=x(), old_y=y();
        const auto old_cursor=cursor_visible();
        for (const char byte : bytes) consume(static_cast<unsigned char>(byte));
        if (old_x != x() || old_y != y() || old_cursor != cursor_visible()) {
            if (old_cursor) damage_[old_y] |= std::uint64_t{1} << old_x;
            if (cursor_visible()) damage_[y()] |= std::uint64_t{1} << x();
        }
    }
    const Row& row(const int index) const {
        const int logical = index - view_;
        return logical >= 0 ? page().lines[logical] :
            history_[(head_ + history_rows + logical) % history_rows];
    }
    int x() const { return page().x; }
    int y() const { return page().y; }
    bool cursor_visible() const { return cursor_ && view_ == 0; }
    bool history_view() const { return view_ != 0; }
    void scroll_view(const int lines) {
        const auto previous=view_;
        if (!alternate_) view_ = std::clamp(view_ + lines, 0, history_count_);
        if (previous != view_) invalidate();
    }
    void live() { if (view_ != 0) { view_ = 0; invalidate(); } }

    std::string_view reply() const { return {reply_.data(), reply_size_}; }
    void clear_reply() { reply_size_ = 0; }

    std::size_t key(const CalcInputEvent& event, std::array<char, 16>& out) const {
        const bool alt = (event.modifiers & CALC_INPUT_MODIFIER_ALT) != 0;
        const bool control = (event.modifiers & CALC_INPUT_MODIFIER_CONTROL) != 0;
        const bool shift = (event.modifiers & CALC_INPUT_MODIFIER_SHIFT) != 0;
        char text[5]{};
        std::string_view value;
        if (event.type == CALC_INPUT_EVENT_TEXT) {
            auto cp = event.codepoint;
            if (control) {
                if (cp >= 'a' && cp <= 'z') cp -= 'a' - 'A';
                if (cp >= '@' && cp <= '_') cp &= 31U;
                else if (cp == ' ') cp = 0U;
                else if (cp == '?') cp = 127U;
                else return 0;
                text[0] = static_cast<char>(cp);
                value = {text, 1};
            } else if (cp >= ' ' && cp != 127U) {
                value = {text, calc::font5x7::encode_utf8(cp, text)};
            }
        } else if (event.type == CALC_INPUT_EVENT_KEY_DOWN) {
            char arrow{};
            switch (event.key) {
                case CALC_KEY_CONFIRM: value = "\r"; break;
                case CALC_KEY_TAB: value = shift ? "\x1b[Z" : "\t"; break;
                case CALC_KEY_BACKSPACE: value = control ? "\b" : "\x7f"; break;
                case CALC_KEY_BACK: value = "\x1b"; break;
                case CALC_KEY_HOME: value = "\x1b[H"; break;
                case CALC_KEY_END: value = "\x1b[F"; break;
                case CALC_KEY_DELETE: value = "\x1b[3~"; break;
                case CALC_KEY_UP: arrow = 'A'; break;
                case CALC_KEY_DOWN: arrow = 'B'; break;
                case CALC_KEY_RIGHT: arrow = 'C'; break;
                case CALC_KEY_LEFT: arrow = 'D'; break;
                case CALC_KEY_MENU: value = "\x1bOP"; break;
                case CALC_KEY_FUNCTION_2: value = "\x1bOQ"; break;
                case CALC_KEY_FUNCTION_3: value = "\x1bOR"; break;
                case CALC_KEY_FUNCTION_4: value = "\x1bOS"; break;
                case CALC_KEY_FUNCTION_5: value = "\x1b[15~"; break;
                case CALC_KEY_FUNCTION_6: value = "\x1b[17~"; break;
                case CALC_KEY_FUNCTION_7: value = "\x1b[18~"; break;
                case CALC_KEY_FUNCTION_8: value = "\x1b[19~"; break;
                case CALC_KEY_FUNCTION_9: value = "\x1b[20~"; break;
                default: break;
            }
            if (arrow != 0) {
                const auto modifier = (shift ? 1 : 0) + (alt ? 2 : 0) + (control ? 4 : 0);
                out[0] = '\x1b';
                if (modifier == 0) {
                    out[1] = application_cursor_ ? 'O' : '[';
                    out[2] = arrow;
                    return 3;
                }
                out[1] = '['; out[2] = '1'; out[3] = ';';
                out[4] = static_cast<char>('1' + modifier); out[5] = arrow;
                return 6;
            }
        }
        if (value.empty()) return 0;
        const std::size_t prefix = alt ? 1U : 0U;
        if (alt) out[0] = '\x1b';
        std::copy(value.begin(), value.end(), out.begin() + prefix);
        return prefix + value.size();
    }

private:
    struct Page {
        std::array<Row, rows> lines{};
        int x{}, y{}, saved_x{}, saved_y{}, top{}, bottom{};
        bool wrap_pending{};
    };
    static void reset_page(Page& p) {
        for (auto& row : p.lines) row.fill(Cell{' ', 7, 0});
        p.x = p.y = p.saved_x = p.saved_y = p.top = 0;
        p.bottom = rows - 1;
        p.wrap_pending = false;
    }
    enum class State { ground, escape, charset, csi, string, string_escape };
    Page& page() { return alternate_ ? secondary_ : primary_; }
    const Page& page() const { return alternate_ ? secondary_ : primary_; }
    Cell blank() const { return {' ', colors_, 0}; }
    void dirty(int y, int begin, int end) {
        if (view_ != 0) { invalidate(); return; }
        for (int x=begin; x<end; ++x) damage_[y] |= std::uint64_t{1} << x;
    }
    void erase(Row& line, const int start, const int end) {
        const auto y=static_cast<int>(&line - page().lines.data());
        const auto value=blank();
        for (int x=start; x<end; ++x) {
            if (line[x].glyph != value.glyph || line[x].colors != value.colors || line[x].flags != value.flags)
                dirty(y,x,x+1);
            line[x]=value;
        }
    }
    void scroll_up(const int start, const int end, const int count, const bool log) {
        for (int y=start; y<=end; ++y) dirty(y,0,columns);
        auto& lines = page().lines;
        for (int i = 0; i < count; ++i) {
            if (log && !alternate_ && start == 0 && end == rows - 1) {
                history_[head_] = lines[0];
                head_ = (head_ + 1) % history_rows;
                history_count_ = std::min(history_count_ + 1, history_rows);
                if (view_ != 0) view_ = std::min(view_ + 1, history_count_);
            }
            for (int j = start; j < end; ++j) lines[j] = lines[j + 1];
            erase(lines[end], 0, columns);
        }
    }
    void scroll_down(const int start, const int end, const int count) {
        for (int y=start; y<=end; ++y) dirty(y,0,columns);
        auto& lines = page().lines;
        for (int i = 0; i < count; ++i) {
            for (int j = end; j > start; --j) lines[j] = lines[j - 1];
            erase(lines[start], 0, columns);
        }
    }
    void line_feed() {
        auto& p = page();
        p.wrap_pending = false;
        if (p.y == p.bottom) scroll_up(p.top, p.bottom, 1, true);
        else p.y = std::min(p.y + 1, rows - 1);
    }
    void put(const std::uint32_t glyph) {
        auto& p = page();
        if (p.wrap_pending) { p.x = 0; line_feed(); }
        dirty(p.y,p.x,p.x+1);
        p.lines[p.y][p.x] = {static_cast<std::uint16_t>(glyph <= 0xffffU ? glyph : 0xfffdU),
                            colors_, flags_};
        if (p.x < columns - 1) ++p.x;
        else p.wrap_pending = wrap_;
    }
    void append_reply(const std::string_view bytes) {
        if (bytes.size() > reply_.size() - reply_size_) return;
        std::copy(bytes.begin(), bytes.end(), reply_.begin() + reply_size_);
        reply_size_ += bytes.size();
    }
    void report_cursor() {
        const auto y = page().y + 1;
        const auto x = page().x + 1;
        const char text[]{'\x1b', '[', static_cast<char>('0' + y / 10),
            static_cast<char>('0' + y % 10), ';', static_cast<char>('0' + x / 10),
            static_cast<char>('0' + x % 10), 'R'};
        append_reply({text, sizeof(text)});
    }
    int arg(const unsigned i, const int fallback = 1) const {
        return i > param_ || params_[i] == 0 ? fallback : params_[i];
    }
    void sgr() {
        for (unsigned i = 0; i <= param_; ++i) {
            const int n = params_[i];
            if (n == 0) { colors_ = 7; flags_ = 0; }
            else if (n == 1) flags_ |= 2U;
            else if (n == 4) flags_ |= 4U;
            else if (n == 7) flags_ |= 1U;
            else if (n == 22) flags_ &= 5U;
            else if (n == 24) flags_ &= 3U;
            else if (n == 27) flags_ &= 6U;
            else if (n >= 30 && n < 38) foreground(n - 30);
            else if (n >= 40 && n < 48) background(n - 40);
            else if (n >= 90 && n < 98) foreground(n - 82);
            else if (n >= 100 && n < 108) background(n - 92);
            else if (n == 39) foreground(7);
            else if (n == 49) background(0);
            else if ((n == 38 || n == 48) && i < param_) {
                if (params_[i + 1] == 5 && i + 2 <= param_) {
                    const int index = params_[i + 2];
                    if (index < 16) { if (n == 38) foreground(index); else background(index); }
                    i += 2;
                } else if (params_[i + 1] == 2 && i + 4 <= param_) i += 4;
                else break;
            }
        }
    }
    void foreground(const int index) { colors_ = static_cast<std::uint8_t>((colors_ & 0xf0U) | index); }
    void background(const int index) { colors_ = static_cast<std::uint8_t>((colors_ & 0x0fU) | (index << 4)); }
    void csi(const unsigned char command) {
        auto& p = page();
        if (ignored_) return;
        if (private_) {
            if (command != 'h' && command != 'l') return;
            const bool on = command == 'h';
            for (unsigned i = 0; i <= param_; ++i) {
                switch (params_[i]) {
                    case 1: application_cursor_ = on; break;
                    case 7: wrap_ = on; break;
                    case 25: cursor_ = on; break;
                    case 47: case 1047: case 1049:
                        if (on && !alternate_) reset_page(secondary_);
                        alternate_ = on;
                        view_ = 0;
                        invalidate();
                        break;
                    default: break;
                }
            }
            return;
        }
        const int count = arg(0);
        auto& line = p.lines[p.y];
        if (command != 'm') p.wrap_pending = false;
        switch (command) {
            case 'A': p.y = std::max(0, p.y - count); break;
            case 'B': case 'e': p.y = std::min(rows - 1, p.y + count); break;
            case 'C': case 'a': p.x = std::min(columns - 1, p.x + count); break;
            case 'D': p.x = std::max(0, p.x - count); break;
            case 'E': p.y = std::min(rows - 1, p.y + count); p.x = 0; break;
            case 'F': p.y = std::max(0, p.y - count); p.x = 0; break;
            case 'G': case '`': p.x = std::min(columns - 1, count - 1); break;
            case 'd': p.y = std::min(rows - 1, count - 1); break;
            case 'H': case 'f':
                p.y = std::min(rows - 1, count - 1);
                p.x = std::min(columns - 1, arg(1) - 1);
                break;
            case 'J':
                if (params_[0] == 0 || params_[0] == 2) {
                    erase(line, params_[0] == 2 ? 0 : p.x, columns);
                    for (int i = p.y + 1; i < rows; ++i) erase(p.lines[i], 0, columns);
                }
                if (params_[0] == 1 || params_[0] == 2) {
                    erase(line, 0, params_[0] == 2 ? columns : p.x + 1);
                    for (int i = 0; i < p.y; ++i) erase(p.lines[i], 0, columns);
                }
                if (params_[0] == 3 && !alternate_) { view_ = head_ = history_count_ = 0; invalidate(); }
                break;
            case 'K':
                if (params_[0] == 0) erase(line, p.x, columns);
                else if (params_[0] == 1) erase(line, 0, p.x + 1);
                else if (params_[0] == 2) erase(line, 0, columns);
                break;
            case '@': {
                dirty(p.y,p.x,columns);
                const int n = std::min(count, columns - p.x);
                std::move_backward(line.begin() + p.x, line.end() - n, line.end());
                erase(line, p.x, p.x + n);
                break;
            }
            case 'P': {
                dirty(p.y,p.x,columns);
                const int n = std::min(count, columns - p.x);
                std::move(line.begin() + p.x + n, line.end(), line.begin() + p.x);
                erase(line, columns - n, columns);
                break;
            }
            case 'X': erase(line, p.x, std::min(columns, p.x + count)); break;
            case 'L':
                if (p.y >= p.top && p.y <= p.bottom)
                    scroll_down(p.y, p.bottom, std::min(count, p.bottom - p.y + 1));
                break;
            case 'M':
                if (p.y >= p.top && p.y <= p.bottom)
                    scroll_up(p.y, p.bottom, std::min(count, p.bottom - p.y + 1), false);
                break;
            case 'S': scroll_up(p.top, p.bottom, std::min(count, p.bottom - p.top + 1), true); break;
            case 'T': scroll_down(p.top, p.bottom, std::min(count, p.bottom - p.top + 1)); break;
            case 'm': sgr(); break;
            case 's': p.saved_x = p.x; p.saved_y = p.y; break;
            case 'u': p.x = p.saved_x; p.y = p.saved_y; break;
            case 'r':
                if (count < arg(1, rows) && arg(1, rows) <= rows) {
                    p.top = count - 1; p.bottom = arg(1, rows) - 1; p.x = p.y = 0;
                }
                break;
            case 'n':
                if (count == 5) append_reply("\x1b[0n");
                else if (count == 6) report_cursor();
                break;
            case 'c': append_reply("\x1b[?1;2c"); break;
            default: break;
        }
    }
    void consume(unsigned char byte) {
        if (state_ == State::string || state_ == State::string_escape) {
            if (byte == 7 || (state_ == State::string_escape && byte == '\\')) state_ = State::ground;
            else state_ = byte == 27 ? State::string_escape : State::string;
            return;
        }
        if (state_ == State::ground && utf_remaining_ != 0) {
            if ((byte & 0xc0U) == 0x80U) {
                utf_code_ = (utf_code_ << 6) | (byte & 63U);
                if (--utf_remaining_ == 0)
                    put(utf_code_ >= utf_min_ && utf_code_ <= 0x10ffffU &&
                        !(utf_code_ >= 0xd800U && utf_code_ <= 0xdfffU) ? utf_code_ : 0xfffdU);
                return;
            }
            utf_remaining_ = 0;
            put(0xfffdU);
        }
        if (byte == 27) { state_ = State::escape; return; }
        if (byte == 24 || byte == 26) { state_ = State::ground; return; }
        auto& p = page();
        if (state_ == State::charset) { state_ = State::ground; return; }
        if (state_ == State::escape) {
            state_ = State::ground;
            switch (byte) {
                case '[': params_.fill(0); param_ = 0; private_ = ignored_ = false; state_ = State::csi; break;
                case ']': case 'P': case '_': case '^': case 'X': state_ = State::string; break;
                case '(': case ')': case '*': case '+': case '#': state_ = State::charset; break;
                case '7': p.saved_x = p.x; p.saved_y = p.y; break;
                case '8': p.x = p.saved_x; p.y = p.saved_y; p.wrap_pending = false; break;
                case 'D': line_feed(); break;
                case 'E': p.x = 0; line_feed(); break;
                case 'M':
                    if (p.y == p.top) scroll_down(p.top, p.bottom, 1);
                    else p.y = std::max(0, p.y - 1);
                    p.wrap_pending = false;
                    break;
                case 'c': reset(); break;
                default: break;
            }
            return;
        }
        if (state_ == State::csi) {
            if (byte >= '0' && byte <= '9') {
                params_[param_] = std::min(9999, params_[param_] * 10 + byte - '0');
            } else if (byte == ';') {
                if (param_ + 1 < params_.size()) ++param_; else ignored_ = true;
            } else if (byte == '?' && param_ == 0 && params_[0] == 0) private_ = true;
            else if (byte >= 0x40 && byte <= 0x7e) { csi(byte); state_ = State::ground; }
            else if (byte >= 0x20) ignored_ = true;
            return;
        }
        if (byte == '\r') { p.x = 0; p.wrap_pending = false; }
        else if (byte == '\n' || byte == '\v' || byte == '\f') line_feed();
        else if (byte == '\b') { p.x = std::max(0, p.x - 1); p.wrap_pending = false; }
        else if (byte == '\t') { p.x = std::min(columns - 1, (p.x / 8 + 1) * 8); p.wrap_pending = false; }
        else if (byte >= 0x20 && byte < 0x7f) put(byte);
        else if (byte >= 0xc2 && byte <= 0xf4) {
            utf_remaining_ = byte < 0xe0 ? 1 : byte < 0xf0 ? 2 : 3;
            utf_min_ = byte < 0xe0 ? 0x80U : byte < 0xf0 ? 0x800U : 0x10000U;
            utf_code_ = byte & ((1U << (6 - utf_remaining_)) - 1U);
        } else if (byte >= 0x80) put(0xfffdU);
    }

    Page primary_{}, secondary_{};
    std::array<std::uint64_t, rows> damage_{};
    std::array<Row, history_rows> history_{};
    std::array<int, 16> params_{};
    std::array<char, 128> reply_{};
    std::size_t reply_size_{};
    int head_{}, history_count_{}, view_{}, utf_remaining_{};
    unsigned param_{};
    std::uint32_t utf_code_{}, utf_min_{};
    std::uint8_t colors_{}, flags_{};
    bool cursor_{}, wrap_{}, alternate_{}, application_cursor_{}, private_{}, ignored_{};
    State state_{State::ground};
};

} // namespace ssh_terminal
