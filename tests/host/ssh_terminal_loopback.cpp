#include "host_tcp_stream.hpp"
#include "../../apps/ssh-terminal/src/settings_vault.hpp"

#include <calc/versioned_settings.hpp>

#include <bcrypt.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
namespace vault = ssh_terminal::vault;
namespace settings = calc::sdk::detail;
std::uint64_t plain_hash{14695981039346656037ULL};
std::size_t plain_count{};
void hash_bytes(std::uint64_t& hash, std::string_view bytes) {
    for (unsigned char byte : bytes) { hash ^= byte; hash *= 1099511628211ULL; }
}
enum class Flow { session_only, remember, automatic, replace, changed_key, different_user,
                  manual, remove, stress, peer_close, reconnect, invalid_storage,
                  reset_cancel, reset_confirm, reset_failure, reset_full, storage_io, fresh };
constexpr std::string_view first_password = "test-only-pass";
constexpr std::string_view next_password = "new-test-pass";
void check(bool good, const char* reason) {
    if (!good) { std::cerr << reason << '\n'; std::exit(1); }
}
struct Fixture {
    picoos::sim::HostTcpStream stream;
    std::vector<CalcInputEvent> keys;
    std::vector<std::uint8_t> saved;
    std::vector<std::uint8_t> archived;
    bool rename_fails{}, backup_full{}, storage_io{};
    int renames{};
    std::string frame;
    std::string_view fingerprint;
    std::size_t next{};
    int opens{}, closes{}, saves{}, phase{};
    std::size_t read_calls{}, write_calls{}, received{}, transmitted{}, read_stalls{}, write_stalls{};
    bool inject_write_stalls{};
    std::array<std::array<char,52>,32> terminal_cells{};
    Flow flow{};
    bool trust_screen{}, password_screen{}, passed{}, masked{};
    std::array<char,46> password_marks{};
    Clock::time_point start{Clock::now()};
    void key(CalcKey value, std::uint32_t modifiers=0) {
        keys.push_back({sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN,
                        static_cast<std::uint32_t>(value), modifiers, 0, 0});
    }
    void type(std::string_view value) {
        for (const auto c : value)
            keys.push_back({sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT, 0, 0, static_cast<unsigned char>(c), 0});
    }
    bool saw(std::string_view part) const { return frame.find(part) != std::string::npos; }
    static bool contains(std::span<const std::uint8_t> bytes, std::string_view value) {
        return std::search(bytes.begin(), bytes.end(), value.begin(), value.end()) != bytes.end();
    }
    std::vector<std::uint8_t> decrypt_settings() const {
        check(saved.size() > settings::settings_header_size + vault::overhead &&
              settings::read_u16(saved, 6U) == vault::schema, "settings must use encrypted schema");
        const auto sealed = std::span(saved).subspan(settings::settings_header_size);
        std::vector<std::uint8_t> plain(sealed.size() - vault::overhead);
        check(vault::open(sealed, plain), "settings authentication failed");
        return plain;
    }
    void corrupt_vault() {
        saved.back() ^= 1U;
        // Keep the outer settings checksum valid to exercise GCM verification.
        settings::write_u32(saved, 12U, settings::settings_crc(saved));
    }
    void paint() {
        if (flow >= Flow::invalid_storage) {
            if (flow == Flow::fresh) { passed = saw("Enter a host, port, and username"); return; }
            if (phase == 0 && saw("Connection blocked to protect saved trust")) {
                check(saw("Saved settings need attention"), "recovery page missing");
                phase = 1;
                if (flow == Flow::invalid_storage || flow == Flow::storage_io) { passed = true; return; }
                key(CALC_KEY_CONFIRM); // First activation must never mutate storage.
                return;
            }
            if (phase == 1 && saw("Enter again to reset")) {
                check(renames == 0 && !saved.empty(), "first activation changed original");
                phase = 2;
                key(flow == Flow::reset_cancel ? CALC_KEY_BACK : CALC_KEY_CONFIRM);
                return;
            }
            if (phase == 2) {
                passed = flow == Flow::reset_cancel ? saw("Reset cancelled") :
                    flow == Flow::reset_confirm ? saw("Original archived.") :
                    flow == Flow::reset_failure ? saw("Archive failed") : saw("Backup slots full");
            }
            return;
        }
        if (flow == Flow::peer_close && saw("Remote shell closed")) { passed = true; return; }
        if (saw("Could not initialize") || saw("failed") || saw("timed out") ||
            saw("Could not open") || saw("Remote shell closed") || saw("ran out")) {
            std::cerr << frame; check(false, "unexpected app failure");
        }
        if (saw("First connection") && !trust_screen) {
            trust_screen = true;
            check(flow == Flow::session_only && !fingerprint.empty() && saw(fingerprint),
                  "wrong or unexpected fingerprint");
            key(CALC_KEY_RIGHT);
            key(CALC_KEY_CONFIRM);
        }
        if (saw("Password for") && !password_screen) {
            password_screen = true;
            check(flow != Flow::changed_key && flow != Flow::automatic && !saved.empty(),
                  "unexpected password prompt");
            if (flow == Flow::replace) check(saw("Saved password rejected"), "saved password rejection not shown");
            key(CALC_KEY_BACKSPACE); key(CALC_KEY_BACKSPACE);
            type(flow < Flow::replace ? first_password : next_password);
        } else if (password_screen && !masked && static_cast<std::size_t>(std::count(password_marks.begin(),password_marks.end(),'*')) ==
                   (flow < Flow::replace ? first_password.size() : next_password.size())) {
            masked = true;
            check(!saw(first_password) && !saw(next_password), "password leaked to display");
            if (flow == Flow::remember) {
                key(CALC_KEY_TAB); type(" "); // Space operates the focused checkbox.
                key(CALC_KEY_TAB,CALC_INPUT_MODIFIER_ALT); // Return to password before Enter.
            }
            if (flow == Flow::replace) key(CALC_KEY_FUNCTION_3);
            key(CALC_KEY_CONFIRM);
        }
        if (saw("Connected / host key verified") && phase == 0) {
            phase = 1; type("picoos-fixture"); key(CALC_KEY_CONFIRM);
        }
        std::string terminal_text;
        for (const auto& row : terminal_cells) terminal_text.append(row.data(), row.size());
        if (flow == Flow::stress && phase == 1 && terminal_text.find("STRESS-END") != std::string::npos) {
            phase = 2; type("stress-ack"); key(CALC_KEY_CONFIRM);
        }
        if (terminal_text.find("PICOOS-SHELL-OK") != std::string::npos && flow != Flow::peer_close) passed = true;
        if (saw("HOST KEY CHANGED")) {
            check(flow == Flow::changed_key && !password_screen && !trust_screen,
                  "changed key did not fail closed");
            passed = true;
        }
        check(!saw("Saved settings need attention"), "unexpected vault rejection");
    }
    void run(std::string_view port, Flow next_flow) {
        std::cerr << "SSH flow " << static_cast<int>(next_flow) << '\n';
        flow = next_flow;
        keys.clear(); next = 0; phase = 0;
        frame.clear(); terminal_cells.fill({});
        read_calls=write_calls=received=transmitted=read_stalls=write_stalls=0;
        plain_hash=14695981039346656037ULL; plain_count=0;
        passed = masked = password_screen = trust_screen = false;
        start = Clock::now();
        if (flow == Flow::session_only || flow == Flow::remember) {
            key(CALC_KEY_BACKSPACE); key(CALC_KEY_BACKSPACE);
            type("localhost"); key(CALC_KEY_CONFIRM);
            key(CALC_KEY_BACKSPACE); key(CALC_KEY_BACKSPACE);
            type(port); key(CALC_KEY_CONFIRM); type("fixture");
        }
        if (flow == Flow::different_user) {
            key(CALC_KEY_CONFIRM); key(CALC_KEY_CONFIRM);
            for (std::size_t i = 0; i < std::string_view("fixture").size(); ++i)
                key(CALC_KEY_BACKSPACE);
            type("different");
        }
        if (flow == Flow::manual || flow == Flow::remove) {
            const int steps = flow == Flow::manual ? 9 : 8;
            for (int step = 0; step < steps; ++step) key(CALC_KEY_TAB);
            key(CALC_KEY_CONFIRM);
            if (flow == Flow::remove) { key(CALC_KEY_CONFIRM); key(CALC_KEY_FUNCTION_2); }
        } else if (flow != Flow::fresh) {
            key(CALC_KEY_FUNCTION_2);
        }
        const CalcCoreApi core{sizeof(CalcCoreApi), this, nullptr,
            [](void* ctx) -> std::uint64_t {
                const auto elapsed = Clock::now() - static_cast<Fixture*>(ctx)->start;
                return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
            }, [](void*, std::uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }};
        const CalcInputApi input{sizeof(CalcInputApi), this,
            [](void* ctx, CalcInputEvent* event) -> CalcResult {
                auto& f = *static_cast<Fixture*>(ctx);
                if (f.passed || Clock::now() - f.start > std::chrono::seconds(f.flow==Flow::stress ? 90 : 15))
                    return CALC_ERROR_EXIT_REQUESTED;
                if (f.next == f.keys.size()) return CALC_ERROR_WOULD_BLOCK;
                *event = f.keys[f.next++]; return CALC_OK;
            }};
        const CalcDisplayApi display{sizeof(CalcDisplayApi), this, 320, 320,
            [](void* ctx, CalcColor) -> CalcResult {
                auto& f=*static_cast<Fixture*>(ctx); f.frame.clear(); f.password_marks.fill(0);
                f.terminal_cells.fill({}); return CALC_OK;
            },
            [](void* ctx, std::int32_t x, std::int32_t y, std::uint32_t w, std::uint32_t h, CalcColor color) -> CalcResult {
                auto& cells=static_cast<Fixture*>(ctx)->terminal_cells;
                for(int row=0;row<32;++row) for(int col=0;col<52;++col)
                    if(4+col*6>=x && 10+col*6<=x+static_cast<int>(w) &&
                       32+row*8>=y && 39+row*8<=y+static_cast<int>(h)) cells[row][col]=' ';
                if(color==CALC_COLOR_RGB(18,33,48) && y<=105 && y+static_cast<int>(h)>=112) {
                    auto& marks=static_cast<Fixture*>(ctx)->password_marks;
                    for(std::size_t i=0;i<marks.size();++i)
                        if(18+static_cast<int>(i)*6>=x && 18+static_cast<int>(i)*6<x+static_cast<int>(w)) marks[i]=0;
                }
                return CALC_OK;
            },
            [](void* ctx, std::int32_t x, std::int32_t y, const char* text, std::size_t n, CalcColor, std::uint32_t) -> CalcResult {
                auto& f=*static_cast<Fixture*>(ctx); f.frame.append(text,n); f.frame.push_back('\n');
                if(y>=32 && y<288 && (y-32)%8==0 && x>=4 && (x-4)%6==0) {
                    auto col=(x-4)/6;
                    for(std::size_t i=0;i<n && col<52;++i)
                        if((static_cast<unsigned char>(text[i])&0xc0U)!=0x80U)
                            f.terminal_cells[(y-32)/8][col++]=static_cast<unsigned char>(text[i])<128 ? text[i] : '?';
                }
                if(y==105 && x>=18) for(std::size_t i=0;i<n;++i) {
                    const auto index=static_cast<std::size_t>((x-18)/6)+i;
                    if(index<f.password_marks.size()) f.password_marks[index]=text[i];
                }
                return CALC_OK;
            },
            [](void* ctx) -> CalcResult { static_cast<Fixture*>(ctx)->paint(); return CALC_OK; }, nullptr};
        CalcFilesApi files{};
        files.struct_size = sizeof(files); files.context = this;
        files.stat = [](void* ctx, const char* path, std::size_t n, CalcFileInfo* info) -> CalcResult {
            auto& f = *static_cast<Fixture*>(ctx);
            if (f.storage_io) return CALC_ERROR_IO;
            if (std::string_view(path,n) != "ssh-settings.bin") {
                check(std::string_view(path,n).starts_with("ssh-settings.saved-"), "unexpected archive path");
                return f.backup_full || !f.archived.empty() ? CALC_OK : CALC_ERROR_NOT_FOUND;
            }
            const auto size = f.saved.size();
            if (size == 0) return CALC_ERROR_NOT_FOUND;
            info->size = size; return CALC_OK;
        };
        files.open = [](void* ctx, const char*, std::size_t, std::uint32_t, CalcFileHandle* value) -> CalcResult {
            if (static_cast<Fixture*>(ctx)->saved.empty()) return CALC_ERROR_NOT_FOUND;
            *value = 1; return CALC_OK;
        };
        files.read = [](void* ctx, CalcFileHandle, void* output, std::size_t max, std::size_t* count) -> CalcResult {
            const auto& saved = static_cast<Fixture*>(ctx)->saved;
            *count = std::min(saved.size(), max); std::memcpy(output, saved.data(), *count); return CALC_OK;
        };
        files.close = [](void*, CalcFileHandle) -> CalcResult { return CALC_OK; };
        files.rename = [](void* ctx, const char* from, std::size_t fn, const char* to, std::size_t tn) -> CalcResult {
            auto& f = *static_cast<Fixture*>(ctx); ++f.renames;
            check(std::string_view(from,fn)=="ssh-settings.bin" &&
                  std::string_view(to,tn)=="ssh-settings.saved-0.bin" && f.archived.empty(),
                  "archive must preserve original and avoid overwrite");
            if (f.rename_fails) return CALC_ERROR_IO;
            f.archived = std::move(f.saved); f.saved.clear(); return CALC_OK;
        };
        files.replace = [](void* ctx, const char*, std::size_t, const void* source, std::size_t n) -> CalcResult {
            auto& f = *static_cast<Fixture*>(ctx); ++f.saves;
            const auto* text = static_cast<const std::uint8_t*>(source);
            const std::span<const std::uint8_t> bytes{text, n};
            check(!contains(bytes, first_password) && !contains(bytes, next_password) &&
                  !contains(bytes, "fixture"), "credential or profile was written in plaintext");
            f.saved.assign(text, text+n); return CALC_OK;
        };
        const CalcTcpStreamApi tcp{sizeof(CalcTcpStreamApi), this,
            [](void* ctx, const CalcTcpStreamOpenRequest* request, CalcTcpStreamHandle* handle) {
                auto& f = *static_cast<Fixture*>(ctx); ++f.opens;
                return f.stream.open(*request, *handle);
            },
            [](void* ctx, CalcTcpStreamHandle handle, CalcTcpStreamStatus* status) {
                return static_cast<Fixture*>(ctx)->stream.status(handle, *status);
            },
            [](void* ctx, CalcTcpStreamHandle handle, const void* bytes, std::size_t n, std::size_t* sent) -> CalcResult {
                auto& f=*static_cast<Fixture*>(ctx); *sent=0;
                if(f.flow==Flow::stress && ++f.write_calls%7==0 && f.inject_write_stalls) {++f.write_stalls; return CALC_ERROR_WOULD_BLOCK;}
                const auto result=f.stream.write(handle,bytes,std::min(n,std::size_t{113}),*sent);
                f.transmitted+=*sent; return result;
            },
            [](void* ctx, CalcTcpStreamHandle handle, void* bytes, std::size_t n, std::size_t* got) -> CalcResult {
                auto& f=*static_cast<Fixture*>(ctx); *got=0;
                if(f.flow==Flow::stress && ++f.read_calls%5==0) {++f.read_stalls; return CALC_ERROR_WOULD_BLOCK;}
                const auto result=f.stream.read(handle,bytes,std::min(n,std::size_t{197}),*got);
                f.received+=*got; return result;
            },
            [](void* ctx, CalcTcpStreamHandle handle) {
                auto& f = *static_cast<Fixture*>(ctx); ++f.closes; return f.stream.close(handle);
            },
            [](void* ctx,const char* name,std::uint16_t port,std::uint32_t timeout,CalcTcpStreamHandle* handle) {
                auto& f=*static_cast<Fixture*>(ctx);++f.opens;
                return f.stream.open_hostname(name,port,timeout,*handle);
            }};
        const CalcSecureRandomApi random{sizeof(CalcSecureRandomApi), this,
            [](void*, void* output, std::size_t n) -> CalcResult {
                return BCryptGenRandom(nullptr, static_cast<PUCHAR>(output), static_cast<ULONG>(n),
                    BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0 ? CALC_OK : CALC_ERROR_IO;
            }};
        CalcApi api{};
        api.struct_size = sizeof(api); api.abi_version = CALC_ABI_VERSION;
        api.core = &core; api.display = &display; api.input = &input; api.files = &files;
        api.secure_random = &random; api.tcp_stream = &tcp;
        api.capabilities = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY | CALC_CAPABILITY_INPUT |
            CALC_CAPABILITY_FILES | CALC_CAPABILITY_TCP_STREAM | CALC_CAPABILITY_SECURE_RANDOM;
        CalcLaunchInfo launch{};
        launch.struct_size = sizeof(launch);
        check(calc_main(&api, &launch) == CALC_OK, "resident exit did not return cleanly");
        if (!passed) std::cerr << frame << "RX="<<received<<" TX="<<transmitted
            <<" stalls="<<read_stalls<<'/'<<write_stalls<<" phase="<<phase<<'\n';
        check(passed && opens == closes, "loopback shell or stream cleanup failed");
        if(flow==Flow::stress) {
            std::string expected="fixture$ ";
            constexpr std::string_view line="\x1b[32m0123456789 abcdefghijklmnopqrstuvwxyz "
                "\xc2\xb1 \xe2\x8c\x96\x1b[0m\r\n";
            for(unsigned n=0;n<6*512;++n) expected.append(line);
            expected.append("\r\nSTRESS-END\r\n\r\n\x1b[32mPICOOS-SHELL-OK\x1b[0m\r\n");
            std::uint64_t expected_hash=14695981039346656037ULL;
            hash_bytes(expected_hash,expected);
            check(plain_count==expected.size() && plain_hash==expected_hash,
                  "decrypted stress output must match exactly, without lost or duplicated bytes");
            check(received>150000 && read_stalls>0 && write_calls>0 &&
                  (!inject_write_stalls || write_stalls>0) && phase==2,
                  "stress payload, acknowledgement and backpressure must all occur");
            std::cout<<"SSH stress encrypted RX="<<received<<" TX="<<transmitted
                     <<" injected read/write stalls="<<read_stalls<<'/'<<write_stalls<<'\n';
        }
    }
};
}

