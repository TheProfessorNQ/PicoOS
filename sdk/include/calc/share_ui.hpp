#ifndef CALC_SHARE_UI_HPP
#define CALC_SHARE_UI_HPP

#include <calc/share_catalog.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::shares::ui {

enum class Page {
    profiles,
    details,
    edit,
    confirm_remove,
};

enum class Action {
    ignored,
    redraw,
    request_test,
    leave,
};

struct EventResult {
    Action action{Action::ignored};
    CalcResult result{CALC_OK};
};

inline constexpr std::size_t editable_field_count = 7U;
inline constexpr std::size_t edit_row_count = editable_field_count + 2U;

// Shared allocation-free navigation and editing model for the resident SMB
// profile screen. Rendering and connection testing remain platform-owned.
class Controller final {
public:
    explicit Controller(Manager& manager) : manager_(manager) {}

    void begin();
    [[nodiscard]] EventResult handle_key(std::uint32_t key);
    [[nodiscard]] EventResult handle_text(std::uint32_t codepoint);

    [[nodiscard]] Page page() const { return page_; }
    [[nodiscard]] std::size_t selected_row() const { return selected_row_; }
    [[nodiscard]] std::size_t row_count() const;
    [[nodiscard]] std::size_t cursor() const { return cursor_; }
    [[nodiscard]] bool adding() const { return adding_; }
    [[nodiscard]] bool has_selected_profile() const;
    [[nodiscard]] std::size_t selected_profile_index() const;
    [[nodiscard]] const Profile* selected_profile() const;
    [[nodiscard]] const Profile& draft() const { return draft_; }
    [[nodiscard]] std::string_view field_text(std::size_t field) const;

private:
    [[nodiscard]] EventResult handle_profiles(std::uint32_t key);
    [[nodiscard]] EventResult handle_details(std::uint32_t key);
    [[nodiscard]] EventResult handle_edit(std::uint32_t key);
    [[nodiscard]] EventResult handle_confirmation(std::uint32_t key);
    [[nodiscard]] std::span<char> field_buffer(std::size_t field);
    [[nodiscard]] std::span<const char> field_buffer(std::size_t field) const;
    void begin_add();
    void begin_edit();
    void cancel_edit();
    void select_edit_row(std::size_t row);
    void clamp_selection();

    Manager& manager_;
    Page page_{Page::profiles};
    std::size_t selected_row_{};
    std::size_t profile_index_{};
    std::size_t cursor_{};
    bool adding_{};
    Profile draft_{};
};

}  // namespace calc::shares::ui

#endif
