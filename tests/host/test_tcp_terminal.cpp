#include "terminal_model.hpp"

#include <calc/api.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

struct AppFixture {
    std::vector<CalcInputEvent> events;
    std::size_t next_event{};
    std::size_t opens{}, closes{}, saves{};
    std::size_t retry_event{}, peer_close_event{}, exit_event{};
    std::uint32_t state{};
    std::string wire, frame;
    bool save_fails{}, live{}, saw_tail{}, saw_retry{}, saw_save_error{};
    std::size_t tail_offset{};
    unsigned clears{};

    void key(const CalcKey key) {
        events.push_back({sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN,
                          static_cast<std::uint32_t>(key), 0U, 0U, 0U});
    }
    void type(const std::string_view text) {
        for (const auto character : text)
            events.push_back({sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT, CALC_KEY_NONE, 0U,
                              static_cast<std::uint8_t>(character), 0U});
    }

    void run() {
        const CalcCoreApi core{sizeof(CalcCoreApi), this, nullptr, nullptr,
                               [](void*, std::uint32_t) {}};
        const CalcInputApi input{sizeof(CalcInputApi), this,
            [](void* ctx, CalcInputEvent* event) -> CalcResult {
                auto& self = *static_cast<AppFixture*>(ctx);
                if (self.next_event == self.exit_event) return CALC_ERROR_EXIT_REQUESTED;
                require(self.next_event < self.events.size(), "script reached resident exit");
                *event = self.events[self.next_event++];
                return CALC_OK;
            }};
        const CalcDisplayApi display{sizeof(CalcDisplayApi), this, 320U, 320U,
            [](void* ctx, CalcColor) -> CalcResult {
                auto& self=*static_cast<AppFixture*>(ctx);
                self.frame.clear(); ++self.clears;
                return CALC_OK;
            },
            [](void*, std::int32_t, std::int32_t, std::uint32_t, std::uint32_t,
               CalcColor) -> CalcResult { return CALC_OK; },
            [](void* ctx, std::int32_t, std::int32_t, const char* data,
               std::size_t size, CalcColor, std::uint32_t) -> CalcResult {
                auto& frame = static_cast<AppFixture*>(ctx)->frame;
                frame.append(data, size);
                frame.push_back('\n');
                return CALC_OK;
            },
            [](void* ctx) -> CalcResult {
                auto& self = *static_cast<AppFixture*>(ctx);
                self.saw_tail |= self.frame.find("RX< FINAL<CR><LF>") != std::string::npos;
                self.saw_retry |= self.frame.find("F2 TO RETRY") != std::string::npos;
                self.saw_save_error |= self.frame.find("SETTINGS SAVE FAILED") != std::string::npos;
                return CALC_OK;
            }, nullptr};
        CalcFilesApi files{};
        files.struct_size = sizeof(files);
        files.context = this;
        files.stat = [](void*, const char*, std::size_t, CalcFileInfo*) -> CalcResult {
            return CALC_ERROR_NOT_FOUND;
        };
        files.open = [](void*, const char*, std::size_t, std::uint32_t,
                        CalcFileHandle*) -> CalcResult { return CALC_ERROR_NOT_FOUND; };
        files.close = [](void*, CalcFileHandle) -> CalcResult { return CALC_OK; };
        files.read = [](void*, CalcFileHandle, void*, std::size_t,
                        std::size_t*) -> CalcResult { return CALC_ERROR_IO; };
        files.replace = [](void* ctx, const char*, std::size_t, const void*,
                           std::size_t) -> CalcResult {
            auto& self = *static_cast<AppFixture*>(ctx);
            ++self.saves;
            require(self.opens == 0U, "Setup has no connection side effects");
            if (self.saves == 1U) return CALC_OK;
            self.save_fails = true;
            return CALC_ERROR_IO;
        };
        const CalcTcpStreamApi tcp{sizeof(CalcTcpStreamApi), this,
            [](void* ctx, const CalcTcpStreamOpenRequest* request,
               CalcTcpStreamHandle* handle) -> CalcResult {
                auto& self = *static_cast<AppFixture*>(ctx);
                require(!self.live && self.saves == 2U && self.save_fails,
                        "only explicit Connect opens the stream");
                require(request->ipv4_address[0] == 127U && request->ipv4_address[3] == 1U &&
                        request->port == 64000U, "failed save leaves the previously saved peer");
                ++self.opens;
                if (self.opens == 2U)
                    require(self.next_event == self.retry_event && self.closes == 1U,
                            "one F2 press retries a failed stream");
                self.state = self.opens == 1U ? CALC_TCP_STREAM_FAILED : CALC_TCP_STREAM_CONNECTED;
                self.live = true;
                *handle = 1U;
                return CALC_OK;
            },
            [](void* ctx, CalcTcpStreamHandle, CalcTcpStreamStatus* status) -> CalcResult {
                auto& self = *static_cast<AppFixture*>(ctx);
                if (self.opens == 2U && self.next_event >= self.peer_close_event)
                    self.state = CALC_TCP_STREAM_PEER_CLOSED;
                status->state = self.state;
                status->result = self.state == CALC_TCP_STREAM_FAILED ? CALC_ERROR_TIMEOUT : CALC_OK;
                return CALC_OK;
            },
            [](void* ctx, CalcTcpStreamHandle, const void* data, std::size_t size,
               std::size_t* written) -> CalcResult {
                auto& self = *static_cast<AppFixture*>(ctx);
                *written = std::min<std::size_t>(2U, size);
                self.wire.append(static_cast<const char*>(data), *written);
                return CALC_OK;
            },
            [](void* ctx, CalcTcpStreamHandle, void* output, std::size_t,
               std::size_t* received) -> CalcResult {
                auto& self = *static_cast<AppFixture*>(ctx);
                if (self.state != CALC_TCP_STREAM_PEER_CLOSED) return CALC_ERROR_WOULD_BLOCK;
                constexpr std::string_view tail = "FINAL\r\n";
                if (self.tail_offset == tail.size()) return CALC_ERROR_IO;
                *static_cast<char*>(output) = tail[self.tail_offset++];
                *received = 1U;
                return CALC_OK;
            },
            [](void* ctx, CalcTcpStreamHandle) -> CalcResult {
                auto& self = *static_cast<AppFixture*>(ctx);
                require(self.live, "close owns an active handle");
                self.live = false;
                ++self.closes;
                if (self.opens == 2U)
                    require(self.tail_offset == 7U, "peer close drains across iterations in Setup");
                return CALC_OK;
            }};
        CalcApi api{};
        api.struct_size = sizeof(api);
        api.abi_version = CALC_ABI_VERSION;
        api.core = &core;
        api.input = &input;
        api.display = &display;
        api.files = &files;
        api.tcp_stream = &tcp;
        api.capabilities = CALC_CAPABILITY_CORE | CALC_CAPABILITY_INPUT | CALC_CAPABILITY_DISPLAY |
                           CALC_CAPABILITY_FILES | CALC_CAPABILITY_TCP_STREAM;
        CalcLaunchInfo launch{};
        launch.struct_size = sizeof(launch);
        require(calc_main(&api, &launch) == CALC_OK, "terminal returns normally on resident exit");
    }
};

