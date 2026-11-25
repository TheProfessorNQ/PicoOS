#include <calc/share_ui.hpp>

#include <calc/api.h>

#include <algorithm>

namespace calc::shares::ui {
namespace {

constexpr std::size_t detail_row_count = 4U;

bool ready(const ManagerState state) {
    return state == ManagerState::empty || state == ManagerState::loaded;
}

std::size_t text_length(const std::span<const char> buffer) {
    const auto end = std::find(buffer.begin(), buffer.end(), '\0');
    return static_cast<std::size_t>(end - buffer.begin());
}

}  // namespace

void Controller::begin() {
    page_ = Page::profiles;
    selected_row_ = 0U;
    profile_index_ = 0U;
    cursor_ = 0U;
    adding_ = false;
    draft_ = {};
}

std::size_t Controller::row_count() const {
    if (page_ == Page::details) return detail_row_count;
    if (page_ == Page::edit) return edit_row_count;
    if (page_ == Page::confirm_remove) return 2U;
    if (!ready(manager_.state())) return manager_.state() == ManagerState::corrupt ? 1U : 0U;
    return manager_.catalog().count + 1U;  // Add, followed by saved profiles.
}

bool Controller::has_selected_profile() const {
    return !adding_ && profile_index_ < manager_.catalog().count &&
           (page_ == Page::details || page_ == Page::edit ||
            page_ == Page::confirm_remove);
}

std::size_t Controller::selected_profile_index() const {
    return has_selected_profile() ? profile_index_ : manager_.catalog().count;
}

const Profile* Controller::selected_profile() const {
    return has_selected_profile() ? &manager_.catalog().profiles[profile_index_] : nullptr;
}

std::span<char> Controller::field_buffer(const std::size_t field) {
    switch (field) {
        case 0U: return draft_.display_name;
        case 1U: return draft_.server;
        case 2U: return draft_.share;
        case 3U: return draft_.user;
        case 4U: return draft_.password;
        case 5U: return draft_.domain;
        case 6U: return draft_.root;
        default: return {};
    }
}

std::span<const char> Controller::field_buffer(const std::size_t field) const {
    switch (field) {
        case 0U: return draft_.display_name;
        case 1U: return draft_.server;
        case 2U: return draft_.share;
        case 3U: return draft_.user;
        case 4U: return draft_.password;
        case 5U: return draft_.domain;
        case 6U: return draft_.root;
        default: return {};
    }
}

std::string_view Controller::field_text(const std::size_t field) const {
    const auto buffer = field_buffer(field);
    return {buffer.data(), text_length(buffer)};
}

void Controller::clamp_selection() {
    const std::size_t count = row_count();
    selected_row_ = count == 0U ? 0U : std::min(selected_row_, count - 1U);
}

void Controller::select_edit_row(const std::size_t row) {
    selected_row_ = std::min(row, edit_row_count - 1U);
    cursor_ = selected_row_ < editable_field_count
                  ? text_length(field_buffer(selected_row_)) : 0U;
}

void Controller::begin_add() {
    adding_ = true;
    draft_ = {};
    page_ = Page::edit;
    select_edit_row(0U);
}

void Controller::begin_edit() {
    const Profile* profile = selected_profile();
    if (profile == nullptr) return;
    adding_ = false;
    draft_ = *profile;
    page_ = Page::edit;
    select_edit_row(0U);
}

void Controller::cancel_edit() {
    if (adding_) {
        page_ = Page::profiles;
        selected_row_ = 0U;
    } else {
        page_ = Page::details;
        selected_row_ = 0U;
    }
    adding_ = false;
    draft_ = {};
    cursor_ = 0U;
}

EventResult Controller::handle_key(const std::uint32_t key) {
    switch (page_) {
        case Page::profiles: return handle_profiles(key);
        case Page::details: return handle_details(key);
        case Page::edit: return handle_edit(key);
        case Page::confirm_remove: return handle_confirmation(key);
    }
    return {};
}

EventResult Controller::handle_text(const std::uint32_t codepoint) {
    if (page_ != Page::edit || selected_row_ >= editable_field_count ||
        codepoint < 0x20U || codepoint > 0x7eU)
        return {};
    auto buffer = field_buffer(selected_row_);
    const std::size_t length = text_length(buffer);
    if (length + 1U >= buffer.size()) return {Action::redraw, CALC_ERROR_NO_SPACE};
    cursor_ = std::min(cursor_, length);
    std::move_backward(buffer.begin() + static_cast<std::ptrdiff_t>(cursor_),
                       buffer.begin() + static_cast<std::ptrdiff_t>(length + 1U),
                       buffer.begin() + static_cast<std::ptrdiff_t>(length + 2U));
    buffer[cursor_++] = static_cast<char>(codepoint);
    return {Action::redraw, CALC_OK};
}

EventResult Controller::handle_profiles(const std::uint32_t key) {
    // Backspace is editing-only and never navigates this list.
    if (key == CALC_KEY_BACKSPACE) return {};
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
    if (selected_row_ == 0U) {
        begin_add();
        return {Action::redraw, CALC_OK};
    }
    profile_index_ = selected_row_ - 1U;
    if (profile_index_ >= manager_.catalog().count)
        return {Action::redraw, CALC_ERROR_INVALID_STATE};
    adding_ = false;
    page_ = Page::details;
    selected_row_ = 0U;
    return {Action::redraw, CALC_OK};
}

EventResult Controller::handle_details(const std::uint32_t key) {
    if (!has_selected_profile()) {
        page_ = Page::profiles;
        selected_row_ = 0U;
        return {Action::redraw, CALC_ERROR_INVALID_STATE};
    }
    if (key == CALC_KEY_BACKSPACE) return {};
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
    if (key != CALC_KEY_CONFIRM) return {};
    if (selected_row_ == 0U) {
        begin_edit();
        return {Action::redraw, CALC_OK};
    }
    if (selected_row_ == 1U)
        return {Action::redraw, manager_.make_default(profile_index_)};
    if (selected_row_ == 2U) return {Action::request_test, CALC_OK};
    page_ = Page::confirm_remove;
    selected_row_ = 1U;  // Safe default: No.
    return {Action::redraw, CALC_OK};
}

EventResult Controller::handle_edit(const std::uint32_t key) {
    if (key == CALC_KEY_BACK) {
        cancel_edit();
        return {Action::redraw, CALC_OK};
    }
    if (key == CALC_KEY_UP && selected_row_ > 0U) {
        select_edit_row(selected_row_ - 1U);
        return {Action::redraw, CALC_OK};
    }
    if (key == CALC_KEY_DOWN && selected_row_ + 1U < edit_row_count) {
        select_edit_row(selected_row_ + 1U);
        return {Action::redraw, CALC_OK};
    }
    if (selected_row_ < editable_field_count) {
        auto buffer = field_buffer(selected_row_);
        const std::size_t length = text_length(buffer);
        cursor_ = std::min(cursor_, length);
        if (key == CALC_KEY_LEFT && cursor_ > 0U) {
            --cursor_;
            return {Action::redraw, CALC_OK};
        }
        if (key == CALC_KEY_RIGHT && cursor_ < length) {
            ++cursor_;
            return {Action::redraw, CALC_OK};
        }
        if (key == CALC_KEY_BACKSPACE) {
            if (cursor_ == 0U) return {};
            std::move(buffer.begin() + static_cast<std::ptrdiff_t>(cursor_),
                      buffer.begin() + static_cast<std::ptrdiff_t>(length + 1U),
                      buffer.begin() + static_cast<std::ptrdiff_t>(cursor_ - 1U));
            --cursor_;
            return {Action::redraw, CALC_OK};
        }
        if (key == CALC_KEY_CONFIRM) {
            select_edit_row(selected_row_ + 1U);
            return {Action::redraw, CALC_OK};
        }
        return {};
    }
    if (key != CALC_KEY_CONFIRM) return {};
    if (selected_row_ == editable_field_count + 1U) {
        cancel_edit();
        return {Action::redraw, CALC_OK};
    }
    if (!valid(draft_)) return {Action::redraw, CALC_ERROR_INVALID_ARGUMENT};
    std::size_t saved_index = profile_index_;
    const CalcResult result = adding_ ? manager_.upsert(draft_, saved_index)
                                      : manager_.update(profile_index_, draft_);
    if (result != CALC_OK) return {Action::redraw, result};
    profile_index_ = saved_index;
    adding_ = false;
    draft_ = {};
    cursor_ = 0U;
    page_ = Page::details;
    selected_row_ = 0U;
    return {Action::redraw, CALC_OK};
}

EventResult Controller::handle_confirmation(const std::uint32_t key) {
    if (key == CALC_KEY_BACKSPACE) return {};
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

}  // namespace calc::shares::ui
