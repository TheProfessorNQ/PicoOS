#ifndef CALC_PRINTER_VIEW_STATE_HPP
#define CALC_PRINTER_VIEW_STATE_HPP

#include <calc/printer_ui.hpp>
#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::app {

// Only retain the small values needed for damage tracking, not printer profiles
// or a framebuffer. Catalog edits on the details page repaint values in place.
class PrinterViewState final {
public:
    struct Frame {
        print::ui::Page page{};
        print::ManagerState state{};
        std::size_t profile{};
        std::size_t selected{};
        std::uint32_t sequence{};
        std::array<std::uint32_t, 4> values{};
        std::array<char, 49> status{};
    };
    enum class Paint { none, value, row };
    void invalidate() { valid_ = false; }
    [[nodiscard]] bool full(const Frame& next) const {
        return !valid_ || next.page != frame_.page || next.state != frame_.state ||
            (next.page != print::ui::Page::profiles && next.profile != frame_.profile) ||
            (next.page != print::ui::Page::details && next.sequence != frame_.sequence);
    }
    [[nodiscard]] Paint row(const Frame& next, std::size_t index) const {
        if (full(next) || ((index == next.selected) != (index == frame_.selected)))
            return Paint::row;
        if (next.page == print::ui::Page::details && index < next.values.size() &&
            next.values[index] != frame_.values[index]) return Paint::value;
        return Paint::none;
    }
    [[nodiscard]] bool status(const Frame& next) const {
        return full(next) || next.status != frame_.status;
    }
    void commit(const Frame& next) { frame_ = next; valid_ = true; }
private:
    Frame frame_{};
    bool valid_{};
};
} // namespace calc::app
#endif