extern "C" void picoos_ssh_fixture_received(const char* bytes, std::size_t size) {
    hash_bytes(plain_hash,{bytes,size}); plain_count+=size;
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--storage-check") {
        std::vector<std::uint8_t> old(settings::settings_header_size + 4);
        std::copy(settings::settings_magic.begin(), settings::settings_magic.end(), old.begin());
        settings::write_u16(old,6,3); settings::write_u32(old,8,4);
        settings::write_u32(old,12,settings::settings_crc(old));
        for (auto flow : {Flow::invalid_storage, Flow::reset_cancel, Flow::reset_confirm,
                          Flow::reset_failure, Flow::reset_full, Flow::storage_io}) {
            Fixture f; f.saved=old;
            f.rename_fails=flow==Flow::reset_failure;
            f.backup_full=flow==Flow::reset_full;
            f.storage_io=flow==Flow::storage_io;
            f.run("1",flow);
            check(f.opens==0 && f.saves==0, "recovery must not connect or overwrite settings");
            if (flow==Flow::reset_confirm) {
                check(f.saved.empty() && f.archived==old && f.renames==1, "exact original not archived");
                f.run("1",Flow::fresh);
            } else check(f.saved==old && f.archived.empty(), "failed/cancelled reset lost original");
        }
        std::cout << "SSH storage recovery: old format, cancel, archive, reopen, IO/rename failure and full backup slots passed\n";
        return 0;
    }
    check(argc == 3 || (argc==4 && (std::string_view(argv[3])=="--write-stalls" || std::string_view(argv[3])=="--stress")),
          "usage: calc_ssh_terminal_loopback PORT FINGERPRINT [--stress|--write-stalls]");
    Fixture fixture;
    fixture.inject_write_stalls=argc==4 && std::string_view(argv[3])=="--write-stalls";
    fixture.fingerprint = argv[2];
    fixture.run(argv[1], Flow::session_only);
    check(fixture.trust_screen && fixture.masked && fixture.saves == 1 &&
          !Fixture::contains(fixture.decrypt_settings(), first_password), "first-use and opt-out");
    fixture.run(argv[1], Flow::remember);
    check(!fixture.trust_screen && fixture.masked && fixture.saves == 2 &&
          Fixture::contains(fixture.decrypt_settings(), first_password),
          "remember profile and password");
    fixture.run(argv[1], Flow::automatic);
    check(!fixture.password_screen && fixture.saves == 2 &&
          Fixture::contains(fixture.decrypt_settings(), first_password),
          "automatic sign-in from hostname-aware settings");
    fixture.run(argv[1], Flow::replace);
    const auto replaced = fixture.decrypt_settings();
    check(fixture.masked && fixture.saves == 3 && Fixture::contains(replaced, next_password) &&
          !Fixture::contains(replaced, first_password), "replace a rejected saved password");
    fixture.run(argv[1], Flow::changed_key);
    check(!fixture.password_screen && fixture.saves == 3, "changed key rejection");
    fixture.run(argv[1], Flow::different_user);
    check(fixture.masked && fixture.saves == 3, "edited username needs manual entry");
    fixture.run(argv[1], Flow::manual);
    check(fixture.masked && fixture.saves == 3, "manual sign-in ignores the saved password");
    fixture.run(argv[1], Flow::remove);
    check(fixture.masked && fixture.saves == 4 &&
          !Fixture::contains(fixture.decrypt_settings(), next_password),
          "delete a saved password and return to manual entry");
    if(argc==4) {
        fixture.run(argv[1], Flow::stress);
        fixture.run(argv[1], Flow::peer_close);
        fixture.run(argv[1], Flow::reconnect);
    }
    fixture.corrupt_vault();
    const int previous_opens = fixture.opens;
    fixture.run(argv[1], Flow::invalid_storage);
    check(fixture.opens == previous_opens && fixture.saves == 4, "tampered vault blocks connection and writes");
    std::cout << "SSH vault encryption, hostname identity, tamper rejection, automatic login, and PTY passed\n";
}
