#include "session.hpp"
#include "terminal_painter.hpp"
#include "settings_vault.hpp"

#include <calc/ui.hpp>
#include <calc/versioned_settings.hpp>
#include <type_traits>
#include <calc/network_host.hpp>
#include "../../common/text_line.hpp"

namespace ssh_terminal {
namespace {

constexpr CalcColor ink = CALC_COLOR_RGB(217, 231, 242);
constexpr CalcColor muted = CALC_COLOR_RGB(150, 173, 190);
constexpr CalcColor teal = CALC_COLOR_RGB(91, 226, 204);
constexpr CalcColor amber = CALC_COLOR_RGB(255, 200, 109);
constexpr CalcColor dark = CALC_COLOR_RGB(10, 17, 28);
constexpr CalcColor panel = CALC_COLOR_RGB(18, 33, 48);
constexpr calc::ui::Style style{ink, panel, 0x45617a, teal, muted, dark, teal, 1, 5};
constexpr std::string_view b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
using Phase = Session::Phase;
using Host = std::array<char,64>;

struct Profile {
    Host host{};
    std::uint16_t port{22};
    std::array<char, 24> name{};
    std::array<char, 32> username{};
};
struct KnownHost {
    Host host{};
    std::uint16_t port{};
    Session::Fingerprint hash{};
};
struct SavedPassword {
    Session::Fingerprint fingerprint{};
    std::array<char, 96> bytes{};
    std::uint8_t size{};
    std::uint8_t present{};
};
constexpr std::size_t profile_count = 4, known_count = 8;
constexpr std::size_t profile_record_size = 1 + profile_count * (66 + 24 + 32) + known_count * (66 + 32);
constexpr std::size_t record_size = profile_record_size + profile_count * (32 + 96 + 2);
constexpr std::size_t sealed_record_size = record_size + vault::overhead;

bool same_login(const Profile& a, const Profile& b) {
    return a.host == b.host && a.port == b.port && a.username == b.username;
}

template<std::size_t N> std::string_view view(const std::array<char,N>& value) {
    return {value.data(), static_cast<std::size_t>(std::find(value.begin(), value.end(), '\0') - value.begin())};
}
bool valid_host(const Host& host) {
    Host normalized{};
    return host.back()==0 && calc::network::assign_host(normalized,view(host)) && normalized==host;
}
bool printable(std::string_view text) {
    return std::all_of(text.begin(), text.end(), [](const char c) { return c >= ' ' && c <= '~'; });
}
bool decimal(std::string_view text, unsigned max, unsigned& value) {
    value = 0;
    if (text.empty() || text.size() > 5) return false;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10U + static_cast<unsigned>(c - '0');
    }
    return value <= max;
}
void number(char*& output, unsigned value) {
    char reverse[5]{};
    unsigned count{};
    do { reverse[count++] = static_cast<char>('0' + value % 10U); value /= 10U; } while (value != 0);
    while (count != 0) *output++ = reverse[--count];
}
std::array<char,70> endpoint(const Profile& p,bool include_port) {
    std::array<char,70> result{};auto* out=result.data();
    const auto name=view(p.host);out=std::copy(name.begin(),name.end(),out);
    if(include_port){*out++=':';number(out,p.port);}return result;
}
std::array<char, 43> fingerprint(const Session::Fingerprint& hash) {
    std::array<char, 43> result{};
    unsigned bits{}, accumulator{}, position{};
    for (const auto byte : hash) {
        accumulator = (accumulator << 8) | byte; bits += 8;
        while (bits >= 6) { bits -= 6; result[position++] = b64[(accumulator >> bits) & 63U]; }
    }
    if (bits != 0) result[position] = b64[(accumulator << (6U - bits)) & 63U];
    return result;
}

enum Id : std::uint16_t { ip_id = 1, port_id, user_id, name_id, connect_id, save_id,
                          slot_id, trust_id, cancel_id, forget_id, remove_password_id,
                          manual_connect_id, remember_id, reset_id };
constexpr std::array<std::string_view, 4> slots{"Profile 1", "Profile 2", "Profile 3", "Profile 4"};
volatile unsigned data_anchor{1};

class App {
public:
    explicit App(const CalcApi& api)
        : api_(api), canvas_(api.display), session_(api), store_(api.files, "ssh-settings.bin") {}
    CalcResult run(bool preview) {
        editor_.add(ip_); editor_.add(port_); editor_.add(user_); editor_.add(name_);
        editor_.add(connect_); editor_.add(save_); editor_.add(slots_); editor_.add(forget_);
        editor_.add(remove_password_); editor_.add(manual_connect_);
        editor_.add(host_label_); editor_.add(port_label_); editor_.add(user_label_); editor_.add(name_label_);
        host_label_.set_text("Host / IPv4"); port_label_.set_text("Port");
        user_label_.set_text("Username"); name_label_.set_text("Profile name");
        trust_form_.add(reject_); trust_form_.add(trust_);
        recovery_form_.add(reset_);
        chrome_.add(subtitle_); chrome_.add(status_); chrome_.add(footer_); chrome_.add(saved_status_);
        load();
        show_profile();
        if (!session_.available()) {
            connect_.set_enabled(false);
            manual_connect_.set_enabled(false);
            message_ = "TCP or secure random is unavailable";
        }
        terminal_.reset();
        if (preview) return finish(paint());
        bool redraw = true;
        std::uint64_t last_frame{};
        while (true) {
            const auto before = session_.phase();
            redraw = session_.poll(terminal_) || redraw;
            const auto after = session_.phase();
            if (before != after) {
                message_ = session_.status();
                if (after == Phase::host_key) verify_host();
                if (before == Phase::auth) {
                    if (after == Phase::channel && remember_.checked()) save_authenticated_password();
                    const bool rejected_saved = after == Phase::password && using_saved_;
                    clear_password();
                    if (rejected_saved) message_ = "Saved password rejected. Type the new one.";
                }
                if (after == Phase::live) show_terminal_ = true;
                if (after == Phase::idle) clear_password();
            }
            for (unsigned i = 0; i < 12; ++i) {
                CalcInputEvent event{};
                event.struct_size = sizeof(event);
                const auto result = api_.input->poll_event(api_.input->context, &event);
                if (result == CALC_ERROR_EXIT_REQUESTED) return finish(CALC_OK);
                if (result == CALC_ERROR_WOULD_BLOCK) break;
                if (result != CALC_OK) return finish(result);
                if (!handle(event, redraw)) return finish(CALC_OK);
            }
            const auto now = api_.core->monotonic_microseconds(api_.core->context);
            if (redraw && (session_.phase() != Phase::live || now - last_frame >= 33000U)) {
                const auto result = paint();
                if (result == CALC_ERROR_EXIT_REQUESTED) return finish(CALC_OK);
                if (result != CALC_OK) return finish(result);
                redraw = false;
                last_frame = now;
            }
            api_.core->sleep_milliseconds(api_.core->context, 5);
        }
    }

private:
    CalcResult finish(CalcResult result) {
        clear_password();
        wipe(passwords_);
        session_.close();
        return result;
    }
    void clear_password() {
        wipe(password_);
        password_bytes_ = 0;
        remember_.set_checked(false);
        remember_.set_focused(false);
        using_saved_ = false;
    }

