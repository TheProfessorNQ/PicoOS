#ifndef CALC_SHARE_VIEW_STATE_HPP
#define CALC_SHARE_VIEW_STATE_HPP

#include <calc/share_ui.hpp>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace calc::app {

// Retain only visible state. In particular, password damage tracking stores
// asterisks rather than a second copy of the credential.
class ShareViewState final {
public:
    using Text = std::array<char, 29>;
    struct Frame {
        shares::ui::Page page{};
        shares::ManagerState state{};
        std::size_t profile{};
        std::size_t selected{};
        std::size_t first{};
        std::uint32_t sequence{};
        bool is_default{};
        Text edited_value{};
        std::array<char, 49> status{};
    };
    enum class Paint { none, value, row };
    static Text visible_text(std::string_view source, bool password) {
        Text text{};
        const auto count = std::min(source.size(), text.size() - 1U);
        if (password) std::fill_n(text.begin(), count, '*');
        else if (count != 0U)
            std::copy_n(source.end() - static_cast<std::ptrdiff_t>(count), count, text.begin());
        return text;
    }
    void invalidate() { valid_ = false; }
    [[nodiscard]] bool full(const Frame& next) const {
        return !valid_ || next.page != frame_.page || next.state != frame_.state ||
            (next.page != shares::ui::Page::profiles && next.profile != frame_.profile) ||
            (next.page != shares::ui::Page::details && next.sequence != frame_.sequence);
    }
    [[nodiscard]] Paint row(const Frame& next, std::size_t index) const {
        if (full(next) ||
            (next.page == shares::ui::Page::edit && next.first != frame_.first) ||
            ((index == next.selected) != (index == frame_.selected))) return Paint::row;
        if (next.page == shares::ui::Page::details && index == 1U &&
            next.is_default != frame_.is_default) return Paint::value;
        if (next.page == shares::ui::Page::edit && index == next.selected &&
            next.edited_value != frame_.edited_value) return Paint::value;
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
