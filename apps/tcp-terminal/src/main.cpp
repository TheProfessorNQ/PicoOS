#include "terminal_model.hpp"
#include "../../common/text_line.hpp"

#include <calc/cpp.hpp>
#include <calc/ui.hpp>
#include <calc/versioned_settings.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace {

using picoos::tcp_terminal::Configuration;
using picoos::tcp_terminal::Direction;
using picoos::tcp_terminal::LineEnding;
using picoos::tcp_terminal::Transcript;

constexpr CalcColor background = CALC_COLOR_RGB(7, 13, 24);
constexpr CalcColor panel = CALC_COLOR_RGB(17, 31, 49);
constexpr CalcColor panel_alt = CALC_COLOR_RGB(23, 43, 64);
constexpr CalcColor border = CALC_COLOR_RGB(65, 93, 119);
constexpr CalcColor text = CALC_COLOR_RGB(235, 244, 248);
constexpr CalcColor muted = CALC_COLOR_RGB(145, 166, 185);
constexpr CalcColor cyan = CALC_COLOR_RGB(34, 211, 238);
constexpr CalcColor green = CALC_COLOR_RGB(74, 222, 128);
constexpr CalcColor amber = CALC_COLOR_RGB(251, 191, 36);
constexpr CalcColor red = CALC_COLOR_RGB(248, 113, 113);

constexpr calc::ui::Style control_style{
    text, panel_alt, border, cyan, muted, panel, amber, 1U, 4U};
constexpr std::uint16_t settings_schema = 2U;
constexpr std::array<std::string_view, 3U> line_endings{"CRLF", "CR", "LF"};
volatile std::uint32_t initialized_data_anchor{0x54435054U};

class TcpTerminalApp final {
public:
    TcpTerminalApp(const CalcApi* api, const CalcLaunchInfo* launch)
        : api_(api), launch_(launch), canvas_(api == nullptr ? nullptr : api->display),
          tcp_(api), settings_(api == nullptr ? nullptr : api->files, "terminal.bin") {}