    template<class A, class B> static void transfer(A& record, B& profiles, auto& hosts, auto& slot) {
        std::size_t n{};
        auto one = [&](auto& field) {
            if constexpr (std::is_const_v<typename A::element_type>)
                field = static_cast<std::remove_reference_t<decltype(field)>>(record[n++]);
            else record[n++] = static_cast<std::uint8_t>(field);
        };
        auto peer = [&](auto& p) {
            for (auto& b : p.host) one(b);
            if constexpr (std::is_const_v<typename A::element_type>) {
                p.port = static_cast<std::uint16_t>(record[n] | (static_cast<unsigned>(record[n+1]) << 8));
                n += 2;
            } else {
                record[n++] = static_cast<std::uint8_t>(p.port);
                record[n++] = static_cast<std::uint8_t>(p.port >> 8);
            }
        };
        one(slot);
        for (auto& p : profiles) {
            peer(p);
            for (auto& c : p.name) one(c);
            for (auto& c : p.username) one(c);
        }
        for (auto& host : hosts) {
            peer(host);
            for (auto& b : host.hash) one(b);
        }
    }
    template<class Bytes, class Entry>
    static void transfer_password(Bytes record, Entry& entry) {
        std::size_t offset{};
        const auto field = [&](auto& value) {
            if constexpr (std::is_const_v<typename Bytes::element_type>)
                value = static_cast<std::remove_reference_t<decltype(value)>>(record[offset++]);
            else
                record[offset++] = static_cast<std::uint8_t>(value);
        };
        field(entry.present);
        field(entry.size);
        for (auto& byte : entry.fingerprint) field(byte);
        for (auto& byte : entry.bytes) field(byte);
    }
    static constexpr std::size_t password_record_size = (record_size - profile_record_size) / profile_count;
    static std::size_t password_offset(std::size_t index) {
        return profile_record_size + index * password_record_size;
    }
    bool decode(std::span<const std::uint8_t> record) {
        transfer(record, profiles_, hosts_, slot_);
        if (slot_ >= profile_count) return false;
        for (const auto& profile : profiles_)
            if (profile.port == 0 || !printable(view(profile.name)) ||
                !printable(view(profile.username)) ||
                (!view(profile.host).empty() && !valid_host(profile.host))) return false;
        for (std::size_t i = 0; i < hosts_.size(); ++i) {
            if (hosts_[i].port == 0) continue;
            if (!valid_host(hosts_[i].host)) return false;
            for (std::size_t j = 0; j < i; ++j)
                if (hosts_[i].port == hosts_[j].port && hosts_[i].host == hosts_[j].host)
                    return false;
        }
        if (record.size() == record_size) {
            for (std::size_t index = 0; index < profile_count; ++index) {
                auto& password = passwords_[index];
                transfer_password(record.subspan(password_offset(index), password_record_size), password);
                if (password.present != 1 || password.size > password.bytes.size() ||
                    profiles_[index].host == Host{} || view(profiles_[index].username).empty())
                    wipe(password);
            }
        }
        return true;
    }
    void load() {
        const auto loaded = store_.load();
        if (loaded.state == calc::sdk::SettingsLoadState::missing) return;
        bool valid = false;
        if (loaded.state == calc::sdk::SettingsLoadState::loaded && loaded.schema == vault::schema) {
            std::array<std::uint8_t, record_size> plain{};
            valid = vault::open(loaded.payload, plain) && decode(plain);
            wipe(plain);
        }
        store_.clear_buffer();
        if (valid) return;
        profiles_ = {}; hosts_ = {}; wipe(passwords_); slot_ = 0; storage_ok_ = false;
        storage_reason_ = loaded.state == calc::sdk::SettingsLoadState::loaded && loaded.schema != vault::schema ?
            "Saved settings use an older/different format." :
            loaded.state == calc::sdk::SettingsLoadState::service_error ?
            "Could not read saved settings from SD." :
            "Saved settings failed integrity checks.";
        message_ = "Connection blocked to protect saved trust";
        reset_.set_enabled(loaded.state != calc::sdk::SettingsLoadState::service_error && api_.files->rename);
        connect_.set_enabled(false); manual_connect_.set_enabled(false);
        save_.set_enabled(false); forget_.set_enabled(false);
    }
    void reset_storage() {
        // Move the original intact; never overwrite an earlier recovery copy.
        calc::sdk::Files files(api_.files);
        std::array<char, 25> backup{};
        constexpr std::string_view base = "ssh-settings.saved-0.bin";
        std::copy(base.begin(), base.end(), backup.begin());
        for (char digit = '0'; digit <= '9'; ++digit) {
            backup[19] = digit;
            CalcFileInfo info{};
            const auto result = files.stat({backup.data(), base.size()}, info);
            if (result == CALC_OK) continue;
            if (result != CALC_ERROR_NOT_FOUND) { message_ = "Cannot check backup; original unchanged"; return; }
            constexpr std::string_view original = "ssh-settings.bin";
            if (api_.files->rename(api_.files->context, original.data(), original.size(),
                                   backup.data(), base.size()) != CALC_OK) {
                message_ = "Archive failed; connection remains blocked"; return;
            }
            profiles_ = {}; hosts_ = {}; wipe(passwords_); slot_ = 0;
            storage_ok_ = true;
            connect_.set_enabled(session_.available()); manual_connect_.set_enabled(session_.available());
            save_.set_enabled(true); forget_.set_enabled(true);
            show_profile(); editor_.focus(ip_id);
            message_ = "Original archived. Enter profile; verify host key.";
            return;
        }
        message_ = "Backup slots full; original unchanged";
    }
    bool save_settings(const SavedPassword* replacement = nullptr) {
        if (!storage_ok_) return false;
        std::array<std::uint8_t, record_size> bytes{};
        auto record = std::span<std::uint8_t>(bytes);
        transfer(record, profiles_, hosts_, slot_);
        for (std::size_t index = 0; index < profile_count; ++index) {
            const auto& password = index == slot_ && replacement != nullptr ?
                *replacement : passwords_[index];
            transfer_password(record.subspan(password_offset(index), password_record_size), password);
        }
        std::array<std::uint8_t, sealed_record_size> sealed{};
        const bool encrypted = vault::seal(calc::sdk::SecureRandom(&api_), bytes, sealed);
        wipe(bytes);
        return encrypted && store_.save(vault::schema, sealed) == CALC_OK;
    }
    bool save_profile(const Profile& profile, const SavedPassword& password) {
        const auto previous = profiles_[slot_];
        profiles_[slot_] = profile;
        if (!save_settings(&password)) {
            profiles_[slot_] = previous;
            return false;
        }
        if (&password != &passwords_[slot_]) {
            wipe(passwords_[slot_]);
            passwords_[slot_] = password;
        }
        refresh_slots();
        return true;
    }
    void save_authenticated_password() {
        SavedPassword password{};
        password.present = 1;
        password.size = static_cast<std::uint8_t>(password_bytes_);
        password.fingerprint = session_.fingerprint();
        std::copy_n(password_.begin(), password_bytes_, password.bytes.begin());
        password_save_status_ = save_profile(active_, password) ?
            "Profile and password saved" : "Could not save profile and password";
        wipe(password);
    }
    void refresh_slots() {
        for (std::size_t i = 0; i < slot_labels_.size(); ++i) {
            const auto name = view(profiles_[i].name);
            slot_labels_[i] = name.empty() ? slots[i] : name;
        }
        slots_.set_items(slot_labels_);
        slots_.set_selected(slot_);
        remove_password_.set_enabled(passwords_[slot_].present != 0);
    }
    void show_profile() {
        const auto& p = profiles_[slot_];
        if (p.host == Host{}) ip_.clear(); else (void)ip_.assign(view(endpoint(p, false)));
        char port[6]{};
        auto* out = port;
        number(out, p.port);
        (void)port_.assign({port, static_cast<std::size_t>(out - port)});
        (void)user_.assign(view(p.username));
        (void)name_.assign(view(p.name));
        refresh_slots();
        editor_.focus(ip_id);
    }
    bool read_profile(Profile& p) {
        unsigned port{};
        if (!calc::network::assign_host(p.host,ip_.text())) { message_ = "Enter a host name or IPv4"; editor_.focus(ip_id); return false; }
        if (!decimal(port_.text(), 65535, port) || port == 0) { message_ = "Port must be 1 to 65535"; editor_.focus(port_id); return false; }
        if (user_.empty() || !printable(user_.text())) { message_ = "Enter an ASCII username"; editor_.focus(user_id); return false; }
        if (!printable(name_.text())) { message_ = "Use ASCII in the profile name"; editor_.focus(name_id); return false; }
        p.port = static_cast<std::uint16_t>(port);
        std::copy(user_.text().begin(), user_.text().end(), p.username.begin());
        std::copy(name_.text().begin(), name_.text().end(), p.name.begin());
        return true;
    }
    KnownHost* find_host(const Profile& p) {
        for (auto& h : hosts_) if (h.port == p.port && h.host == p.host) return &h;
        return nullptr;
    }
    void host_verified() {
        session_.trust();
        const auto& password = passwords_[slot_];
        if (!manual_sign_in_ && password.present != 0 &&
            same_login(active_, profiles_[slot_]) && password.fingerprint == session_.fingerprint()) {
            session_.submit({password.bytes.data(), password.size});
            using_saved_ = true;
        }
        message_ = session_.status();
    }
    void verify_host() {
        if (const auto* known = find_host(active_); known != nullptr) {
            if (known->hash == session_.fingerprint()) {
                host_verified();
            } else {
                session_.close();
                message_ = "HOST KEY CHANGED - connection blocked";
            }
        } else trust_form_.focus(cancel_id);
    }
    void accept_host() {
        for (auto& h : hosts_) {
            if (h.port != 0) continue;
            h = {active_.host, active_.port, session_.fingerprint()};
            if (save_settings()) {
                session_.trust();
                message_ = session_.status();
            } else { h = {}; message_ = "Could not save host key"; }
            return;
        }
        message_ = "Trusted host list full; forget an old host";
    }
    void connect(bool manual = false) {
        if (!storage_ok_ || !session_.available()) return;
        Profile p{};
        if (!read_profile(p)) return;
        clear_password();
        pending_removal_ = 0;
        manual_sign_in_ = manual;
        password_save_status_ = {};
        active_ = p;
        session_.connect(p.host.data(), p.port, view(p.username));
        message_ = session_.status();
        show_terminal_ = false;
    }
    bool handle(const CalcInputEvent& event, bool& redraw) {
        const bool down = event.type == CALC_INPUT_EVENT_KEY_DOWN;
        const auto key = event.key;
        if (!storage_ok_) {
            if (down && key == CALC_KEY_BACK) {
                if (!reset_pending_) return false;
                reset_pending_ = false;
                message_ = "Reset cancelled; original unchanged";
                redraw = true; return true;
            }
            const auto action = recovery_form_.handle(event);
            redraw = redraw || action.action != calc::ui::Action::ignored;
            if (action.action == calc::ui::Action::activated && action.control_id == reset_id) {
                if (!reset_pending_) {
                    reset_pending_ = true;
                    message_ = "Enter again to reset, Esc to keep saved data";
                } else {
                    reset_pending_ = false;
                    reset_storage();
                }
                redraw = true;
            }
            return true;
        }
        const auto phase = session_.phase();
        const bool modified = (event.modifiers & CALC_INPUT_MODIFIER_CONTROL) != 0;
        if (phase == Phase::live || (phase == Phase::idle && show_terminal_)) {
            if (down && modified && key == CALC_KEY_FUNCTION_2) {
                session_.close(); show_terminal_ = false; redraw = true; message_ = "Disconnected";
            } else if (down && modified && (key == CALC_KEY_UP || key == CALC_KEY_DOWN)) {
                terminal_.scroll_view(key == CALC_KEY_UP ? 8 : -8); redraw = true;
            } else if (phase == Phase::idle && down && (key == CALC_KEY_BACK || key == CALC_KEY_CONFIRM)) {
                show_terminal_ = false; redraw = true;
            } else if (phase == Phase::live) {
                std::array<char,16> bytes{};
                const auto count = terminal_.key(event, bytes);
                if (count != 0) {
                    terminal_.live();
                    message_ = session_.queue({bytes.data(), count}) ? session_.status() : "Input queue full";
                    redraw = true;
                }
            }
            return true;
        }
        if (phase == Phase::idle) {
            if (down && key == CALC_KEY_BACK && !slots_.expanded()) {
                if (pending_removal_ != 0) {
                    pending_removal_ = 0; message_ = "Removal cancelled"; redraw = true; return true;
                }
                return false;
            }
            if (down && key == CALC_KEY_FUNCTION_2) { connect(); redraw = true; return true; }
            const auto action = editor_.handle(event);
            redraw = redraw || action.action != calc::ui::Action::ignored;
            if (action.action != calc::ui::Action::ignored &&
                (action.action != calc::ui::Action::activated || action.control_id != pending_removal_))
                pending_removal_ = 0;
            if (action.control_id == slot_id && slots_.selected_index() != slot_) {
                slot_ = static_cast<std::uint8_t>(slots_.selected_index());
                show_profile();
                message_ = "Profile selected";
            }
            if (action.action != calc::ui::Action::activated) return true;
            if (action.control_id == connect_id) connect();
            if (action.control_id == manual_connect_id) connect(true);
            if (action.control_id == save_id) {
                Profile p{};
                if (read_profile(p)) {
                    const SavedPassword empty{};
                    const auto& password = same_login(p, profiles_[slot_]) ? passwords_[slot_] : empty;
                    message_ = save_profile(p, password) ? "Profile saved" : "Profile save failed";
                }
            }
            if (action.control_id == remove_password_id) {
                if (pending_removal_ != remove_password_id) {
                    pending_removal_ = remove_password_id;
                    message_ = "Enter again to remove password, Esc to cancel";
                } else {
                    pending_removal_ = 0;
                    message_ = save_profile(profiles_[slot_], {}) ?
                        "Saved password removed" : "Could not remove password";
                }
            }
            if (action.control_id == forget_id) {
                Profile p{};
                unsigned port{};
                if (!calc::network::assign_host(p.host,ip_.text()) || !decimal(port_.text(), 65535, port) || port == 0) {
                    message_ = "Enter the host and port first"; return true;
                }
                p.port = static_cast<std::uint16_t>(port);
                auto* known = find_host(p);
                if (known == nullptr) { message_ = "No saved key for this host"; pending_removal_ = 0; }
                else if (pending_removal_ != forget_id || forget_peer_.host != p.host || forget_peer_.port != p.port) {
                    pending_removal_ = forget_id; forget_peer_ = p; message_ = "Enter again to forget, Esc to cancel";
                } else {
                    const auto previous = *known;
                    *known = {};
                    if (!save_settings()) { *known = previous; message_ = "Could not remove host key"; }
                    else message_ = "Host key removed";
                    pending_removal_ = 0;
                }
            }
            return true;
        }
        if (down && key == CALC_KEY_BACK) {
            session_.close(); clear_password(); message_ = "Connection cancelled"; redraw = true; return true;
        }
        if (phase == Phase::host_key) {
            const auto action = trust_form_.handle(event);
            redraw = redraw || action.action != calc::ui::Action::ignored;
            if (action.action == calc::ui::Action::activated) {
                if (action.control_id == trust_id) accept_host();
                else { session_.close(); message_ = "Host key declined"; }
            }
        } else if (phase == Phase::password) {
            if (down && key == CALC_KEY_TAB) {
                remember_.set_focused(!remember_.focused()); redraw = true;
            } else if ((down && (key == CALC_KEY_FUNCTION_3 ||
                               (key == CALC_KEY_CONFIRM && remember_.focused()))) ||
                       (event.type == CALC_INPUT_EVENT_TEXT && event.codepoint == ' ' && remember_.focused())) {
                remember_.set_checked(!remember_.checked());
                redraw = true;
            } else if (down && key == CALC_KEY_CONFIRM) {
                session_.submit({password_.data(), password_bytes_});
                if (!remember_.checked()) clear_password();
                message_ = session_.status(); redraw = true;
            } else if (down && key == CALC_KEY_BACKSPACE && password_bytes_ != 0) {
                remember_.set_focused(false);
                const auto previous = calc::ui::detail::previous_character(
                    {password_.data(), password_bytes_}, password_bytes_);
                while (password_bytes_ > previous)
                    static_cast<volatile char*>(password_.data())[--password_bytes_] = 0;
                redraw = true;
            } else if (event.type == CALC_INPUT_EVENT_TEXT && event.codepoint >= ' ' && event.codepoint != 127) {
                remember_.set_focused(false);
                char bytes[5]{};
                const auto count = calc::font5x7::encode_utf8(event.codepoint, bytes);
                if (count <= password_.size() - password_bytes_) {
                    std::copy_n(bytes, count, password_.begin() + password_bytes_);
                    password_bytes_ += count;
                    redraw = true;
                }
                wipe(bytes);
            }
        }
        return true;
    }

