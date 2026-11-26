#include <calc/printer_ui.hpp>

#include <calc/api.h>

#include <algorithm>
#include <array>

namespace calc::print::ui {
namespace {

constexpr std::size_t detail_row_count = 4U;

bool ready(const ManagerState state) {
    return state == ManagerState::empty || state == ManagerState::loaded;
}

template <typename Value, std::size_t Capacity>
std::size_t find_value(const std::array<Value, Capacity>& values,
                       const std::size_t count, const Value current) {
    for (std::size_t index = 0U; index < count; ++index) {
        if (values[index] == current) return index;
    }
    return 0U;
}

std::size_t wrapped_index(const std::size_t current, const std::size_t count,
                          const int direction) {
    if (count == 0U) return 0U;
    if (direction < 0) return current == 0U ? count - 1U : current - 1U;
    return current + 1U == count ? 0U : current + 1U;
}

}  // namespace

void Controller::begin() {
    page_ = Page::profiles;
    selected_row_ = 0U;
    profile_index_ = 0U;
}

std::size_t Controller::row_count() const {
    if (page_ == Page::details) return detail_row_count;
    if (page_ == Page::confirm_remove) return 2U;
    if (!ready(manager_.state())) return manager_.state() == ManagerState::corrupt ? 1U : 0U;
    return manager_.catalog().count + 1U;  // Scan, followed by saved profiles.
}

bool Controller::has_selected_profile() const {
    return (page_ == Page::details || page_ == Page::confirm_remove) &&
           profile_index_ < manager_.catalog().count;
}

std::size_t Controller::selected_profile_index() const {
    return has_selected_profile() ? profile_index_ : manager_.catalog().count;
}

const Profile* Controller::selected_profile() const {
    return has_selected_profile() ? &manager_.catalog().profiles[profile_index_] : nullptr;
}

void Controller::clamp_selection() {
    const std::size_t count = row_count();
    selected_row_ = count == 0U ? 0U : std::min(selected_row_, count - 1U);
}

EventResult Controller::handle(const std::uint32_t key) {
    // Backspace is editing-only throughout PicoOS and deliberately does not
    // navigate or mutate this non-text screen.
    if (key == CALC_KEY_BACKSPACE) return {};
    switch (page_) {
        case Page::profiles: return handle_profiles(key);
        case Page::details: return handle_details(key);
        case Page::confirm_remove: return handle_confirmation(key);
    }
    return {};
}

EventResult Controller::handle_profiles(const std::uint32_t key) {
    if (key == CALC_KEY_BACK) return {Action::leave, CALC_OK};
    const std::size_t count = row_count();
    if (key == CALC_KEY_UP && selected_row_ > 0U) {
        --selected_row_;
        return {Action::redraw, CALC_OK};
    }
    if (key == CALC_KEY_DOWN && selected_row_ + 1U < count) {
        ++selected_row_;
        return {Action::redraw, CALC_OK};
    }
    if (key != CALC_KEY_CONFIRM || count == 0U) return {};

    if (manager_.state() == ManagerState::corrupt) {
        const CalcResult result = manager_.reset();
        clamp_selection();
        return {Action::redraw, result};
    }
    if (selected_row_ == 0U) return {Action::request_scan, CALC_OK};

    profile_index_ = selected_row_ - 1U;
    if (profile_index_ >= manager_.catalog().count)
        return {Action::redraw, CALC_ERROR_INVALID_STATE};
    page_ = Page::details;
    selected_row_ = 0U;
    return {Action::redraw, CALC_OK};
}

CalcResult Controller::cycle_language(const int direction) {
    const Profile* profile = selected_profile();
    if (profile == nullptr) return CALC_ERROR_INVALID_STATE;
    std::array<Language, 6U> values{Language::automatic};
    std::size_t count = 1U;
    constexpr std::array<Language, 5U> candidates{
        Language::pdf, Language::postscript, Language::pcl5e, Language::plain_text, Language::pwg_raster};
    for (const Language language : candidates) {
        if ((profile->languages & language_bit(language)) != 0U) values[count++] = language;
    }
    const std::size_t current = find_value(values, count, profile->preferred_language);
    return manager_.set_preferred_language(
        profile_index_, values[wrapped_index(current, count, direction)]);
}

CalcResult Controller::cycle_paper(const int direction) {
    const Profile* profile = selected_profile();
    if (profile == nullptr) return CALC_ERROR_INVALID_STATE;
    std::array<std::uint32_t, 4U> values{paper_none};
    std::size_t count = 1U;
    constexpr std::array<std::uint32_t, 3U> candidates{
        paper_letter, paper_legal, paper_a4};
    for (const std::uint32_t paper : candidates) {
        if ((profile->paper_sizes & paper) != 0U) values[count++] = paper;
    }
    const std::size_t current = find_value(values, count, profile->default_paper);
    return manager_.set_default_paper(
        profile_index_, values[wrapped_index(current, count, direction)]);
}

EventResult Controller::handle_details(const std::uint32_t key) {
    if (!has_selected_profile()) {
        page_ = Page::profiles;
        selected_row_ = 0U;
        return {Action::redraw, CALC_ERROR_INVALID_STATE};
    }
    if (key == CALC_KEY_BACK) {
        page_ = Page::profiles;
        selected_row_ = profile_index_ + 1U;
        clamp_selection();
        return {Action::redraw, CALC_OK};
    }
    if (key == CALC_KEY_UP && selected_row_ > 0U) {
        --selected_row_;
        return {Action::redraw, CALC_OK};
    }
    if (key == CALC_KEY_DOWN && selected_row_ + 1U < detail_row_count) {
        ++selected_row_;
        return {Action::redraw, CALC_OK};
    }
    const int direction = key == CALC_KEY_LEFT ? -1 : key == CALC_KEY_RIGHT ? 1 : 0;
    if (selected_row_ == 0U && key == CALC_KEY_CONFIRM)
        return {Action::redraw, manager_.make_default(profile_index_)};
    if (selected_row_ == 1U && (direction != 0 || key == CALC_KEY_CONFIRM))
        return {Action::redraw, cycle_language(direction == 0 ? 1 : direction)};
    if (selected_row_ == 2U && (direction != 0 || key == CALC_KEY_CONFIRM))
        return {Action::redraw, cycle_paper(direction == 0 ? 1 : direction)};
    if (selected_row_ == 3U && key == CALC_KEY_CONFIRM) {
        page_ = Page::confirm_remove;
        selected_row_ = 1U;  // Safe default: No.
        return {Action::redraw, CALC_OK};
    }
    return {};
}

EventResult Controller::handle_confirmation(const std::uint32_t key) {
    if (key == CALC_KEY_BACK) {
        page_ = Page::details;
        selected_row_ = 3U;
        return {Action::redraw, CALC_OK};
    }
    if ((key == CALC_KEY_UP || key == CALC_KEY_LEFT) && selected_row_ > 0U) {
        selected_row_ = 0U;
        return {Action::redraw, CALC_OK};
    }
    if ((key == CALC_KEY_DOWN || key == CALC_KEY_RIGHT) && selected_row_ == 0U) {
        selected_row_ = 1U;
        return {Action::redraw, CALC_OK};
    }
    if (key != CALC_KEY_CONFIRM) return {};
    if (selected_row_ == 1U) {
        page_ = Page::details;
        selected_row_ = 3U;
        return {Action::redraw, CALC_OK};
    }
    const std::size_t former_index = profile_index_;
    const CalcResult result = manager_.remove(profile_index_);
    if (result == CALC_OK) {
        page_ = Page::profiles;
        selected_row_ = std::min(former_index + 1U, manager_.catalog().count);
        profile_index_ = 0U;
    }
    return {Action::redraw, result};
}

}  // namespace calc::print::ui
