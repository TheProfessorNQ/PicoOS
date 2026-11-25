#pragma once
#include "engine.hpp"
#include <calc/versioned_settings.hpp>

namespace dice {
// Schema 2: preferred_color:u8, count:u8; each command_length:u8, ASCII command,
// dice_count:u8, then that many little-endian u16 faces + u8 colors. Replay validates and reconstructs
// sides, term positions and totals. No native structures or doubles on disk.
constexpr unsigned storage_capacity = 2 + 20 * (2 + max_command + 3 * max_dice);
inline unsigned encode(const History& history, std::span<std::uint8_t> out,unsigned preferred) {
    if (out.size() < storage_capacity || preferred>=6) return 0;
    unsigned p = 0;out[p++]=static_cast<std::uint8_t>(preferred); out[p++] = static_cast<std::uint8_t>(history.count);
    for (unsigned i = 0; i < history.count; ++i) {
        const auto& r = history.rolls[i];
        out[p++] = static_cast<std::uint8_t>(r.text().size());
        for (char c : r.text()) out[p++] = static_cast<std::uint8_t>(c);
        out[p++] = static_cast<std::uint8_t>(r.count);
        for (unsigned d = 0; d < r.count; ++d) {
            out[p++] = static_cast<std::uint8_t>(r.dice[d].face);
            out[p++] = static_cast<std::uint8_t>(r.dice[d].face >> 8);
            out[p++] = r.dice[d].color;
        }
    }
    return p;
}
inline bool decode(std::span<const std::uint8_t> in, History& history,unsigned& preferred) {
    history.count = 0;
    if (in.size()<2 || in[0]>=6 || in[1] > 20) return false;
    unsigned p = 2;
    Roll saved{}, result{};
    for (unsigned i = 0; i < in[1]; ++i) {
        if (p >= in.size()) return false;
        const auto length = in[p++];
        if (!length || length > max_command || p + length + 1 > in.size()) return false;
        for (unsigned c = 0; c < length; ++c) {
            if (in[p] < 32 || in[p] > 126) return false;
            saved.command[c] = static_cast<char>(in[p++]);
        }
        saved.command[length] = 0; saved.count = in[p++];
        if (saved.count > max_dice || p + saved.count * 3 > in.size()) return false;
        for (unsigned d = 0; d < saved.count; ++d) {
            saved.dice[d].face = static_cast<std::uint16_t>(in[p] | (in[p + 1] << 8)); p += 2;
            saved.dice[d].color=in[p++];if(saved.dice[d].color>=6)return false;
        }
        if (evaluate(saved.text(), result, nullptr, nullptr, &saved)) return false;
        for(unsigned d=0;d<result.count;++d)result.dice[d].color=saved.dice[d].color;
        for (unsigned j = 0; j < i; ++j) if (same_command(history.rolls[j].text(), result.text())) return false;
        history.rolls[i] = result;
    }
    if (p != in.size()) return false;
    history.count = in[1];preferred=in[0]; return true;
}
}
