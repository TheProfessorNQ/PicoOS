#include "app/usb_transfer.hpp"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>

namespace calc::usb_transfer {
namespace {
int digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
bool number(std::string_view s, std::uint32_t& value, int base = 10) {
    const auto r = std::from_chars(s.data(), s.data() + s.size(), value, base);
    return !s.empty() && r.ec == std::errc{} && r.ptr == s.data() + s.size();
}
}
bool allowed_path(std::string_view p, bool writing, bool directory) {
    if (p.empty() || p.size() >= path_capacity || p.front() != '/' || p.back() == '/') return false;
    const bool apps = p == "/apps" || p.starts_with("/apps/");
    const bool shared = p == "/shared" || p.starts_with("/shared/");
    const bool data = p == "/data" || p.starts_with("/data/");
    const bool profile = p == "/picoos/printers.pprf";
    if (!(apps || shared || (!writing && (data || profile)))) return false;
    if (writing && !directory && apps && !p.ends_with(".capp")) return false;
    if (writing && (p == "/apps" || p == "/shared")) return false;
    p.remove_prefix(1);
    while (!p.empty()) {
        const auto slash = p.find('/');
        const auto part = p.substr(0, slash);
        if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ')
            return false;
        for (char c : part)
            if (c < 32 || c > 126 || std::string_view("\\:*?\"<>|").find(c) != std::string_view::npos)
                return false;
        // Reserve OS transaction suffixes regardless of spelling/case.
        constexpr std::string_view reserved = ".picoos-";
        for (std::size_t i = 0; i + reserved.size() <= part.size(); ++i) {
            bool match = true;
            for (std::size_t j = 0; j < reserved.size(); ++j) {
                char c = part[i+j];
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a'-'A'));
                match = match && c == reserved[j];
            }
            if (match) return false;
        }
        if (slash == std::string_view::npos) break;
        p.remove_prefix(slash + 1);
    }
    return true;
}
bool unhex(std::string_view input, std::span<std::uint8_t> output, std::size_t& count) {
    count = 0;
    if (input.size() % 2 || input.size()/2 > output.size()) return false;
    for (std::size_t i = 0; i < input.size(); i += 2) {
        const int a = digit(input[i]), b = digit(input[i+1]);
        if (a < 0 || b < 0) return false;
        output[count++] = static_cast<std::uint8_t>((a << 4) | b);
    }
    return true;
}
void hex(std::span<const std::uint8_t> input, std::span<char> output) {
    constexpr char digits[] = "0123456789abcdef";
    if (output.size() < input.size()*2 + 1) return;
    for (std::size_t i = 0; i < input.size(); ++i) {
        output[i*2] = digits[input[i] >> 4]; output[i*2+1] = digits[input[i] & 15];
    }
    output[input.size()*2] = '\0';
}
void Session::reply(bool ok, const char* body) {
    std::snprintf(response_.data(), response_.size(), "@PFT1 %08lx %lu %s %s",
        static_cast<unsigned long>(token_), static_cast<unsigned long>(sequence_), ok ? "OK" : "ERR", body);
    emit_(context_, response_.data());
}
bool Session::abort_upload() {
    cleanup_pending_ = !store_.abort();
    uploading_ = false;
    return !cleanup_pending_;
}
bool Session::cancel() {
    if (active_ || uploading_ || cleanup_pending_) static_cast<void>(abort_upload());
    active_ = cleanup_pending_; // Keep shell/app admission excluded on failure.
    length_ = 0; discard_ = false; request_completed_ = false;
    return !cleanup_pending_;
}
void Session::finish_poll(std::uint64_t now) {
    if (active_ && request_completed_) last_activity_=now;
    request_completed_=false;
}
void Session::tick(std::uint64_t now, bool connected) {
    // A failed close needs an explicit retry, not a tight disconnected retry loop.
    if (!cleanup_pending_ && (!connected || (active_ && now - last_activity_ >= 20'000U))) cancel();
    if (!active_ && length_ && now - frame_started_ >= 20'000U) { length_ = 0; discard_ = false; }
}
void Session::feed(char c, std::uint64_t now, bool can_enter) {
    if (c == '\r') return;
    if (c == '\n') {
        if (!discard_ && length_) { line_[length_] = '\0'; dispatch(now, can_enter); }
        length_ = 0; discard_ = false; return;
    }
    if (!length_) frame_started_ = now;
    if (c < 32 || c > 126 || length_ + 1 >= line_.size()) { discard_ = true; return; }
    if (!discard_) line_[length_++] = c;
}
bool Session::path(std::string_view encoded, bool writing, bool directory) {
    std::size_t count{};
    if (!unhex(encoded, bytes_, count) || count >= path_.size()) return false;
    const std::string_view decoded(reinterpret_cast<char*>(bytes_.data()), count);
    if (!allowed_path(decoded, writing, directory)) return false;
    std::copy(decoded.begin(), decoded.end(), path_.begin()); path_[count] = '\0'; return true;
}
bool Session::hash_file(const char* p, std::uint32_t size, capp::Sha256Digest& digest) {
    capp::Sha256 hash;
    for (std::uint32_t at = 0; at < size;) {
        const auto wanted = std::min<std::uint32_t>(chunk_size, size - at);
        std::size_t count{};
        if (!store_.read(p, at, std::span(bytes_).first(wanted), count) || count != wanted) return false;
        hash.update(std::span(bytes_).first(count)); at += static_cast<std::uint32_t>(count);
    }
    digest = hash.finish(); return true;
}
void Session::dispatch(std::uint64_t now, bool can_enter) {
    if (test_pending()) return; // Do not queue a second test or a new transfer.
    std::array<std::string_view, 8> words{};
    std::string_view input(line_.data(), length_);
    std::size_t n{};
    while (!input.empty() && n < words.size()) {
        const auto end = input.find(' '); words[n++] = input.substr(0, end);
        if (end == std::string_view::npos) { input = {}; break; }
        input.remove_prefix(end+1);
    }
    std::uint32_t token{}, seq{};
    if (!input.empty() || n < 4 || words[0] != "PFT1" || words[1].size() != 8 ||
        !number(words[1], token, 16) || !token || !number(words[2], seq)) return;
    const auto verb = words[3];
    // A reconnecting host may no longer know the old token. A fresh OPEN may
    // retry cleanup, but cannot bypass the ordinary foreground admission check.
    if (cleanup_pending_ && verb == "OPEN" && n == 4 && seq == 0 && can_enter) {
        token_=token; sequence_=seq;
        if (!cancel()) { reply(false,"CLEANUP_PENDING"); return; }
    }
    if (!active_) {
        token_ = token; sequence_ = seq;
        if (verb != "OPEN" || n != 4 || seq != 0) { reply(false, "SESSION"); return; }
        if (!can_enter) { reply(false, "BUSY"); return; }
        if (!store_.recover()) {
            cleanup_pending_=true; active_=true; expected_sequence_=1;
            reply(false, "RECOVERY"); return;
        }
        active_ = true; expected_sequence_ = 1; last_activity_ = now; request_completed_=true;
        reply(true, "512"); return;
    }
    if (token != token_) return;
    sequence_ = seq;
    if (seq != expected_sequence_) { reply(false, "SEQUENCE"); return; }
    ++expected_sequence_; last_activity_ = now; request_completed_=true;
    if (verb == "CLOSE" && n == 4) {
        const bool ok=cancel(); reply(ok,ok ? "CLOSED" : "CLEANUP_PENDING"); return;
    }
    if (verb == "CANCEL" && n == 4) {
        const bool ok=abort_upload(); reply(ok,ok ? "CANCELLED" : "CLEANUP_PENDING"); return;
    }
    if (cleanup_pending_) { reply(false,"CLEANUP_PENDING"); return; }
    if (verb == "PUT" && n == 7 && !uploading_) {
        std::size_t count{};
        if (!path(words[4], true) || !number(words[5], upload_size_) || upload_size_ > maximum_file_size ||
            !unhex(words[6], expected_hash_, count) || count != expected_hash_.size()) {
            reply(false, "ARGUMENT"); return;
        }
        if (!store_.begin_upload()) { reply(false, "IO"); return; }
        upload_path_ = path_; uploading_ = true; offset_ = 0; upload_hash_ = capp::Sha256{};
        reply(true, "READY"); return;
    }
    if (verb == "DATA" && n == 6 && uploading_) {
        std::uint32_t at{}; std::size_t count{};
        if (!number(words[4], at) || at != offset_ || !unhex(words[5], bytes_, count) || !count ||
            count > upload_size_ - offset_) { reply(false, "OFFSET_OR_DATA"); return; }
        if (!store_.write(at, std::span(bytes_).first(count))) {
            const bool clean=abort_upload(); reply(false, clean ? "IO" : "CLEANUP_PENDING"); return;
        }
        upload_hash_.update(std::span(bytes_).first(count)); offset_ += static_cast<std::uint32_t>(count);
        std::snprintf(payload_.data(), payload_.size(), "%lu", static_cast<unsigned long>(offset_));
        reply(true, payload_.data()); return;
    }
    if (verb == "COMMIT" && n == 4 && uploading_) {
        if (offset_ != upload_size_ || upload_hash_.finish() != expected_hash_) {
            const bool clean=abort_upload(); reply(false, clean ? "CHECKSUM" : "CLEANUP_PENDING"); return;
        }
        const bool ok = store_.commit(upload_path_.data(), upload_size_, expected_hash_);
        if (!ok && !abort_upload()) { reply(false,"CLEANUP_PENDING"); return; }
        uploading_ = false; reply(ok, ok ? "COMMITTED" : "VALIDATION_OR_IO"); return;
    }
    if (uploading_) { reply(false, "UPLOAD_ACTIVE"); return; }
    if (verb == "TEST" && (n == 5 || n == 6)) {
        const Test test = words[4] == "PDF" ? Test::pdf : words[4] == "FILES" ? Test::files :
                          words[4] == "PSRAM_ISOLATED" ? Test::psram_isolated :
                          words[4] == "PSRAM_SHARED" ? Test::psram_shared :
                          words[4] == "PSRAM_OFF" ? Test::psram_off :
                          words[4] == "PSRAM" ? Test::psram :
                          words[4] == "RESOURCES" ? Test::resources :
                          words[4] == "LOADER" ? Test::loader :
                          words[4] == "PRINT" ? Test::print_default :
                          words[4] == "PRINT_CANCEL" ? Test::print_cancel :
                          words[4] == "CLOCK" ? Test::clock :
#if defined(PICOOS_CONTROLLER_UPDATE)
                          words[4] == "CONTROLLER_RTC" ? Test::controller_rtc :
                          words[4] == "CONTROLLER_POWER" ? Test::controller_power :
                          words[4] == "CONTROLLER_SLEEP" ? Test::controller_sleep :
                          words[4] == "SHUTDOWN" ? Test::shutdown :
#endif
                          words[4] == "WIFI_RECOVER" ? Test::wifi_recover :
                          words[4] == "TRANSPORT" ? Test::transport :
                          words[4] == "SHARED" ? Test::shared :
                          words[4] == "SMB" ? Test::smb :
                          words[4] == "TRANSPORT_FAST" ? Test::transport_fast :
                          words[4] == "PRINT_CAPTURE" ? Test::print_capture : Test::none;
        if (test == Test::none || (allowed_tests_ & test_bit(test)) == 0) {
            reply(false, "TEST_LOCKED"); return;
        }
        std::uint32_t utc_seconds{};
        if (n == 6 && (test != Test::controller_rtc || !number(words[5], utc_seconds) ||
            utc_seconds < 946684800U || utc_seconds > 4102444799U)) {
            reply(false, "ARGUMENT"); return;
        }
        if (!cancel()) { reply(false,"CLEANUP_PENDING"); return; }
        pending_test_ = {test, token_, sequence_, utc_seconds};
        reply(true, "QUEUED"); return;
    }
    if (verb == "STAT" && n == 5 && path(words[4], false)) {
        std::uint32_t size{}; capp::Sha256Digest digest{};
        if (!store_.stat(path_.data(), size) || size > maximum_file_size || !hash_file(path_.data(), size, digest)) {
            reply(false, "IO_OR_SIZE"); return;
        }
        hex(digest, std::span(payload_).subspan(16));
        std::snprintf(response_.data(), 16, "%lu", static_cast<unsigned long>(size));
        // Move hex only after formatting size; reply() owns response_.
        std::array<char, 90> result{};
        std::snprintf(result.data(), result.size(), "%.15s %.64s", response_.data(), payload_.data()+16);
        reply(true, result.data()); return;
    }
    if (verb == "READ" && n == 6 && path(words[4], false)) {
        std::uint32_t at{}; std::size_t count{};
        if (!number(words[5], at) || at > maximum_file_size || !store_.read(path_.data(), at, bytes_, count)) {
            reply(false, "IO"); return;
        }
        hex(std::span(bytes_).first(count), payload_); reply(true, count ? payload_.data() : "-"); return;
    }
    if (verb == "REMOVE" && n == 6 && path(words[4], true)) {
        capp::Sha256Digest expected{}, actual{};
        std::size_t count{}; std::uint32_t size{};
        if (!unhex(words[5],expected,count) || count != expected.size()) { reply(false,"ARGUMENT"); return; }
        if (!store_.stat(path_.data(),size) || size > maximum_file_size ||
            !hash_file(path_.data(),size,actual)) { reply(false,"IO_OR_SIZE"); return; }
        if (actual != expected) { reply(false,"CHECKSUM"); return; }
        const bool ok=store_.remove_file(path_.data());
        reply(ok,ok ? "REMOVED" : "IO"); return;
    }
    if (verb == "LIST" && n == 6 && path(words[4], false, true)) {
        std::uint32_t index{}; bool end{};
        if (!number(words[5], index) || index > 4096 || !store_.list(path_.data(), index, entry_, end)) {
            reply(false, "IO"); return;
        }
        if (end) { reply(true, "END"); return; }
        const auto size = std::strlen(entry_.name.data());
        hex({reinterpret_cast<const std::uint8_t*>(entry_.name.data()), size}, std::span(payload_).subspan(32));
        std::array<char, 600> result{};
        std::snprintf(result.data(), result.size(), "%c %lu %.510s", entry_.directory ? 'D' : 'F',
                      static_cast<unsigned long>(entry_.size), payload_.data()+32);
        reply(true, result.data()); return;
    }
    if (verb == "MKDIR" && n == 5 && path(words[4], true, true)) {
        const bool ok = store_.mkdir(path_.data()); reply(ok, ok ? "CREATED" : "IO"); return;
    }
    reply(false, "ARGUMENT");
}
} // namespace calc::usb_transfer
