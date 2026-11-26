#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace dice {
constexpr unsigned max_dice = 64, max_command = 127, max_depth = 12;
enum class DieKind : std::uint8_t { ordinary, tens, units };
struct Die {
    std::uint16_t sides{}, face{};
    std::uint8_t position{}, color{};
    DieKind kind{};
};
struct Roll {
    std::array<char, max_command + 1> command{};
    std::array<Die, max_dice> dice{};
    unsigned count{};
    double total{};
    std::string_view text() const { return command.data(); }
};
// Supplies an independent uniform integer in [0, 2^width).
using Random = bool (*)(void*, unsigned width, unsigned& value);
enum class SampleResult { ok, unavailable, retry_limit };
inline SampleResult uniform_index(unsigned choices, Random random, void* context, unsigned& index) {
    unsigned range = 1, sample = 0;
    for (unsigned tries = 0; tries < 128; ++tries) {
        unsigned width = 0;
        while (range < choices) {
            range <<= 1;
            ++width;
        }
        unsigned extra{};
        if (!random || !random(context, width, extra))
            return SampleResult::unavailable;
        sample = (sample << width) | extra;
        if (sample < choices) {
            index = sample;
            return SampleResult::ok;
        }
        // On rejection the remaining range is still uniform. For example,
        // D20 codes 20..31 leave twelve possibilities; one more bit gives 24.
        range -= choices;
        sample -= choices;
    }
    return SampleResult::retry_limit;
}
struct Error { const char* message{}; unsigned position{}; explicit operator bool() const { return message != nullptr; } };
inline char upper(char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; }
inline bool space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
inline std::string_view slice(std::string_view s, std::size_t start, std::size_t length) {
    if (start >= s.size()) return {};
    return {s.data() + start, length < s.size() - start ? length : s.size() - start};
}
inline bool same_command(std::string_view a, std::string_view b) {
    for (;;) {
        while (!a.empty() && space(a.front())) a.remove_prefix(1);
        while (!b.empty() && space(b.front())) b.remove_prefix(1);
        if (a.empty() || b.empty()) return a.empty() && b.empty();
        if (upper(a.front()) != upper(b.front())) return false;
        a.remove_prefix(1); b.remove_prefix(1);
    }
}
// A dice pool carries its statistics until arithmetic or a function reduces it.
// Thus MAX(2D20) compares faces; MAX(2D20+3) compares the summed expression.
struct Value {
    double sum{}, low{}, high{};
    unsigned count{1};
    static Value scalar(double x) { return {x, x, x, 1}; }
};
class Parser {
public:
    Parser(Roll& roll, Random random, void* context, bool check = false,
           const Roll* replay = nullptr)
        : roll_(roll), input_(roll.text()), random_(random), context_(context), check_(check), replay_(replay) {}
    Error run() {
        roll_.count = 0;
        const auto v = expression(0);
        skip();
        if (pos_ != input_.size()) fail("Unexpected character");
        if (replay_ && roll_.count != replay_->count) fail("Invalid saved dice");
        roll_.total = v.sum;
        return error_;
    }
private:
    void skip() { while (pos_ < input_.size() && space(input_[pos_])) ++pos_; }
    char peek() { skip(); return pos_ < input_.size() ? upper(input_[pos_]) : '\0'; }
    bool take(char c) { if (peek() != c) return false; ++pos_; return true; }
    void fail(const char* message) { if (!error_) error_ = {message, pos_}; }
    bool bounded(double x) {
        if (!check_ && !(x >= -1e12 && x <= 1e12)) { fail("Result exceeds 1 trillion"); return false; }
        return true;
    }
    Value expression(unsigned depth) {
        auto a = product(depth);
        while (!error_) {
            const auto op = peek();
            if (op != '+' && op != '-') break;
            ++pos_; const auto b = product(depth);
            a = Value::scalar(op == '+' ? a.sum + b.sum : a.sum - b.sum); bounded(a.sum);
        }
        return a;
    }
    Value product(unsigned depth) {
        auto a = atom(depth);
        while (!error_) {
            const auto op = peek();
            if (op != '*' && op != '/') break;
            ++pos_; const auto b = atom(depth);
            if (op == '/' && b.sum == 0 && !check_) { fail("Division by zero"); break; }
            a = Value::scalar(op == '*' ? a.sum * b.sum : (b.sum == 0 ? 0 : a.sum / b.sum)); bounded(a.sum);
        }
        return a;
    }
    Value pool(unsigned count, unsigned sides, unsigned position) {
        if (count < 1 || count > max_dice || sides < 2 || sides > 1000 || roll_.count + count > max_dice) {
            fail("Use 1-64 dice, D2-D1000"); return {};
        }
        Value v{0, 1001, 0, count};
        for (unsigned i = 0; i < count && !error_; ++i) {
            std::uint32_t face = 1;
            if (replay_) {
                if (roll_.count >= replay_->count) { fail("Missing saved dice"); break; }
                face = replay_->dice[roll_.count].face;
                if (face < 1 || face > sides) { fail("Invalid saved face"); break; }
            } else if (!check_) {
                unsigned index{};
                const auto result = uniform_index(sides, random_, context_, index);
                if (result != SampleResult::ok) {
                    fail(result == SampleResult::unavailable ? "Random source unavailable" : "Random source retry limit");
                    break;
                }
                face = index + 1;
            }
            roll_.dice[roll_.count++] = {static_cast<std::uint16_t>(sides), static_cast<std::uint16_t>(face), static_cast<std::uint8_t>(position)};
            v.sum += face;
            if (face < v.low) v.low = face;
            if (face > v.high) v.high = face;
        }
        return v;
    }
    double number() {
        double n = 0, factor = 0.1;
        bool digits = false;
        while (peek() >= '0' && peek() <= '9') {
            // Whitespace is permitted between tokens, never inside a number.
            digits = true; n = n * 10 + input_[pos_++] - '0';
            if (n > 1e9) { fail("Number exceeds 1 billion"); return 0; }
            if (pos_ < input_.size() && space(input_[pos_])) break;
        }
        if (pos_ < input_.size() && input_[pos_] == '.') {
            ++pos_;
            while (pos_ < input_.size() && input_[pos_] >= '0' && input_[pos_] <= '9') {
                digits = true; n += (input_[pos_++] - '0') * factor; factor *= 0.1;
            }
        }
        if (!digits) fail("Expected a number");
        return n;
    }
    Value atom(unsigned depth) {
        if (error_) return {};
        if (depth >= max_depth) { fail("Expression nested too deeply"); return {}; }
        const auto c = peek(); const auto start = pos_;
        if (c == '+' || c == '-') {
            ++pos_; auto v = atom(depth + 1);
            return Value::scalar(c == '-' ? -v.sum : v.sum);
        }
        if (take('(')) {
            auto v = expression(depth + 1);
            if (!take(')')) fail("Expected closing parenthesis");
            return v;
        }
        if (c == 'D' && pos_ + 1 < input_.size() && upper(input_[pos_ + 1]) != 'I') {
            ++pos_; const double sides = number();
            if (sides < 2 || sides > 1000 || sides != static_cast<unsigned>(sides)) { fail("Die sides must be 2-1000"); return {}; }
            return pool(1, static_cast<unsigned>(sides), start);
        }
        if ((c >= '0' && c <= '9') || c == '.') {
            const auto n = number();
            if (!take('D')) return Value::scalar(n);
            const auto sides = number();
            if (n < 1 || n > max_dice || n != static_cast<unsigned>(n) || sides < 2 || sides > 1000 || sides != static_cast<unsigned>(sides)) {
                fail("Use whole dice and side counts"); return {};
            }
            return pool(static_cast<unsigned>(n), static_cast<unsigned>(sides), start);
        }
        if (c >= 'A' && c <= 'Z') {
            while (pos_ < input_.size() && upper(input_[pos_]) >= 'A' && upper(input_[pos_]) <= 'Z') ++pos_;
            const auto name = slice(input_, start, pos_ - start);
            if(same_command(name,"PCT")) {
                const auto first=roll_.count;
                (void)pool(2,10,start);
                if(error_)return {};
                roll_.dice[first].kind=DieKind::tens;
                roll_.dice[first+1].kind=DieKind::units;
                const auto value=(roll_.dice[first].face%10)*10+roll_.dice[first+1].face%10;
                return Value::scalar(value==0?100:value);
            }
            if (same_command(name, "ADV") || same_command(name, "DIS")) {
                auto v = pool(2, 20, start);
                return Value::scalar(same_command(name, "ADV") ? v.high : v.low);
            }
            const bool max = same_command(name, "MAX"), min = same_command(name, "MIN"), avg = same_command(name, "AVG");
            if (!max && !min && !avg) { fail("Unknown function"); return {}; }
            if (!take('(')) { fail("Function needs parentheses"); return {}; }
            auto v = expression(depth + 1);
            while (!error_ && take(',')) {
                const auto b = expression(depth + 1);
                v.sum += b.sum; v.count += b.count;
                if (b.low < v.low) v.low = b.low;
                if (b.high > v.high) v.high = b.high;
            }
            if (!take(')')) fail("Expected closing parenthesis");
            return Value::scalar(max ? v.high : min ? v.low : v.sum / v.count);
        }
        fail("Expected dice, number or function"); return {};
    }
    Roll& roll_; std::string_view input_; Random random_; void* context_;
    bool check_; const Roll* replay_; unsigned pos_{}; Error error_{};
};
inline Error evaluate(std::string_view command, Roll& output, Random random, void* context, const Roll* replay = nullptr) {
    if (command.empty() || command.size() > max_command) return {"Enter up to 127 characters", 0};
    for (unsigned i = 0; i < command.size(); ++i) output.command[i] = upper(command[i]);
    output.command[command.size()] = 0;
    auto error = Parser(output, nullptr, nullptr, true).run();
    if (error) return error;
    return Parser(output, random, context, false, replay).run();
}
struct History {
    std::array<Roll, 20> rolls{};
    unsigned count{};
    void add(const Roll& roll) {
        unsigned slot = 0;
        while (slot < count && !same_command(rolls[slot].text(), roll.text())) ++slot;
        if (slot == count && count < rolls.size()) ++count;
        if (slot >= rolls.size()) slot = static_cast<unsigned>(rolls.size()) - 1;
        for (; slot > 0; --slot) rolls[slot] = rolls[slot - 1];
        rolls[0] = roll;
    }
};
// Small allocation-free formatter, including up to six fractional digits.
template<unsigned N> struct Text {
    std::array<char, N> bytes{}; unsigned size{};
    void add(std::string_view s) { for (char c : s) if (size + 1 < N) bytes[size++] = c; bytes[size] = 0; }
    void integer(std::uint64_t x) { char digits[24]{}; unsigned n = 0; do { digits[n++] = static_cast<char>('0' + x % 10); x /= 10; } while (x); while (n) add({&digits[--n], 1}); }
    void number(double x) {
        if (x < 0) { add("-"); x = -x; }
        const auto fixed = static_cast<std::uint64_t>(x * 1000000.0 + 0.5);
        integer(fixed / 1000000U); auto fraction = fixed % 1000000U;
        if (fraction) { add("."); for (std::uint64_t div = 100000; div != 0; div /= 10) { const char c = static_cast<char>('0' + fraction / div); add({&c, 1}); fraction %= div; if (!fraction) break; } }
    }
    std::string_view view() const { return {bytes.data(), size}; }
};
}
