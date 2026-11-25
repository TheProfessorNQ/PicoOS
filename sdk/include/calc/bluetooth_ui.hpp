#ifndef CALC_BLUETOOTH_UI_HPP
#define CALC_BLUETOOTH_UI_HPP

#include <calc/bluetooth_model.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace calc::bluetooth::ui {

enum class Page : std::uint8_t {
    targets,
    alias_question,
    alias_edit,
};

enum class Action : std::uint8_t {
    ignored,
    redraw,
    target_selected,
    alias_saved,
    leave,
};

struct EventResult final {
    Action action{Action::ignored};
    Result result{Result::ok};
    PeerHandle peer{};
};

// Allocation-free, OS-owned navigation model for selecting exactly one saved
// host and for the post-bond alias prompt. Rendering and starting a profile
// session remain resident responsibilities; applications receive neither raw
// Bluetooth addresses nor bond material.
class Controller final {
public:
    explicit Controller(Model& model) : model_(model) {}

    void begin(Profile required_profile = Profile::none);
    [[nodiscard]] bool sync_pending_alias();
    [[nodiscard]] bool begin_rename();
    void refresh_saved() { refresh_targets(); }
    [[nodiscard]] EventResult handle_key(std::uint32_t key);
    [[nodiscard]] EventResult handle_text(std::uint32_t codepoint);

    [[nodiscard]] Page page() const { return page_; }
    [[nodiscard]] std::size_t selected_row() const { return selected_row_; }
    [[nodiscard]] std::size_t row_count() const { return target_count_; }
    [[nodiscard]] std::size_t saved_count() const { return model_.saved_count(); }
    [[nodiscard]] std::size_t cursor() const { return cursor_; }
    [[nodiscard]] std::string_view alias_text() const {
        return {alias_.data(), alias_size_};
    }
    [[nodiscard]] PeerHandle prompt_peer() const { return prompt_peer_; }
    [[nodiscard]] const SavedPeer* prompted_peer() const;
    [[nodiscard]] PeerHandle target_at(std::size_t row) const;
    [[nodiscard]] const SavedPeer* target_peer_at(std::size_t row) const;
    [[nodiscard]] const SavedPeer* selected_target() const;

private:
    void refresh_targets();
    void return_to_targets();
    [[nodiscard]] EventResult handle_targets(std::uint32_t key);
    [[nodiscard]] EventResult handle_alias_question(std::uint32_t key);
    [[nodiscard]] EventResult handle_alias_edit(std::uint32_t key);

    Model& model_;
    std::array<PeerHandle, maximum_saved_peers> targets_{};
    std::array<char, maximum_name_bytes + 1U> alias_{};
    std::size_t target_count_{};
    std::size_t selected_row_{};
    std::size_t cursor_{};
    std::size_t alias_size_{};
    PeerHandle prompt_peer_{};
    bool renaming_{};
    Profile required_profile_{Profile::none};
    Page page_{Page::targets};
};

}  // namespace calc::bluetooth::ui

#endif