    CalcResult run() {
        constexpr CalcCapability required = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                            CALC_CAPABILITY_INPUT | CALC_CAPABILITY_FILES;
        if (!calc::sdk::compatible(api_, required, 16U) || launch_ == nullptr ||
            launch_->struct_size < sizeof(CalcLaunchInfo) || api_->input == nullptr ||
            api_->input->poll_event == nullptr || !canvas_.valid() ||
            initialized_data_anchor < 0x54435054U) {
            return CALC_ERROR_INCOMPATIBLE_ABI;
        }
        initialized_data_anchor = initialized_data_anchor + 1U;
        transcript_.clear();
        painted_lines_.fill({});
        main_form_.add(input_);
        main_form_.add(setup_button_);
        main_form_.add(connect_button_);
        main_form_.add(clear_button_);
        main_form_.add(endpoint_label_); main_form_.add(link_label_);
        main_form_.add(ending_label_); main_form_.add(peer_label_); main_form_.add(status_label_);
        connect_button_.set_enabled(tcp_.valid());
        ending_.set_items(line_endings);
        setup_form_.add(ip_);
        setup_form_.add(port_);
        setup_form_.add(ending_);
        setup_form_.add(save_button_);
        setup_form_.add(cancel_button_);
        setup_form_.add(error_label_);
        load_configuration();
        transcript_.system(tcp_.valid() ? "TCP SERVICE READY" : "TCP SERVICE UNAVAILABLE");

        if ((launch_->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) {
            constexpr std::array<std::uint8_t, 6U> sent{'S', 'R', '\r', '\n', 'O', 'K'};
            constexpr std::array<std::uint8_t, 4U> received{'O', 'K', '\r', '\n'};
            transcript_.feed(Direction::transmit, sent);
            transcript_.feed(Direction::receive, received);
            return draw_main();
        }

        bool redraw = true;
        for (;;) {
            if (service_stream() && !in_setup_) redraw = true;
            CalcInputEvent event{};
            event.struct_size = sizeof(event);
            const CalcResult input_result = api_->input->poll_event(api_->input->context, &event);
            if (input_result == CALC_ERROR_EXIT_REQUESTED) return finish(CALC_OK);
            if (input_result != CALC_OK && input_result != CALC_ERROR_WOULD_BLOCK)
                return finish(input_result);
            if (input_result == CALC_OK) {
                if (in_setup_) handle_setup_event(event, redraw);
                else if (handle_main_event(event, redraw)) return finish(CALC_OK);
            }
            if (redraw) {
                const CalcResult result = in_setup_ ? draw_setup() : draw_main();
                if (result == CALC_ERROR_EXIT_REQUESTED) return finish(CALC_OK);
                if (result != CALC_OK) return finish(result);
                redraw = false;
            }
            api_->core->sleep_milliseconds(api_->core->context, 10U);
        }
    }

private:
    enum class LinkState : std::uint8_t { disconnected, connecting, connected, draining, failed };
    enum ControlId : std::uint16_t {
        send_id = 1U, setup_id, connect_id, clear_id,
        ip_id, port_id, ending_id, save_id, cancel_id
    };

    bool peer_changed() const {
        return handle_ != CALC_INVALID_TCP_STREAM_HANDLE &&
               (active_peer_.host != configuration_.host ||
                active_peer_.port != configuration_.port);
    }

    void load_configuration() {
        const auto loaded = settings_.load();
        if (loaded.state == calc::sdk::SettingsLoadState::loaded &&
            loaded.schema == settings_schema &&
            picoos::tcp_terminal::decode_configuration(loaded.payload, configuration_)) {
            return;
        }
        if (loaded.state != calc::sdk::SettingsLoadState::missing) {
            status_message_ = "CHECK SETUP - USING DEFAULTS";
            status_color_ = amber;
        }
    }

    CalcResult finish(const CalcResult result) {
        disconnect(false);
        return result;
    }

    std::string_view link_text() const {
        if (!tcp_.valid()) return "UNAVAILABLE";
        switch (link_state_) {
            case LinkState::disconnected: return "DISCONNECTED";
            case LinkState::connecting: return "CONNECTING...";
            case LinkState::connected: return "CONNECTED";
            case LinkState::draining: return "PEER CLOSED";
            case LinkState::failed: return "CONNECTION FAILED";
        }
        return "DISCONNECTED";
    }

    CalcColor link_color() const {
        if (!tcp_.valid() || link_state_ == LinkState::failed) return red;
        if (link_state_ == LinkState::connected) return green;
        if (link_state_ == LinkState::connecting || link_state_ == LinkState::draining)
            return amber;
        return muted;
    }

    void endpoint_text(const Configuration& peer, char* output,
                       const std::size_t capacity) const {
        const std::size_t ip_length = std::min(std::string_view(peer.host.data()).size(),capacity-1);
        std::copy_n(peer.host.begin(),ip_length,output);output[ip_length]=0;
        if (ip_length == 0U || ip_length + 2U >= capacity) return;
        std::size_t size = ip_length;
        output[size++] = ':';
        std::array<char, 6U> port{};
        const std::size_t port_length = picoos::tcp_terminal::format_uint(
            peer.port, port.data(), port.size());
        for (std::size_t index = 0U; index < port_length && size + 1U < capacity; ++index)
            output[size++] = port[index];
        output[size] = '\0';
    }

    CalcResult draw_main() {
        const bool full = !painted_ || painted_setup_;
        if(full) {
            canvas_.clear(background);
            canvas_.rectangle(0, 0, 320U, 27U, panel_alt);
            canvas_.text(8, 5, "TCP TERMINAL", text);
            canvas_.rectangle(6, 31, 308U, 190U, panel);
            canvas_.text(8, 226, "SEND  (ENTER)", muted);
            canvas_.text(263, 295, "F10 Exit", muted);
        }
        std::array<char, 70U> endpoint{};
        endpoint_text(handle_ == CALC_INVALID_TCP_STREAM_HANDLE
                          ? configuration_ : active_peer_,
                      endpoint.data(), endpoint.size());
        endpoint_label_.set_text(endpoint.data());
        link_label_.set_text(link_text()); link_label_.set_foreground(link_color());
        ending_label_.set_text(picoos::tcp_terminal::line_ending_name(configuration_.line_ending));
        peer_label_.set_text(peer_changed() ? "NEW PEER SAVED" : "");
        status_label_.set_text(status_message_); status_label_.set_foreground(status_color_);
        const std::size_t total = transcript_.line_count();
        constexpr std::size_t visible_lines = 18U;
        const std::size_t first = total > visible_lines ? total - visible_lines : 0U;
        // Paint newly exposed bottom rows first, replacing only differing text.
        for (std::size_t remaining=visible_lines; remaining!=0; --remaining) {
            const auto row=remaining-1U;
            const Transcript::Line empty{};
            const auto& line=first+row<total ? transcript_.line(first+row) : empty;
            auto& old=painted_lines_[row];
            std::size_t begin{};
            const auto extent=std::max(line.size,old.size);
            if(!full && old.direction==line.direction)
                while(begin<std::min(line.size,old.size) && line.text[begin]==old.text[begin]) ++begin;
            if(begin==extent) { old=line; continue; }
            const CalcColor color = line.direction == Direction::transmit ? cyan
                : line.direction == Direction::receive ? green : muted;
            const auto x=10+static_cast<std::int32_t>(begin*6U), y=35+static_cast<std::int32_t>(row*10U);
            auto result=canvas_.rectangle(x,y,static_cast<std::uint32_t>((extent-begin)*6U),8U,panel);
            if(result==CALC_OK && begin<line.size)
                result=canvas_.text(x,y,{line.text.data()+begin,line.size-begin},color);
            if(result!=CALC_OK) return result;
            old=line;
        }
        const std::string_view caption=handle_ == CALC_INVALID_TCP_STREAM_HANDLE ? "F2 Connect" : "F2 Disconnect";
        if(connect_button_.text()!=caption) connect_button_.set_text(caption);
        const auto drawn = full ? main_form_.draw(canvas_) : main_form_.draw_updates(canvas_,background);
        if (drawn != CALC_OK) return drawn;
        painted_=true; painted_setup_=false;
        return canvas_.present();
    }

    bool service_stream() {
        if (handle_ == CALC_INVALID_TCP_STREAM_HANDLE) return false;
        bool redraw = false;
        CalcTcpStreamStatus status{};
        if (tcp_.status(handle_, status) != CALC_OK) {
            end_stream("STREAM STATUS ERROR", true);
            return true;
        }
        if (status.state == CALC_TCP_STREAM_CONNECTING) return false;
        if (status.state == CALC_TCP_STREAM_CONNECTED &&
            link_state_ != LinkState::connected) {
            link_state_ = LinkState::connected;
            transcript_.system("CONNECTED");
            status_message_ = "READY TO SEND";
            status_color_ = green;
            redraw = true;
        }
        if (status.state == CALC_TCP_STREAM_PEER_CLOSED &&
            link_state_ != LinkState::draining) {
            link_state_ = LinkState::draining;
            redraw = true;
        }

        if (status.state == CALC_TCP_STREAM_CONNECTED && pending_offset_ < pending_size_) {
            std::size_t written{};
            const auto remaining = std::span<const std::uint8_t>(
                pending_.data() + pending_offset_, pending_size_ - pending_offset_);
            const CalcResult write_result = tcp_.write(handle_, remaining, written);
            if (write_result == CALC_OK && written != 0U) {
                transcript_.feed(Direction::transmit,
                                 std::span<const std::uint8_t>(remaining.data(), written));
                pending_offset_ += written;
                if (pending_offset_ == pending_size_) {
                    pending_size_ = pending_offset_ = 0U;
                    status_message_ = "SENT";
                    status_color_ = cyan;
                }
                redraw = true;
            } else if (write_result != CALC_OK && write_result != CALC_ERROR_WOULD_BLOCK) {
                transcript_.system("SEND FAILED");
                status_message_ = "SEND FAILED";
                status_color_ = red;
                pending_size_ = pending_offset_ = 0U;
                redraw = true;
            }
        }

        for (std::size_t attempt = 0U; attempt < 4U; ++attempt) {
            std::size_t received{};
            const CalcResult read_result = tcp_.read(handle_, receive_buffer_, received);
            if (read_result == CALC_OK && received != 0U) {
                transcript_.feed(Direction::receive,
                                 std::span<const std::uint8_t>(receive_buffer_.data(), received));
                status_message_ = "RECEIVED";
                status_color_ = green;
                redraw = true;
                continue;
            }
            if (status.state == CALC_TCP_STREAM_PEER_CLOSED) {
                end_stream("PEER CLOSED CONNECTION", false);
                return true;
            }
            if (status.state == CALC_TCP_STREAM_FAILED) {
                end_stream(status.result == CALC_ERROR_TIMEOUT ? "CONNECT TIMEOUT" :
                           link_state_ == LinkState::connecting ? "CONNECT FAILED" :
                           "CONNECTION LOST", true);
                return true;
            }
            if (read_result == CALC_OK || read_result == CALC_ERROR_WOULD_BLOCK) break;

            // A read can observe EOF or failure after the preceding status call.
            // Let the next iteration drain a newly terminal stream.
            if (tcp_.status(handle_, status) != CALC_OK ||
                status.state == CALC_TCP_STREAM_CONNECTED) {
                end_stream("RECEIVE FAILED", true);
                return true;
            }
            break;
        }
        return redraw;
    }

    void end_stream(const std::string_view message, const bool failed) {
        transcript_.system(message);
        disconnect(false);
        if (failed) link_state_ = LinkState::failed;
        status_message_ = failed ? "F2 TO RETRY" : "DISCONNECTED BY PEER";
        status_color_ = failed ? red : amber;
    }

    bool handle_main_event(const CalcInputEvent& event, bool& redraw) {
        if (event.type == CALC_INPUT_EVENT_KEY_DOWN) {
            if (event.key == CALC_KEY_MENU || event.key == CALC_KEY_FUNCTION_2 ||
                event.key == CALC_KEY_FUNCTION_3) {
                if (event.key == CALC_KEY_MENU) open_setup();
                else if (event.key == CALC_KEY_FUNCTION_2) toggle_connection();
                else clear_transcript();
                redraw = true;
                return false;
            }
        }
        if (event.type == CALC_INPUT_EVENT_TEXT &&
            (event.codepoint < 0x20U || event.codepoint > 0x7eU)) return false;
        const auto action = main_form_.handle(event);
        redraw |= action.action != calc::ui::Action::ignored;
        if (action.action == calc::ui::Action::cancelled) return true;
        if (action.action == calc::ui::Action::activated) {
            switch (action.control_id) {
                case send_id: queue_send(); break;
                case setup_id: open_setup(); break;
                case connect_id: toggle_connection(); break;
                case clear_id: clear_transcript(); break;
                default: break;
            }
        }
        return false;
    }

    void clear_transcript() {
        transcript_.clear();
        transcript_.system("TRANSCRIPT CLEARED");
    }

    void queue_send() {
        static_cast<void>(main_form_.focus(send_id));
        status_color_ = amber;
        if (link_state_ != LinkState::connected) {
            status_message_ = tcp_.valid() ? "CONNECT BEFORE SENDING" : "TCP SERVICE UNAVAILABLE";
        } else if (pending_size_ != 0U) {
            status_message_ = "SEND BUFFER BUSY";
        } else if (!picoos::tcp_terminal::frame_text(
                       input_.text(), configuration_.line_ending, pending_, pending_size_)) {
            status_message_ = "ENTER TEXT TO SEND";
        } else {
            input_.clear();
            pending_offset_ = 0U;
            status_message_ = "SENDING...";
            status_color_ = cyan;
        }
    }

    void toggle_connection() {
        if (!tcp_.valid()) {
            status_message_ = "TCP SERVICE UNAVAILABLE";
            status_color_ = red;
            return;
        }
        if (handle_ != CALC_INVALID_TCP_STREAM_HANDLE) {
            disconnect(true);
            return;
        }
        CalcTcpStreamOpenRequest request{};
        request.struct_size = sizeof(request);
        std::array<std::uint8_t,4> address{};
        const bool numeric=picoos::tcp_terminal::parse_ipv4(configuration_.host.data(),address);
        std::copy(address.begin(),address.end(),request.ipv4_address);
        request.port = configuration_.port;
        // The same deadline includes Ethernet fallback, Wi-Fi association/DHCP
        // after radio idle, and (for names) DNS. Keep polling/cancel available.
        request.timeout_milliseconds = 30'000U;
        const CalcResult result = numeric ? tcp_.open(request, handle_) :
            tcp_.open_hostname(configuration_.host.data(),request.port,request.timeout_milliseconds,handle_);
        if (result == CALC_OK) {
            active_peer_ = configuration_;
            link_state_ = LinkState::connecting;
            transcript_.system("CONNECTING");
            status_message_ = "CONNECTING...";
            status_color_ = amber;
        } else {
            end_stream(result == CALC_ERROR_INVALID_STATE
                           ? "NETWORK NOT READY" : "CONNECT REQUEST FAILED", true);
        }
    }

    void disconnect(const bool announce) {
        if (handle_ != CALC_INVALID_TCP_STREAM_HANDLE)
            static_cast<void>(tcp_.close(handle_));
        handle_ = CALC_INVALID_TCP_STREAM_HANDLE;
        pending_size_ = pending_offset_ = 0U;
        link_state_ = LinkState::disconnected;
        if (announce) {
            transcript_.system("DISCONNECTED");
            status_message_ = "DISCONNECTED";
            status_color_ = muted;
        }
    }

    void open_setup() {
        
        std::array<char, 6U> port_text{};
        
        picoos::tcp_terminal::format_uint(configuration_.port,
                                          port_text.data(), port_text.size());
        static_cast<void>(ip_.assign(configuration_.host.data()));
        static_cast<void>(port_.assign(port_text.data()));
        ending_.set_selected(static_cast<std::size_t>(configuration_.line_ending));
        static_cast<void>(setup_form_.focus(ip_id));
        replace_ip_ = replace_port_ = true;
        setup_error_ = {};
        in_setup_ = true;
    }

    CalcResult draw_setup() {
        const bool full=!painted_ || !painted_setup_;
        if(full) {
        canvas_.clear(background);
        canvas_.rectangle(0, 0, 320U, 27U, panel_alt);
        canvas_.text(8, 10, "TCP SETUP", text);
        canvas_.text(12, 43, "DEVICE HOST OR IPv4", muted);
        canvas_.text(12, 95, "TCP PORT", muted);
        canvas_.text(12, 147, "SEND LINE ENDING", muted);
        canvas_.text(12, 267, "TAB MOVES    F1 SAVES    ESC CANCELS", muted);
        canvas_.text(12, 285, "SAVE KEEPS THE CURRENT CONNECTION", muted);
        }
        error_label_.set_text(setup_error_);
        const auto drawn = full ? setup_form_.draw(canvas_) : setup_form_.draw_updates(canvas_,background);
        painted_=true; painted_setup_=true;
        return drawn == CALC_OK ? canvas_.present() : drawn;
    }

    void close_setup() {
        // Moving focus also closes a dropdown when F1 saves from inside it.
        static_cast<void>(setup_form_.focus(ip_id));
        static_cast<void>(main_form_.focus(send_id));
        in_setup_ = false;
    }

    void handle_setup_event(const CalcInputEvent& event, bool& redraw) {
        if (event.type == CALC_INPUT_EVENT_KEY_DOWN && event.key == CALC_KEY_MENU) {
            save_setup();
            redraw = true;
            return;
        }

        const auto focused = setup_form_.focused_id();
        if (focused == ip_id || focused == port_id) {
            auto& replace = focused == ip_id ? replace_ip_ : replace_port_;
            if (calc::ui::selection_shortcut(event)) {
                replace = false;
            } else if (calc::ui::typed_text(event)) {
                const bool digit = event.codepoint >= '0' && event.codepoint <= '9';
                if (focused == port_id && !digit) return;
                if (replace) {
                    if (focused == ip_id) ip_.clear();
                    else port_.clear();
                    replace = false;
                }
            } else if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                       (event.key == CALC_KEY_LEFT || event.key == CALC_KEY_RIGHT ||
                        event.key == CALC_KEY_BACKSPACE || event.key == CALC_KEY_DELETE ||
                        event.key == CALC_KEY_HOME || event.key == CALC_KEY_END)) {
                replace = false;
            }
        }

        const auto action = setup_form_.handle(event);
        redraw = action.action != calc::ui::Action::ignored;
        if (action.action == calc::ui::Action::cancelled ||
            (action.action == calc::ui::Action::activated && action.control_id == cancel_id)) {
            close_setup();
        } else if (action.action == calc::ui::Action::activated && action.control_id == save_id) {
            save_setup();
        }
    }

