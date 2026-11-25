#ifndef PICOOS_TCP_TERMINAL_MODEL_HPP
#define PICOOS_TCP_TERMINAL_MODEL_HPP

#include <array>
#include <calc/network_host.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace picoos::tcp_terminal {

enum class LineEnding : std::uint8_t { crlf = 0U, cr = 1U, lf = 2U };
enum class Direction : std::uint8_t { transmit, receive, system };

struct Configuration {
    std::array<char,64> host{"192.168.1.100"};
    std::uint16_t port{64'000U};
    LineEnding line_ending{LineEnding::crlf};
};

inline std::string_view line_ending_name(const LineEnding ending) {
    switch (ending) {
        case LineEnding::crlf: return "CRLF";
        case LineEnding::cr: return "CR";
        case LineEnding::lf: return "LF";
    }
    return "CRLF";
}

inline LineEnding next_line_ending(const LineEnding ending) {
    switch (ending) {
        case LineEnding::crlf: return LineEnding::cr;
        case LineEnding::cr: return LineEnding::lf;
        case LineEnding::lf: return LineEnding::crlf;
    }
    return LineEnding::crlf;
}

inline bool parse_ipv4(const std::string_view text,
                       std::array<std::uint8_t, 4U>& address) {
    std::array<std::uint8_t, 4U> candidate{};
    std::size_t component{};
    std::uint32_t value{};
    std::size_t digits{};
    for (std::size_t index = 0U; index <= text.size(); ++index) {
        const char character = index < text.size() ? text[index] : '.';
        if (character >= '0' && character <= '9') {
            if (++digits > 3U) return false;
            value = value * 10U + static_cast<std::uint32_t>(character - '0');
            if (value > 255U) return false;
            continue;
        }
        if (character != '.' || digits == 0U || component >= candidate.size()) return false;
        candidate[component++] = static_cast<std::uint8_t>(value);
        value = 0U;
        digits = 0U;
    }
    if (component != candidate.size() ||
        (candidate[0] == 0U && candidate[1] == 0U &&
         candidate[2] == 0U && candidate[3] == 0U)) {
        return false;
    }
    address = candidate;
    return true;
}

inline bool parse_port(const std::string_view text, std::uint16_t& port) {
    if (text.empty() || text.size() > 5U) return false;
    std::uint32_t value{};
    for (const char character : text) {
        if (character < '0' || character > '9') return false;
        value = value * 10U + static_cast<std::uint32_t>(character - '0');
        if (value > 65'535U) return false;
    }
    if (value == 0U) return false;
    port = static_cast<std::uint16_t>(value);
    return true;
}

inline std::size_t format_uint(const std::uint32_t value, char* output,
                               const std::size_t capacity) {
    std::array<char, 10U> reverse{};
    std::uint32_t remaining = value;
    std::size_t count{};
    do {
        reverse[count++] = static_cast<char>('0' + remaining % 10U);
        remaining /= 10U;
    } while (remaining != 0U);
    if (count >= capacity) return 0U;
    for (std::size_t index = 0U; index < count; ++index)
        output[index] = reverse[count - index - 1U];
    output[count] = '\0';
    return count;
}

inline std::size_t format_ipv4(const std::array<std::uint8_t, 4U>& address,
                               char* output, const std::size_t capacity) {
    std::size_t size{};
    for (std::size_t component = 0U; component < address.size(); ++component) {
        if (component != 0U) {
            if (size + 1U >= capacity) return 0U;
            output[size++] = '.';
        }
        std::array<char, 4U> number{};
        const std::size_t length = format_uint(address[component], number.data(), number.size());
        if (length == 0U || size + length >= capacity) return 0U;
        for (std::size_t index = 0U; index < length; ++index)
            output[size++] = number[index];
    }
    output[size] = '\0';
    return size;
}

template <std::size_t Capacity>
bool frame_text(const std::string_view text, const LineEnding ending,
                std::array<std::uint8_t, Capacity>& output, std::size_t& size) {
    const std::size_t suffix = ending == LineEnding::crlf ? 2U : 1U;
    if (text.empty() || text.size() + suffix > output.size()) return false;
    size = 0U;
    for (const char character : text)
        output[size++] = static_cast<std::uint8_t>(character);
    if (ending == LineEnding::crlf || ending == LineEnding::cr)
        output[size++] = static_cast<std::uint8_t>('\r');
    if (ending == LineEnding::crlf || ending == LineEnding::lf)
        output[size++] = static_cast<std::uint8_t>('\n');
    return true;
}

inline std::array<std::uint8_t, 68> encode_configuration(const Configuration& configuration) {
    std::array<std::uint8_t,68> bytes{};
    std::copy(configuration.host.begin(),configuration.host.end(),bytes.begin());
    bytes[64]=static_cast<std::uint8_t>(configuration.port);
    bytes[65]=static_cast<std::uint8_t>(configuration.port>>8);
    bytes[66]=static_cast<std::uint8_t>(configuration.line_ending);return bytes;
}
inline bool decode_configuration(std::span<const std::uint8_t> bytes,Configuration& configuration) {
    if(bytes.size()!=68||bytes[67]||bytes[66]>2||bytes[63])return false;
    Configuration candidate{};std::array<char,64> name{};
    std::copy_n(bytes.begin(),64,name.begin());
    if(!calc::network::assign_host(candidate.host,name.data()))return false;
    candidate.port=static_cast<std::uint16_t>(bytes[64]|(static_cast<unsigned>(bytes[65])<<8));
    if(!candidate.port)return false;
    candidate.line_ending=static_cast<LineEnding>(bytes[66]);configuration=candidate;return true;
}

class Transcript final {
public:
    static constexpr std::size_t maximum_lines = 28U;
    static constexpr std::size_t maximum_line_bytes = 50U;

    struct Line {
        std::array<char, maximum_line_bytes + 1U> text{};
        std::size_t size{};
        Direction direction{Direction::system};
    };

    void clear() {
        lines_.fill({}); current_ = {};
        start_ = count_ = 0; pending_cr_ = false;
    }

    void feed(const Direction direction, const std::span<const std::uint8_t> bytes) {
        if (bytes.empty()) return;
        if (current_.size != 0U && current_.direction != direction) finish_line();
        for (const std::uint8_t byte : bytes) {
            if (pending_cr_) {
                if (byte == static_cast<std::uint8_t>('\n')) {
                    append_token("<LF>");
                    pending_cr_ = false;
                    finish_line();
                    continue;
                }
                pending_cr_ = false;
                finish_line();
            }
            // One read can contain several lines. Every new line needs its
            // direction/prefix, independent of how TCP divides the bytes.
            ensure_current(direction);
            if (byte == static_cast<std::uint8_t>('\r')) {
                append_token("<CR>");
                pending_cr_ = true;
            } else if (byte == static_cast<std::uint8_t>('\n')) {
                append_token("<LF>");
                finish_line();
            } else if (byte >= 0x20U && byte <= 0x7eU) {
                const char character = static_cast<char>(byte);
                append_bytes({&character, 1U});
            } else {
                constexpr char hex[] = "0123456789ABCDEF";
                const std::array<char, 4U> marker{
                    '<', hex[byte >> 4U], hex[byte & 0x0fU], '>'};
                append_bytes(std::string_view(marker.data(), marker.size()));
            }
        }
    }

    void system(const std::string_view text) {
        if (current_.size != 0U) finish_line();
        ensure_current(Direction::system);
        append_bytes(text);
        finish_line();
    }

    [[nodiscard]] std::size_t line_count() const {
        return count_ + (current_.size == 0U ? 0U : 1U);
    }

    [[nodiscard]] const Line& line(const std::size_t index) const {
        if (index < count_) return lines_[(start_ + index) % lines_.size()];
        return current_;
    }

private:
    static std::string_view prefix(const Direction direction) {
        if (direction == Direction::transmit) return "TX> ";
        if (direction == Direction::receive) return "RX< ";
        return "* ";
    }

    void ensure_current(const Direction direction) {
        if (current_.size != 0U) return;
        current_.direction = direction;
        append_raw(prefix(direction));
    }

    void append_raw(const std::string_view text) {
        for (const char character : text) {
            if (current_.size >= maximum_line_bytes) break;
            current_.text[current_.size++] = character;
        }
        current_.text[current_.size] = '\0';
    }

    void append_token(const std::string_view token) {
        append_bytes(token);
    }

    void append_bytes(const std::string_view text) {
        for (const char character : text) {
            if (current_.size >= maximum_line_bytes) {
                const Direction direction = current_.direction;
                finish_line();
                ensure_current(direction);
                append_raw("... ");
            }
            append_raw({&character, 1U});
        }
    }

    void finish_line() {
        pending_cr_ = false;
        if (current_.size == 0U) return;
        if (count_ < lines_.size()) {
            lines_[(start_ + count_) % lines_.size()] = current_;
            ++count_;
        } else {
            lines_[start_] = current_;
            start_ = (start_ + 1U) % lines_.size();
        }
        current_ = {};
    }

    std::array<Line, maximum_lines> lines_{};
    std::size_t start_{};
    std::size_t count_{};
    Line current_{};
    bool pending_cr_{};
};

}  // namespace picoos::tcp_terminal

#endif
