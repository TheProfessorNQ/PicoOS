#ifndef CALC_PRINTER_UI_HPP
#define CALC_PRINTER_UI_HPP

#include <calc/printer_manager.hpp>

#include <cstddef>
#include <cstdint>

namespace calc::print::ui {

enum class Page {
    profiles,
    details,
    confirm_remove,
};

enum class Action {
    ignored,
    redraw,
    request_scan,
    leave,
};

struct EventResult {
    Action action{Action::ignored};
    CalcResult result{CALC_OK};
};

// Allocation-free navigation and mutation model for the resident Printers
// settings screen. Rendering and network discovery remain platform-owned.
class Controller final {
public:
    explicit Controller(Manager& manager) : manager_(manager) {}

    void begin();
    [[nodiscard]] EventResult handle(std::uint32_t key);

    [[nodiscard]] Page page() const { return page_; }
    [[nodiscard]] std::size_t selected_row() const { return selected_row_; }
    [[nodiscard]] std::size_t row_count() const;
    [[nodiscard]] bool has_selected_profile() const;
    [[nodiscard]] std::size_t selected_profile_index() const;
    [[nodiscard]] const Profile* selected_profile() const;

private:
    [[nodiscard]] EventResult handle_profiles(std::uint32_t key);
    [[nodiscard]] EventResult handle_details(std::uint32_t key);
    [[nodiscard]] EventResult handle_confirmation(std::uint32_t key);
    [[nodiscard]] CalcResult cycle_language(int direction);
    [[nodiscard]] CalcResult cycle_paper(int direction);
    void clamp_selection();

    Manager& manager_;
    Page page_{Page::profiles};
    std::size_t selected_row_{};
    std::size_t profile_index_{};
};

}  // namespace calc::print::ui

#endif