    void save_setup() {
        Configuration candidate{};
        if (!calc::network::assign_host(candidate.host,ip_.text())) {
            setup_error_ = "ENTER A HOST NAME OR IPv4";
            static_cast<void>(setup_form_.focus(ip_id));
            return;
        }
        if (!picoos::tcp_terminal::parse_port(port_.text(), candidate.port)) {
            setup_error_ = "PORT MUST BE 1-65535";
            static_cast<void>(setup_form_.focus(port_id));
            return;
        }
        candidate.line_ending = static_cast<LineEnding>(ending_.selected_index());
        const auto encoded = picoos::tcp_terminal::encode_configuration(candidate);
        if (settings_.save(settings_schema, encoded) != CALC_OK) {
            setup_error_ = "SETTINGS SAVE FAILED";
            return;
        }

        configuration_ = candidate;
        status_message_ = peer_changed() ? "SAVED - RECONNECT TO USE NEW PEER" : "SETUP SAVED";
        status_color_ = green;
        close_setup();
    }

    const CalcApi* api_{};
    const CalcLaunchInfo* launch_{};
    calc::sdk::Canvas canvas_;
    calc::sdk::TcpStream tcp_;
    calc::sdk::VersionedSettings<68U> settings_;
    Configuration configuration_{};
    Configuration active_peer_{};
    static Transcript transcript_;
    calc::ui::TextBox<240U> input_{send_id, {6, 238, 308U, 27U}, "", control_style};
    calc::ui::Button setup_button_{setup_id, {6, 284, 74U, 28U}, "F1 Setup", control_style};
    calc::ui::Button connect_button_{connect_id, {85, 284, 111U, 28U}, "F2 Connect", control_style};
    calc::ui::Button clear_button_{clear_id, {201, 284, 57U, 28U}, "F3 Clear", control_style};
    picoos::terminal_ui::TextLine<> endpoint_label_{20,{142,5,174,8},muted,panel_alt};
    picoos::terminal_ui::TextLine<> link_label_{21,{8,17,144,8},muted,panel_alt};
    picoos::terminal_ui::TextLine<> ending_label_{22,{154,17,54,8},amber,panel_alt};
    picoos::terminal_ui::TextLine<> peer_label_{23,{210,17,108,8},amber,panel_alt};
    picoos::terminal_ui::TextLine<> status_label_{24,{8,270,304,8},muted,background};
    calc::ui::Form<9U> main_form_;
    calc::ui::TextBox<63U> ip_{ip_id, {10, 55, 300U, 28U}, "", control_style};
    calc::ui::TextBox<5U> port_{port_id, {10, 107, 145U, 28U}, "", control_style};
    calc::ui::ComboBox ending_{ending_id, {10, 159, 145U, 28U}, control_style};
    calc::ui::Button save_button_{save_id, {10, 201, 145U, 30U}, "Save", control_style};
    calc::ui::Button cancel_button_{cancel_id, {165, 201, 145U, 30U}, "Cancel", control_style};
    picoos::terminal_ui::TextLine<> error_label_{25,{12,243,296,8},red,background};
    calc::ui::Form<6U> setup_form_;
    static std::array<Transcript::Line,18> painted_lines_;
    bool painted_{},painted_setup_{};
    CalcTcpStreamHandle handle_{};
    LinkState link_state_{LinkState::disconnected};
    std::array<std::uint8_t, 256U> pending_{};
    std::size_t pending_size_{};
    std::size_t pending_offset_{};
    std::array<std::uint8_t, 256U> receive_buffer_{};
    bool in_setup_{};
    bool replace_ip_{};
    bool replace_port_{};
    std::string_view setup_error_{};
    std::string_view status_message_{};
    CalcColor status_color_{muted};
};

// One foreground instance. Keep retained transcript state in the app arena,
// rather than consuming the call stack; reset it on every host/device launch.
Transcript TcpTerminalApp::transcript_{};
std::array<Transcript::Line,18> TcpTerminalApp::painted_lines_{};

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(
    const CalcApi* api, const CalcLaunchInfo* launch_info) {
    TcpTerminalApp app(api, launch_info);
    return app.run();
}