    CalcResult paint() {
        const auto phase = session_.phase();
        const bool terminal_page = phase == Phase::live || (phase == Phase::idle && show_terminal_);
        const int page = !storage_ok_ ? 5 : terminal_page ? 0 : phase == Phase::idle ? 1 :
            phase == Phase::host_key ? 2 : phase == Phase::password ? 3 : 4;
        const bool full=painted_page_ != page;
        if (full) {
            canvas_.clear(dark);
            canvas_.rectangle(0, 0, 320, 26, panel);
            canvas_.text(6, 5, "SSH TERMINAL", teal);
        }
        CalcResult drawn=CALC_OK;
        if (!storage_ok_) {
            subtitle_.set_text("Saved settings need attention");
            status_.set_visible(true); status_.set_text(message_);
            saved_status_.set_visible(false);
            footer_.set_text("Enter Select / Confirm   Esc Cancel   F10 Exit");
            if (full) {
                canvas_.text(12, 76, storage_reason_, ink);
                canvas_.text(12, 104, "Reset starts with no profiles or trusted keys.", ink);
                canvas_.text(12, 122, "The original file is kept as a private backup.", ink);
                canvas_.text(12, 140, "Re-enter login and verify the host fingerprint.", ink);
                if (!reset_.enabled()) canvas_.text(12, 224, "Check SD access, then reopen SSH.", amber);
            }
            drawn = full ? recovery_form_.draw(canvas_) : recovery_form_.draw_updates(canvas_, dark);
        } else if (terminal_page) {
            show_terminal_ = true;
            if(full) canvas_.text(102, 5, view(endpoint(active_, true)), ink);
            subtitle_.set_text(terminal_.history_view() ? "Scrollback / Ctrl+Down to return" : message_);
            status_.set_visible(false);
            saved_status_.set_visible(true); saved_status_.set_text(password_save_status_);
            footer_.set_text(phase == Phase::live ? "Ctrl+F2 Disconnect   Ctrl+Up/Down History" :
                "Enter Profiles   Ctrl+Up/Down History");
            if (painted_live_ != (phase == Phase::live)) terminal_.invalidate();
            drawn=draw_terminal(canvas_,terminal_,full,phase==Phase::live);
        } else {
            const bool ready = phase == Phase::idle;
            subtitle_.set_text(ready ? "Interactive remote shell" : view(endpoint(active_, true)));
            status_.set_visible(true); status_.set_text(message_);
            saved_status_.set_visible(false);
            footer_.set_text(ready ? "F2 Connect   Esc Back   F10 Exit" : "Esc Cancel   F10 Exit");
            if (ready) {
                drawn=full ? editor_.draw(canvas_) : editor_.draw_updates(canvas_,dark);
            } else if (phase == Phase::host_key) {
                if(full) {
                canvas_.text(12, 76, "First connection / ECDSA P-256", ink);
                canvas_.text(12, 96, "Compare with your server's trusted fingerprint.", ink);
                canvas_.text(12, 126, "SHA256:", muted);
                const auto hash = fingerprint(session_.fingerprint());
                canvas_.text(12, 140, {hash.data(), hash.size()}, teal);
                }
                drawn=full ? trust_form_.draw(canvas_) : trust_form_.draw_updates(canvas_,dark);
            } else if (phase == Phase::password) {
                if(full) {
                canvas_.text(12, 76, "Password for", ink);
                canvas_.text(96, 76, view(active_.username), teal);
                canvas_.rectangle(12, 97, 296, 25, teal);
                canvas_.rectangle(13, 98, 294, 23, panel);
                canvas_.text(12, 138, "Enter Sign in   Esc Cancel", muted);
                }
                std::array<char, 46> masked{};
                const auto characters=static_cast<std::size_t>(std::count_if(password_.begin(),password_.begin()+password_bytes_,
                    [](char c) { return (static_cast<unsigned char>(c)&0xc0U)!=0x80U; }));
                const auto n = std::min(characters, masked.size());
                std::fill_n(masked.begin(), n, '*');
                if (full || n != painted_password_size_ || remember_.focused() != painted_password_focus_) {
                    const auto begin=full ? 0 : std::min(n,painted_password_size_);
                    const auto extent=full ? n : std::max(n,painted_password_size_);
                    canvas_.rectangle(static_cast<int>(18+begin*6),105,static_cast<unsigned>((extent-begin)*6+1),7,panel);
                    if (n>begin) canvas_.text(static_cast<int>(18+begin*6),105,{masked.data()+begin,n-begin},ink);
                    if(!remember_.focused()) canvas_.rectangle(static_cast<int>(18+n*6),105,1,7,teal);
                    painted_password_size_=n; painted_password_focus_=remember_.focused();
                }
                // This page has a manually wiped password buffer. Its two-way
                // focus stays local; a one-widget Form would force focus onto
                // the checkbox every frame. Honor the CheckBox's own damage.
                if(full || remember_.full_damage()) drawn=remember_.draw(canvas_);
                else for(const auto area:remember_.damage()) {
                    calc::sdk::ClippedCanvas clip(canvas_,area.x,area.y,area.width,area.height);
                    drawn=remember_.draw(clip.canvas());
                    if(drawn!=CALC_OK) break;
                }
                if(drawn==CALC_OK) remember_.acknowledge_paint();
            }
        }
        if(drawn!=CALC_OK) return drawn;
        drawn=full ? chrome_.draw(canvas_) : chrome_.draw_updates(canvas_,dark);
        if(drawn!=CALC_OK) return drawn;
        drawn=canvas_.present();
        if(drawn==CALC_OK) {
            painted_page_=page; painted_live_=phase==Phase::live;
            if(terminal_page) terminal_.acknowledge_draw();
        }
        return drawn;
    }
    const CalcApi& api_;
    calc::sdk::Canvas canvas_;
    Session session_;
    calc::sdk::VersionedSettings<sealed_record_size> store_;
    static Terminal terminal_; // The model belongs in the app arena, not the task stack.
    std::array<Profile, profile_count> profiles_{};
    std::array<SavedPassword, profile_count> passwords_{};
    std::array<std::string_view, profile_count> slot_labels_{};
    std::array<KnownHost, known_count> hosts_{};
    std::uint8_t slot_{};
    Profile active_{}, forget_peer_{};
    std::array<char,96> password_{};
    std::size_t password_bytes_{};
    std::uint16_t pending_removal_{};
    bool show_terminal_{}, storage_ok_{true}, manual_sign_in_{}, using_saved_{}, reset_pending_{};
    std::string_view storage_reason_;
    std::string_view password_save_status_;
    std::string_view message_{"Enter a host, port, and username"};
    calc::ui::TextBox<63> ip_{ip_id, {12, 78, 212, 24}, "Host name or IPv4", style};
    calc::ui::TextBox<5> port_{port_id, {235, 78, 73, 24}, "22", style};
    calc::ui::TextBox<32> user_{user_id, {12, 125, 296, 24}, "Username", style};
    calc::ui::TextBox<24> name_{name_id, {12, 172, 296, 24}, "Optional name", style};
    calc::ui::Button connect_{connect_id, {12, 211, 138, 26}, "Connect", style};
    calc::ui::Button save_{save_id, {160, 211, 148, 26}, "Save profile", style};
    calc::ui::ComboBox slots_{slot_id, {12, 249, 138, 24}, style};
    calc::ui::Button forget_{forget_id, {160, 249, 148, 24}, "Forget host key", style};
    calc::ui::Button remove_password_{remove_password_id, {12, 278, 138, 24}, "Forget password", style};
    calc::ui::Button manual_connect_{manual_connect_id, {160, 278, 148, 24}, "Manual sign-in", style};
    calc::ui::Button reject_{cancel_id, {12, 182, 125, 26}, "Cancel", style};
    calc::ui::Button trust_{trust_id, {147, 182, 161, 26}, "Trust and continue", style};
    calc::ui::Button reset_{reset_id, {12, 182, 296, 28}, "Archive settings and start fresh", style};
    calc::ui::CheckBox remember_{remember_id, {12, 164, 226, 24}, "F3 Save profile and password", false, style};
    picoos::terminal_ui::TextLine<> host_label_{20,{12,66,200,8},ink,dark};
    picoos::terminal_ui::TextLine<> port_label_{21,{235,66,73,8},ink,dark};
    picoos::terminal_ui::TextLine<> user_label_{22,{12,113,296,8},ink,dark};
    picoos::terminal_ui::TextLine<> name_label_{23,{12,160,296,8},ink,dark};
    picoos::terminal_ui::TextLine<> subtitle_{24,{6,15,308,8},muted,panel};
    picoos::terminal_ui::TextLine<> status_{25,{12,40,296,8},amber,dark};
    picoos::terminal_ui::TextLine<> footer_{26,{6,308,308,8},muted,dark};
    picoos::terminal_ui::TextLine<> saved_status_{27,{6,292,308,8},muted,dark};
    int painted_page_{-1};
    bool painted_live_{},painted_password_focus_{};
    std::size_t painted_password_size_{};
    calc::ui::Form<14> editor_{};
    calc::ui::Form<2> trust_form_{};
    calc::ui::Form<1> recovery_form_{};
    calc::ui::Form<4> chrome_{};
};
Terminal App::terminal_{};
} // namespace
} // namespace ssh_terminal

extern "C" CalcResult calc_main(const CalcApi* api, const CalcLaunchInfo* launch) {
    using namespace ssh_terminal;
    constexpr auto required = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
        CALC_CAPABILITY_INPUT | CALC_CAPABILITY_FILES;
    if (!calc::sdk::compatible(api, required, 20) || launch == nullptr ||
        launch->struct_size < sizeof(CalcLaunchInfo) || api->input == nullptr ||
        api->input->poll_event == nullptr || api->core == nullptr ||
        api->core->monotonic_microseconds == nullptr || api->core->sleep_milliseconds == nullptr ||
        data_anchor == 0) return CALC_ERROR_INCOMPATIBLE_ABI;
    return App(*api).run((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0);
}