void test_transcript_packet_boundaries() {
    using namespace picoos::tcp_terminal;
    const auto feed = [](Transcript& transcript, std::string_view bytes) {
        transcript.feed(Direction::receive, {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
    };
    const auto same = [](const Transcript& a, const Transcript& b) {
        require(a.line_count() == b.line_count(), "packet splits must not change transcript row count");
        for (std::size_t i=0; i<a.line_count(); ++i) {
            const auto& left=a.line(i); const auto& right=b.line(i);
            require(left.direction==right.direction &&
                    std::string_view(left.text.data(),left.size)==std::string_view(right.text.data(),right.size),
                    "packet splits must not change prefixes, colors, line endings or data");
        }
    };
    constexpr std::string_view reply="FIRST\r\nSECOND \x01\r\nTAIL-BEFORE-CLOSE\r\n";
    Transcript expected;
    for (std::size_t i=0; i<reply.size(); ++i) feed(expected,reply.substr(i,1));
    constexpr std::array<std::string_view,3> lines{
        "RX< FIRST<CR><LF>","RX< SECOND <01><CR><LF>","RX< TAIL-BEFORE-CLOSE<CR><LF>"};
    require(expected.line_count()==lines.size(),"three response lines");
    for(std::size_t i=0;i<lines.size();++i)
        require(std::string_view(expected.line(i).text.data(),expected.line(i).size)==lines[i],"expected complete response labels");
    for(std::size_t split=0;split<=reply.size();++split) {
        Transcript actual;
        feed(actual,reply.substr(0,split)); feed(actual,reply.substr(split));
        same(expected,actual);
    }
    const std::string long_reply=std::string(55,'x')+"\r\n\n"+std::string(100,'y')+"\rZ\n";
    Transcript bytewise;
    for(std::size_t i=0;i<long_reply.size();++i)feed(bytewise,std::string_view(long_reply).substr(i,1));
    for(std::size_t chunk=1;chunk<=long_reply.size();++chunk) {
        Transcript actual;
        for(std::size_t i=0;i<long_reply.size();i+=chunk)feed(actual,std::string_view(long_reply).substr(i,chunk));
        same(bytewise,actual);
    }
    Transcript empty; feed(empty,{});
    require(empty.line_count()==0,"empty I/O does not create a phantom prefix");
}

void test_app_workflow() {
    AppFixture app;
    app.key(CALC_KEY_BACKSPACE);
    app.key(CALC_KEY_BACKSPACE);
    app.key(CALC_KEY_MENU);
    app.type("127.0.0.1");
    app.key(CALC_KEY_CONFIRM);
    app.key(CALC_KEY_CONFIRM);
    app.key(CALC_KEY_RIGHT);
    app.key(CALC_KEY_RIGHT);
    app.key(CALC_KEY_MENU); // Save LF without connecting.
    app.key(CALC_KEY_MENU);
    app.key(CALC_KEY_CONFIRM);
    app.type("12345");
    app.key(CALC_KEY_MENU); // Persistence fails.
    app.key(CALC_KEY_BACK);
    app.key(CALC_KEY_FUNCTION_2);
    app.key(CALC_KEY_BACKSPACE); // Allow one frame to display the failure.
    app.key(CALC_KEY_FUNCTION_2);
    app.retry_event = app.events.size();
    app.type("AC");
    app.key(CALC_KEY_LEFT);
    app.type("B");
    app.key(CALC_KEY_CONFIRM);
    app.key(CALC_KEY_BACKSPACE);
    app.key(CALC_KEY_BACKSPACE);
    app.key(CALC_KEY_MENU);
    app.key(CALC_KEY_CONFIRM);
    app.peer_close_event = app.events.size(); // Peer closes while editing.
    app.key(CALC_KEY_CONFIRM);
    app.key(CALC_KEY_BACK); // Return and see the drained response.
    app.key(CALC_KEY_FUNCTION_2);
    app.key(CALC_KEY_MENU);
    app.exit_event = app.events.size();
    app.run();
    require(app.opens == 3U && app.closes == 3U && !app.live,
            "retry, peer close, and resident exit clean up streams");
    require(app.wire == "ABC\n", "caret edits and LF framing reach the wire");
    require(app.saw_tail, "trailing bytes are visible after leaving Setup");
    require(app.saw_retry, "failure shows the retry action");
    require(app.saw_save_error, "failed persistence is visible in Setup");
    require(app.clears == 8U, "only initial entry and seven Setup/main page transitions clear the screen");
}

}  // namespace

int main() {
    using namespace picoos::tcp_terminal;
    Configuration configuration{};
    std::array<std::uint8_t,4> address{};
    require(parse_ipv4("10.0.12.250", address) &&
                address == std::array<std::uint8_t, 4U>{10U, 0U, 12U, 250U},
            "IPv4 parser accepts four bounded decimal octets");
    require(!parse_ipv4("10.0.256.1", address) &&
                !parse_ipv4("10.0.1", address) &&
                !parse_ipv4("0.0.0.0", address),
            "IPv4 parser rejects invalid and unspecified addresses");
    require(parse_port("64000", configuration.port) && configuration.port == 64'000U &&
                !parse_port("0", configuration.port) && !parse_port("65536", configuration.port),
            "port parser enforces the TCP port range");

    require(calc::network::assign_host(configuration.host,"HOST.Example."),"hostname accepted");
    configuration.port = 64'000U;
    configuration.line_ending = LineEnding::cr;
    const auto encoded = encode_configuration(configuration);
    Configuration decoded{};
    require(decode_configuration(encoded, decoded) &&
                decoded.host == configuration.host &&
                decoded.port == configuration.port &&
                decoded.line_ending == configuration.line_ending,
            "configuration round-trips through explicit bytes");

    std::array<std::uint8_t, 16U> framed{};
    std::size_t framed_size{};
    require(frame_text("SR", LineEnding::crlf, framed, framed_size) && framed_size == 4U &&
                framed[0] == 'S' && framed[1] == 'R' && framed[2] == '\r' && framed[3] == '\n',
            "CRLF framing appends both bytes");
    require(frame_text("SR", LineEnding::cr, framed, framed_size) && framed_size == 3U &&
                framed[2] == '\r' &&
                frame_text("SR", LineEnding::lf, framed, framed_size) && framed[2] == '\n',
            "CR-only and LF-only framing append the selected byte");

    Transcript transcript;
    const std::array<std::uint8_t, 3U> first{'S', 'R', '\r'};
    const std::array<std::uint8_t, 1U> second{'\n'};
    const std::array<std::uint8_t, 4U> response{'O', 'K', 0x01U, '\n'};
    transcript.feed(Direction::transmit, first);
    transcript.feed(Direction::transmit, second);
    transcript.feed(Direction::receive, response);
    require(transcript.line_count() == 2U &&
                std::string_view(transcript.line(0U).text.data(), transcript.line(0U).size) ==
                    "TX> SR<CR><LF>" &&
                std::string_view(transcript.line(1U).text.data(), transcript.line(1U).size) ==
                    "RX< OK<01><LF>",
            "transcript preserves direction and visibly renders split line endings/control bytes");
    test_transcript_packet_boundaries();
    test_app_workflow();
    std::cout << "TCP Terminal model tests passed\n";
    return 0;
}
