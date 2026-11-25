#include <calc/bluetooth_ui.hpp>

#include <calc/api.h>

#include <algorithm>

namespace calc::bluetooth::ui {

void Controller::begin(const Profile required_profile) {
    required_profile_ = required_profile;
    page_ = Page::targets;
    selected_row_ = 0U;
    cursor_ = 0U;
    alias_size_ = 0U;
    alias_.fill('\0');
    prompt_peer_ = {};
    renaming_ = false;
    refresh_targets();
    static_cast<void>(sync_pending_alias());
}

void Controller::refresh_targets() {
    const PeerHandle selected = target_at(selected_row_);
    targets_.fill({});
    target_count_ = 0U;
    for (std::size_t index = 0U; index < model_.saved_count(); ++index) {
        const SavedPeer* peer = model_.saved_peer_at(index);
        if (peer == nullptr) continue;
        if (required_profile_ != Profile::none &&
            !contains(peer->profiles, required_profile_))
            continue;
        targets_[target_count_++] = peer->handle;
    }
    selected_row_ = 0U;
    if (selected) {
        for (std::size_t row = 0U; row < target_count_; ++row) {
            if (targets_[row] == selected) {
                selected_row_ = row;
                break;
            }
        }
    }
}

PeerHandle Controller::target_at(const std::size_t row) const {
    return row < target_count_ ? targets_[row] : PeerHandle{};
}

const SavedPeer* Controller::target_peer_at(const std::size_t row) const {
    return model_.saved_peer(target_at(row));
}

const SavedPeer* Controller::selected_target() const {
    return target_peer_at(selected_row_);
}

const SavedPeer* Controller::prompted_peer() const {
    return model_.saved_peer(prompt_peer_);
}

bool Controller::sync_pending_alias() {
    const PeerHandle pending = model_.pending_alias_prompt();
    if (!pending) {
        if (renaming_ && model_.saved_peer(prompt_peer_) != nullptr) return false;
        const bool changed = page_ != Page::targets;
        if (changed) return_to_targets();
        return changed;
    }
    if (prompt_peer_ == pending &&
        (page_ == Page::alias_question || page_ == Page::alias_edit))
        return false;
    if (model_.saved_peer(pending) == nullptr) return false;
    prompt_peer_ = pending;
    page_ = Page::alias_question;
    selected_row_ = 0U;  // Yes is the convenient default; Escape still declines.
    cursor_ = 0U;
    alias_size_ = 0U;
    alias_.fill('\0');
    return true;
}

bool Controller::begin_rename() {
    const auto* peer = selected_target();
    if (page_ != Page::targets || peer == nullptr) return false;
    renaming_ = true;
    prompt_peer_ = peer->handle;
    alias_ = peer->alias;
    cursor_ = alias_size_ = peer->alias_size;
    page_ = Page::alias_edit;
    return true;
}

void Controller::return_to_targets() {
    const PeerHandle completed_peer = prompt_peer_;
    page_ = Page::targets;
    renaming_ = false;
    prompt_peer_ = {};
    cursor_ = 0U;
    alias_size_ = 0U;
    alias_.fill('\0');
    refresh_targets();
    for (std::size_t row = 0U; row < target_count_; ++row) {
        if (targets_[row] == completed_peer) {
            selected_row_ = row;
            break;
        }
    }
}

EventResult Controller::handle_key(const std::uint32_t key) {
    static_cast<void>(sync_pending_alias());
    switch (page_) {
        case Page::targets: return handle_targets(key);
        case Page::alias_question: return handle_alias_question(key);
        case Page::alias_edit: return handle_alias_edit(key);
    }
    return {};
}

EventResult Controller::handle_text(const std::uint32_t codepoint) {
    if (page_ != Page::alias_edit || codepoint < 0x20U || codepoint > 0x7eU)
        return {};
    if (alias_size_ >= maximum_name_bytes)
        return {Action::redraw, Result::capacity, prompt_peer_};
    cursor_ = std::min(cursor_, alias_size_);
    std::move_backward(alias_.begin() + static_cast<std::ptrdiff_t>(cursor_),
                       alias_.begin() + static_cast<std::ptrdiff_t>(alias_size_ + 1U),
                       alias_.begin() + static_cast<std::ptrdiff_t>(alias_size_ + 2U));
    alias_[cursor_++] = static_cast<char>(codepoint);
    ++alias_size_;
    return {Action::redraw, Result::ok, prompt_peer_};
}

EventResult Controller::handle_targets(const std::uint32_t key) {
    // Backspace is editing-only and never leaves or changes the picker.
    if (key == CALC_KEY_BACKSPACE) return {};
    if (key == CALC_KEY_BACK) return {Action::leave, Result::ok, {}};
    if (key == CALC_KEY_UP && selected_row_ > 0U) {
        --selected_row_;
        return {Action::redraw, Result::ok, target_at(selected_row_)};
    }
    if (key == CALC_KEY_DOWN && selected_row_ + 1U < target_count_) {
        ++selected_row_;
        return {Action::redraw, Result::ok, target_at(selected_row_)};
    }
    if (key != CALC_KEY_CONFIRM || target_count_ == 0U) return {};
    return {Action::target_selected, Result::ok, target_at(selected_row_)};
}

EventResult Controller::handle_alias_question(const std::uint32_t key) {
    if (key == CALC_KEY_BACKSPACE) return {};
    if (key == CALC_KEY_BACK) {
        const PeerHandle peer = prompt_peer_;
        const Result result = model_.dismiss_alias_prompt(peer);
        if (result == Result::ok) return_to_targets();
        return {Action::redraw, result, peer};
    }
    if ((key == CALC_KEY_LEFT || key == CALC_KEY_UP) && selected_row_ > 0U) {
        selected_row_ = 0U;
        return {Action::redraw, Result::ok, prompt_peer_};
    }
    if ((key == CALC_KEY_RIGHT || key == CALC_KEY_DOWN) && selected_row_ == 0U) {
        selected_row_ = 1U;
        return {Action::redraw, Result::ok, prompt_peer_};
    }
    if (key != CALC_KEY_CONFIRM) return {};
    if (selected_row_ == 0U) {
        page_ = Page::alias_edit;
        selected_row_ = 0U;
        cursor_ = 0U;
        alias_size_ = 0U;
        alias_.fill('\0');
        return {Action::redraw, Result::ok, prompt_peer_};
    }
    const PeerHandle peer = prompt_peer_;
    const Result result = model_.dismiss_alias_prompt(peer);
    if (result == Result::ok) return_to_targets();
    return {Action::redraw, result, peer};
}

EventResult Controller::handle_alias_edit(const std::uint32_t key) {
    if (key == CALC_KEY_BACK) {
        const PeerHandle peer = prompt_peer_;
        if (renaming_) {
            return_to_targets();
            return {Action::redraw, Result::ok, peer};
        }
        const Result result = model_.dismiss_alias_prompt(peer);
        if (result == Result::ok) return_to_targets();
        return {Action::redraw, result, peer};
    }
    cursor_ = std::min(cursor_, alias_size_);
    if (key == CALC_KEY_LEFT && cursor_ > 0U) {
        --cursor_;
        return {Action::redraw, Result::ok, prompt_peer_};
    }
    if (key == CALC_KEY_RIGHT && cursor_ < alias_size_) {
        ++cursor_;
        return {Action::redraw, Result::ok, prompt_peer_};
    }
    if (key == CALC_KEY_BACKSPACE) {
        if (cursor_ == 0U) return {};
        std::move(alias_.begin() + static_cast<std::ptrdiff_t>(cursor_),
                  alias_.begin() + static_cast<std::ptrdiff_t>(alias_size_ + 1U),
                  alias_.begin() + static_cast<std::ptrdiff_t>(cursor_ - 1U));
        --cursor_;
        --alias_size_;
        return {Action::redraw, Result::ok, prompt_peer_};
    }
    if (key != CALC_KEY_CONFIRM) return {};
    if (alias_size_ == 0U && !renaming_)
        return {Action::redraw, Result::invalid_name, prompt_peer_};
    const PeerHandle peer = prompt_peer_;
    const Result result = model_.set_peer_alias(
        peer, std::string_view(alias_.data(), alias_size_));
    if (result == Result::ok) {
        return_to_targets();
        return {Action::alias_saved, result, peer};
    }
    return {Action::redraw, result, peer};
}

}  // namespace calc::bluetooth::ui
