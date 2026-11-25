#ifndef PICOOS_CALCULATOR_ENGINE_HPP
#define PICOOS_CALCULATOR_ENGINE_HPP

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "math_library.hpp"

namespace picoos::calculator {

constexpr std::size_t maximum_list_items = 32U;
constexpr std::size_t maximum_variables = 48U;
constexpr std::size_t maximum_variable_name_bytes = 24U;
constexpr std::size_t maximum_string_bytes = 96U;
constexpr std::size_t serialized_capacity = 16U * 1024U;

enum class Error : std::uint8_t {
    none,
    syntax,
    unknown_name,
    unassigned,
    divide_by_zero,
    list_size,
    type,
    range,
    expression_limit,
    corrupt_data,
    random_unavailable,
};

inline const char* error_text(const Error error) {
    switch (error) {
        case Error::none:
            return "OK";
        case Error::syntax:
            return "SYNTAX ERROR";
        case Error::unknown_name:
            return "UNKNOWN NAME";
        case Error::unassigned:
            return "UNASSIGNED";
        case Error::divide_by_zero:
            return "DIVIDE BY ZERO";
        case Error::list_size:
            return "LIST SIZE ERROR";
        case Error::type:
            return "TYPE ERROR";
        case Error::range:
            return "RANGE ERROR";
        case Error::expression_limit:
            return "EXPRESSION TOO COMPLEX";
        case Error::corrupt_data:
            return "CORRUPT DATA";
        case Error::random_unavailable:
            return "RANDOM SOURCE UNAVAILABLE";
    }
    return "ERROR";
}

struct Value {
    bool is_list{};
    bool is_string{};
    std::uint8_t count{1U};
    std::uint8_t string_size{};
    bool is_complex{};
    std::uint8_t rows{};
    std::uint8_t columns{};
    std::array<double, maximum_list_items> items{};
    std::array<char, maximum_string_bytes + 1U> string{};

    void clear() {
        is_list = false;
        is_string = false;
        count = 1U;
        string_size = 0U;
        is_complex = false;
        rows = columns = 0U;
        items.fill(0.0);
        string.fill('\0');
    }

    void assign_scalar(double value) {
        clear();
        items[0] = value;
    }

    static Value scalar(const double value) {
        Value result;
        result.items[0] = value;
        return result;
    }

    [[nodiscard]] bool scalar_real() const { return !is_list && !is_string && !is_complex; }
    [[nodiscard]] bool vector() const { return is_list && rows == 0U; }
    void assign_complex(double real, double imaginary) {
        clear();
        is_complex = true;
        count = 2U;
        items[0] = real;
        items[1] = imaginary;
    }
    static Value complex(double real, double imaginary) {
        Value result;
        result.is_complex = true;
        result.count = 2U;
        result.items[0] = real;
        result.items[1] = imaginary;
        return result;
    }

    static Value text(const std::string_view value) {
        Value result;
        result.is_string = true;
        result.count = 0U;
        result.string_size = static_cast<std::uint8_t>(value.size());
        for (std::size_t index = 0U; index < value.size(); ++index)
            result.string[index] = value[index];
        return result;
    }
};

struct Variable {
    std::array<char, maximum_variable_name_bytes + 1U> name{};
    std::uint8_t name_size{};
    Value value{};
};

struct State {
    std::array<Variable, maximum_variables> variables{};
    std::uint8_t variable_count{};
    Value ans{};
    bool ans_set{};
    enum class AngleMode : std::uint8_t { degrees, radians } angle_mode{AngleMode::degrees};
    bool complex_mode{};
    // Runtime service binding, deliberately omitted from serialized variables.
    void* random_context{};
    bool (*random_bits)(void*, std::uint64_t&){};
};

inline void reset_state(State& state) {
    // Aggregate assignment can materialize a full State on the Arm stack.
    state.variable_count = 0U;
    state.ans.clear();
    state.ans_set = false;
    state.angle_mode = State::AngleMode::degrees;
    state.complex_mode = false;
    for (Variable& variable : state.variables) {
        variable.name.fill('\0');
        variable.name_size = 0U;
        variable.value.clear();
    }
}

inline char normalized_name_character(const char value) {
    return value >= 'a' && value <= 'z' ? static_cast<char>(value - ('a' - 'A')) : value;
}

inline bool valid_variable_name(const std::string_view name) {
    if (name.empty() || name.size() > maximum_variable_name_bytes) return false;
    const auto first = static_cast<unsigned char>(name.front());
    if (!((first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z') || first == '_'))
        return false;
    for (const unsigned char character : name)
        if (!((character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z') ||
              (character >= '0' && character <= '9') || character == '_'))
            return false;
    return true;
}

inline bool variable_names_equal(const std::string_view left, const std::string_view right) {
    if (left.size() != right.size()) return false;
    for (std::size_t index = 0U; index < left.size(); ++index)
        if (normalized_name_character(left[index]) != normalized_name_character(right[index]))
            return false;
    return true;
}

inline std::size_t find_variable_index(const State& state, const std::string_view name) {
    for (std::size_t index = 0U; index < state.variable_count; ++index)
        if (variable_names_equal(
                name, {state.variables[index].name.data(), state.variables[index].name_size}))
            return index;
    return maximum_variables;
}

inline const Value* find_variable(const State& state, const std::string_view name) {
    const std::size_t index = find_variable_index(state, name);
    return index == maximum_variables ? nullptr : &state.variables[index].value;
}

inline Value* find_variable(State& state, const std::string_view name) {
    const std::size_t index = find_variable_index(state, name);
    return index == maximum_variables ? nullptr : &state.variables[index].value;
}

inline Error set_variable(State& state, const std::string_view name, const Value& value) {
    if (!valid_variable_name(name) || variable_names_equal(name, "ANS") ||
        variable_names_equal(name, "PI") || variable_names_equal(name, "EULER") ||
        variable_names_equal(name, "I"))
        return Error::unknown_name;
    std::size_t index = find_variable_index(state, name);
    if (index == maximum_variables) {
        if (state.variable_count == maximum_variables) return Error::range;
        index = state.variable_count++;
        state.variables[index] = {};
        state.variables[index].name_size = static_cast<std::uint8_t>(name.size());
        for (std::size_t byte = 0U; byte < name.size(); ++byte)
            state.variables[index].name[byte] = name[byte];
    }
    state.variables[index].value = value;
    return Error::none;
}

inline bool erase_variable(State& state, const std::size_t index) {
    if (index >= state.variable_count) return false;
    for (std::size_t next = index + 1U; next < state.variable_count; ++next)
        state.variables[next - 1U] = state.variables[next];
    state.variables[--state.variable_count] = {};
    return true;
}

inline Error set_list_cell(State& state, const std::string_view name, const std::size_t row,
                           const double value) {
    if (row >= maximum_list_items || value != value || value <= -1.0e100 || value >= 1.0e100)
        return Error::range;
    Value* list = find_variable(state, name);
    if (list != nullptr && !list->vector()) return Error::type;
    const std::size_t count = list != nullptr && list->vector() ? list->count : 0U;
    if (row > count) return Error::list_size;
    if (list == nullptr || !list->is_list || list->is_string) {
        Value empty;
        empty.is_list = true;
        empty.count = 0U;
        const Error stored = set_variable(state, name, empty);
        if (stored != Error::none) return stored;
        list = find_variable(state, name);
    }
    if (list == nullptr) return Error::range;
    list->items[row] = value;
    if (row == list->count) ++list->count;
    return Error::none;
}

inline bool erase_list_cell(State& state, const std::string_view name, const std::size_t row) {
    const std::size_t variable = find_variable_index(state, name);
    if (variable == maximum_variables) return false;
    Value& list = state.variables[variable].value;
    if (!list.vector() || row >= list.count) return false;
    for (std::size_t next = row + 1U; next < list.count; ++next)
        list.items[next - 1U] = list.items[next];
    --list.count;
    return list.count == 0U ? erase_variable(state, variable) : true;
}

struct OneVarStats {
    std::uint8_t count{};
    double sum{};
    double mean{};
    double sample_deviation{};
    double population_deviation{};
    double minimum{};
    double first_quartile{};
    double median{};
    double third_quartile{};
    double maximum{};
};

struct LinearRegression {
    std::uint8_t count{};
    double slope{};
    double intercept{};
    double correlation{};
    double r_squared{};
};

inline Error one_var_stats(const Value& value, OneVarStats& output);
inline Error linear_regression(const Value& x, const Value& y, LinearRegression& output);

namespace detail {

inline char upper(const char value) {
    return value >= 'a' && value <= 'z' ? static_cast<char>(value - ('a' - 'A')) : value;
}

inline bool alpha(const char value) {
    const char normalized = upper(value);
    return normalized >= 'A' && normalized <= 'Z';
}

inline bool digit(const char value) { return value >= '0' && value <= '9'; }
inline bool name_start(const char value) { return alpha(value) || value == '_'; }
inline bool name_continue(const char value) { return name_start(value) || digit(value); }

inline bool same_name(const std::string_view left, const std::string_view right) {
    if (left.size() != right.size()) return false;
    for (std::size_t index = 0U; index < left.size(); ++index)
        if (upper(left[index]) != upper(right[index])) return false;
    return true;
}

inline bool finite(const double value) {
    return value == value && value > -1.0e100 && value < 1.0e100;
}

inline bool utf8_sequence(const std::string_view text, const std::size_t position,
                          std::size_t& bytes) {
    const auto first = static_cast<std::uint8_t>(text[position]);
    if (first < 0x80U) {
        bytes = 1U;
        return first >= 0x20U;
    }
    if (first >= 0xc2U && first <= 0xdfU)
        bytes = 2U;
    else if (first >= 0xe0U && first <= 0xefU)
        bytes = 3U;
    else if (first >= 0xf0U && first <= 0xf4U)
        bytes = 4U;
    else
        return false;
    if (position + bytes > text.size()) return false;
    for (std::size_t index = 1U; index < bytes; ++index)
        if ((static_cast<std::uint8_t>(text[position + index]) & 0xc0U) != 0x80U) return false;
    const auto second = static_cast<std::uint8_t>(text[position + 1U]);
    if ((first == 0xe0U && second < 0xa0U) || (first == 0xedU && second >= 0xa0U) ||
        (first == 0xf0U && second < 0x90U) || (first == 0xf4U && second >= 0x90U))
        return false;
    return true;
}

inline bool valid_utf8_text(const std::string_view text, std::size_t* characters = nullptr) {
    std::size_t count{};
    for (std::size_t position = 0U; position < text.size();) {
        std::size_t bytes{};
        if (!utf8_sequence(text, position, bytes)) return false;
        position += bytes;
        ++count;
    }
    if (characters != nullptr) *characters = count;
    return true;
}

inline bool utf8_byte_range(const std::string_view text, const std::size_t first_character,
                            const std::size_t character_count, std::size_t& begin,
                            std::size_t& end) {
    std::size_t character{};
    begin = end = text.size();
    for (std::size_t position = 0U; position < text.size();) {
        if (character == first_character) begin = position;
        if (character == first_character + character_count) {
            end = position;
            return true;
        }
        std::size_t bytes{};
        if (!utf8_sequence(text, position, bytes)) return false;
        position += bytes;
        ++character;
    }
    if (character == first_character) begin = text.size();
    if (character == first_character + character_count) end = text.size();
    return begin != text.size() || (first_character == character && character_count == 0U);
}

constexpr double pi = 3.14159265358979323846;
constexpr double half_pi = pi / 2.0;
constexpr double quarter_pi = pi / 4.0;
constexpr double two_pi = pi * 2.0;
constexpr double euler = 2.71828182845904523536;
constexpr double ln2 = 0.69314718055994530942;

inline double absolute(const double value) { return value < 0.0 ? -value : value; }

inline bool integer_value(const double value, std::int64_t& integer) {
    if (!finite(value) || absolute(value) > 9.0e15) return false;
    integer = static_cast<std::int64_t>(value);
    return value == static_cast<double>(integer);
}

inline Error square_root(const double value, double& output) {
    if (!finite(value) || value < 0.0) return Error::range;
    output = math::sqrt(value);
    return finite(output) ? Error::none : Error::range;
}

inline Error natural_log(const double value, double& output) {
    if (!finite(value) || value <= 0.0) return Error::range;
    output = math::log(value);
    return finite(output) ? Error::none : Error::range;
}

inline Error exponential(const double value, double& output) {
    if (!finite(value)) return Error::range;
    output = math::exp(value);
    return finite(output) ? Error::none : Error::range;
}

inline Error power_value(const double base, const double exponent, double& output) {
    if (!finite(base) || !finite(exponent)) return Error::range;
    if (base == 0.0 && exponent < 0.0) return Error::divide_by_zero;
    output = math::pow(base, exponent);
    return finite(output) ? Error::none : Error::range;
}

inline Error sine(double value, double& output) {
    if (!finite(value)) return Error::range;
    output = math::sin(value);
    return Error::none;
}

inline Error cosine(const double value, double& output) {
    if (!finite(value)) return Error::range;
    output = math::cos(value);
    return Error::none;
}

inline Error arctangent(const double value, double& output) {
    if (!finite(value)) return Error::range;
    output = math::atan(value);
    return Error::none;
}

inline Error factorial(const double value, double& output) {
    std::int64_t integer{};
    if (!integer_value(value, integer) || integer < 0 || integer > 69) return Error::range;
    output = 1.0;
    for (std::int64_t factor = 2; factor <= integer; ++factor)
        output *= static_cast<double>(factor);
    return finite(output) ? Error::none : Error::range;
}

inline Error apply_unary(const Value& input, Value& output, Error (*operation)(double, double&)) {
    if (input.is_string || input.is_complex || input.rows != 0U) return Error::type;
    output = input;
    for (std::size_t index = 0U; index < input.count; ++index) {
        const Error result = operation(input.items[index], output.items[index]);
        if (result != Error::none) return result;
    }
    return Error::none;
}

inline Error complex_binary(char operation, const Value& left, const Value& right, Value& output) {
    if (left.is_list || right.is_list || left.is_string || right.is_string) return Error::type;
    const double a = left.items[0], b = left.is_complex ? left.items[1] : 0.0;
    const double c = right.items[0], d = right.is_complex ? right.items[1] : 0.0;
    double real{}, imaginary{};
    if (operation == '+') {
        real = a + c;
        imaginary = b + d;
    } else if (operation == '-') {
        real = a - c;
        imaginary = b - d;
    } else if (operation == '*') {
        real = a * c - b * d;
        imaginary = a * d + b * c;
    } else if (operation == '/') {
        if (c == 0.0 && d == 0.0) return Error::divide_by_zero;
        if (absolute(c) >= absolute(d)) {
            const double ratio = d / c, denominator = c + d * ratio;
            real = (a + b * ratio) / denominator;
            imaginary = (b - a * ratio) / denominator;
        } else {
            const double ratio = c / d, denominator = d + c * ratio;
            real = (a * ratio + b) / denominator;
            imaginary = (b * ratio - a) / denominator;
        }
    } else if (operation == '^') {
        if (a == 0.0 && b == 0.0) {
            if (d != 0.0 || c < 0.0) return Error::range;
            real = c == 0.0 ? 1.0 : 0.0;
        } else {
            const double logarithm = math::log(math::hypot(a, b)), angle = math::atan2(b, a);
            const double radius = math::exp(c * logarithm - d * angle);
            const double phase = d * logarithm + c * angle;
            real = radius * math::cos(phase);
            imaginary = radius * math::sin(phase);
        }
    } else
        return Error::type;
    if (!finite(real) || !finite(imaginary)) return Error::range;
    output.assign_complex(real, imaginary);
    return Error::none;
}

inline Error matrix_reduce(const Value& input, Value& output, bool inverse,
                           double* determinant = nullptr) {
    if (input.rows == 0U || (inverse && input.rows != input.columns) ||
        (determinant != nullptr && input.rows != input.columns))
        return Error::type;
    constexpr std::size_t stride = 10U;
    std::array<double, 50U> work{};
    const std::size_t rows = input.rows, columns = input.columns;
    double scale{};
    for (std::size_t r = 0; r < rows; ++r) {
        for (std::size_t c = 0; c < columns; ++c) {
            work[r * stride + c] = input.items[r * columns + c];
            if (absolute(work[r * stride + c]) > scale) scale = absolute(work[r * stride + c]);
        }
        if (inverse) work[r * stride + columns + r] = 1.0;
    }
    double det = 1.0;
    std::size_t pivot_row{};
    for (std::size_t c = 0; c < columns && pivot_row < rows; ++c) {
        std::size_t pivot = pivot_row;
        for (std::size_t r = pivot_row + 1U; r < rows; ++r)
            if (absolute(work[r * stride + c]) > absolute(work[pivot * stride + c])) pivot = r;
        if (absolute(work[pivot * stride + c]) <= scale * 1.0e-13) {
            if (inverse) return Error::range;
            det = 0.0;
            continue;
        }
        if (pivot != pivot_row) {
            for (std::size_t j = 0; j < (inverse ? columns * 2U : columns); ++j) {
                const double swap = work[pivot * stride + j];
                work[pivot * stride + j] = work[pivot_row * stride + j];
                work[pivot_row * stride + j] = swap;
            }
            det = -det;
        }
        const double divisor = work[pivot_row * stride + c];
        det *= divisor;
        for (std::size_t j = 0; j < (inverse ? columns * 2U : columns); ++j)
            work[pivot_row * stride + j] /= divisor;
        for (std::size_t r = 0; r < rows; ++r) {
            if (r == pivot_row) continue;
            const double factor = work[r * stride + c];
            for (std::size_t j = 0; j < (inverse ? columns * 2U : columns); ++j)
                work[r * stride + j] -= factor * work[pivot_row * stride + j];
        }
        ++pivot_row;
    }
    if (determinant != nullptr) {
        *determinant = det;
        return finite(det) ? Error::none : Error::range;
    }
    output = input;
    for (std::size_t r = 0; r < rows; ++r)
        for (std::size_t c = 0; c < columns; ++c) {
            const double value = work[r * stride + c + (inverse ? columns : 0U)];
            if (!finite(value)) return Error::range;
            output.items[r * columns + c] = value;
        }
    return Error::none;
}

inline Error matrix_binary(char operation, const Value& left, const Value& right, Value& output) {
    if (left.is_string || right.is_string || left.is_complex || right.is_complex ||
        (left.is_list && left.rows == 0U) || (right.is_list && right.rows == 0U))
        return Error::type;
    if (operation == '^' && left.rows != 0U && right.scalar_real()) {
        std::int64_t exponent{};
        if (left.rows != left.columns || !integer_value(right.items[0], exponent) ||
            exponent < -32 || exponent > 32)
            return Error::range;
        Value base = left;
        if (exponent < 0) {
            const auto error = matrix_reduce(left, base, true);
            if (error != Error::none) return error;
            exponent = -exponent;
        }
        output.clear();
        output.is_list = true;
        output.rows = output.columns = left.rows;
        output.count = left.count;
        for (std::size_t i = 0; i < output.rows; ++i) output.items[i * output.columns + i] = 1.0;
        std::array<double, 25> product{};
        for (std::int64_t n = 0; n < exponent; ++n) {
            for (std::size_t r = 0; r < output.rows; ++r)
                for (std::size_t c = 0; c < output.columns; ++c) {
                    double sum{};
                    for (std::size_t k = 0; k < output.columns; ++k)
                        sum += output.items[r * output.columns + k] *
                               base.items[k * output.columns + c];
                    if (!finite(sum)) return Error::range;
                    product[r * output.columns + c] = sum;
                }
            for (std::size_t i = 0; i < output.count; ++i) output.items[i] = product[i];
        }
        return Error::none;
    }
    if (left.rows != 0U && right.rows != 0U && operation == '*') {
        if (left.columns != right.rows) return Error::list_size;
        output.clear();
        output.is_list = true;
        output.rows = left.rows;
        output.columns = right.columns;
        output.count = static_cast<std::uint8_t>(output.rows * output.columns);
        for (std::size_t r = 0; r < output.rows; ++r)
            for (std::size_t c = 0; c < output.columns; ++c) {
                double sum{};
                for (std::size_t k = 0; k < left.columns; ++k)
                    sum += left.items[r * left.columns + k] * right.items[k * right.columns + c];
                if (!finite(sum)) return Error::range;
                output.items[r * output.columns + c] = sum;
            }
        return Error::none;
    }
    const bool both = left.rows != 0U && right.rows != 0U;
    if (both && (left.rows != right.rows || left.columns != right.columns)) return Error::list_size;
    if (both ? (operation != '+' && operation != '-')
             : (operation != '*' && !(operation == '/' && left.rows != 0U)))
        return Error::type;
    output = left.rows != 0U ? left : right;
    for (std::size_t i = 0; i < output.count; ++i) {
        const double a = left.items[left.rows != 0U ? i : 0U];
        const double b = right.items[right.rows != 0U ? i : 0U];
        if (operation == '/' && b == 0.0) return Error::divide_by_zero;
        const double value = operation == '+'   ? a + b
                             : operation == '-' ? a - b
                             : operation == '*' ? a * b
                                                : a / b;
        if (!finite(value)) return Error::range;
        output.items[i] = value;
    }
    return Error::none;
}

inline Error apply_binary(const char operation, const Value& left, const Value& right,
                          Value& output) {
    if (left.rows != 0U || right.rows != 0U) return matrix_binary(operation, left, right, output);
    if (left.is_complex || right.is_complex) return complex_binary(operation, left, right, output);
    if (left.is_string || right.is_string) {
        if (operation != '+' || !left.is_string || !right.is_string) return Error::type;
        const std::size_t combined = static_cast<std::size_t>(left.string_size) + right.string_size;
        if (combined > maximum_string_bytes) return Error::range;
        output = Value::text({left.string.data(), left.string_size});
        for (std::size_t index = 0U; index < right.string_size; ++index)
            output.string[output.string_size + index] = right.string[index];
        output.string_size = static_cast<std::uint8_t>(combined);
        output.string[combined] = '\0';
        return Error::none;
    }
    if (left.is_list && right.is_list && left.count != right.count) return Error::list_size;
    output.is_list = left.is_list || right.is_list;
    output.count = output.is_list ? (left.is_list ? left.count : right.count) : 1U;
    for (std::size_t index = 0U; index < output.count; ++index) {
        const double a = left.items[left.is_list ? index : 0U];
        const double b = right.items[right.is_list ? index : 0U];
        double value{};
        if (operation == '+')
            value = a + b;
        else if (operation == '-')
            value = a - b;
        else if (operation == '*')
            value = a * b;
        else if (operation == '/') {
            if (b == 0.0) return Error::divide_by_zero;
            value = a / b;
        } else if (operation == '^') {
            const Error result = power_value(a, b, value);
            if (result != Error::none) return result;
        } else
            return Error::syntax;
        if (!finite(value)) return Error::range;
        output.items[index] = value;
    }
    return Error::none;
}

inline Error extended_function(std::string_view name, const Value& a, const Value* b,
                               const Value* c, const State& state, Value& output) {
    auto scalar = [&](double value) {
        if (!finite(value)) return Error::range;
        output.assign_scalar(value);
        return Error::none;
    };
    if (same_name(name, "COMPLEX") || same_name(name, "POLAR")) {
        if (!a.scalar_real() || b == nullptr || !b->scalar_real() || c != nullptr)
            return Error::type;
        double real = a.items[0], imaginary = b->items[0];
        if (same_name(name, "POLAR")) {
            const double angle =
                imaginary * (state.angle_mode == State::AngleMode::degrees ? pi / 180.0 : 1.0);
            imaginary = real * math::sin(angle);
            real *= math::cos(angle);
        }
        output.assign_complex(real, imaginary);
        return Error::none;
    }
    if (same_name(name, "RE") || same_name(name, "IM") || same_name(name, "CONJ") ||
        same_name(name, "ARG")) {
        if (a.is_list || a.is_string || b != nullptr) return Error::type;
        const double real = a.items[0], imaginary = a.is_complex ? a.items[1] : 0.0;
        if (same_name(name, "RE")) return scalar(real);
        if (same_name(name, "IM")) return scalar(imaginary);
        if (same_name(name, "ARG")) {
            if (real == 0.0 && imaginary == 0.0) return Error::range;
            return scalar(math::atan2(imaginary, real) *
                          (state.angle_mode == State::AngleMode::degrees ? 180.0 / pi : 1.0));
        }
        output.assign_complex(real, -imaginary);
        return Error::none;
    }
    if (b == nullptr &&
        (a.is_complex ||
         (state.complex_mode && a.scalar_real() && a.items[0] < 0.0 &&
          (same_name(name, "SQRT") || same_name(name, "LN") || same_name(name, "LOG"))))) {
        const double real = a.items[0], imaginary = a.is_complex ? a.items[1] : 0.0;
        const double radius = math::hypot(real, imaginary);
        double re{}, im{};
        if (same_name(name, "ABS") || same_name(name, "NORM")) return scalar(radius);
        if (same_name(name, "SQRT")) {
            re = math::sqrt((radius + real) * 0.5);
            im = math::sqrt((radius - real) * 0.5) * (imaginary < 0.0 ? -1.0 : 1.0);
        } else if (same_name(name, "LN") || same_name(name, "LOG")) {
            if (radius == 0.0) return Error::range;
            re = math::log(radius);
            im = math::atan2(imaginary, real);
            if (same_name(name, "LOG")) {
                re /= math::log(10.0);
                im /= math::log(10.0);
            }
        } else if (same_name(name, "EXP")) {
            re = math::exp(real) * math::cos(imaginary);
            im = math::exp(real) * math::sin(imaginary);
        } else if (same_name(name, "SIN") || same_name(name, "COS")) {
            // Analytic complex trigonometry uses radians, independent of real angle mode.
            re = same_name(name, "SIN") ? math::sin(real) * math::cosh(imaginary)
                                        : math::cos(real) * math::cosh(imaginary);
            im = same_name(name, "SIN") ? math::cos(real) * math::sinh(imaginary)
                                        : -math::sin(real) * math::sinh(imaginary);
        } else
            return Error::type;
        if (!finite(re) || !finite(im)) return Error::range;
        output.assign_complex(re, im);
        return Error::none;
    }
    if (same_name(name, "MAT")) {
        if (!a.scalar_real() || b == nullptr || !b->scalar_real() || c == nullptr || !c->vector())
            return Error::type;
        std::int64_t rows{}, columns{};
        if (!integer_value(a.items[0], rows) || !integer_value(b->items[0], columns) || rows < 1 ||
            rows > 5 || columns < 1 || columns > 5 || rows * columns != c->count)
            return Error::list_size;
        output = *c;
        output.rows = static_cast<std::uint8_t>(rows);
        output.columns = static_cast<std::uint8_t>(columns);
        return Error::none;
    }
    if (same_name(name, "IDENTITY")) {
        std::int64_t n{};
        if (!a.scalar_real() || b != nullptr) return Error::type;
        if (!integer_value(a.items[0], n) || n < 1 || n > 5) return Error::range;
        output.clear();
        output.is_list = true;
        output.rows = output.columns = static_cast<std::uint8_t>(n);
        output.count = static_cast<std::uint8_t>(n * n);
        for (std::size_t i = 0; i < output.rows; ++i) output.items[i * output.columns + i] = 1.0;
        return Error::none;
    }
    if (same_name(name, "DET") || same_name(name, "INV") || same_name(name, "RREF") ||
        same_name(name, "TRANSPOSE") || same_name(name, "ROWS") || same_name(name, "COLS")) {
        if (a.rows == 0U || b != nullptr) return Error::type;
        if (same_name(name, "ROWS")) return scalar(a.rows);
        if (same_name(name, "COLS")) return scalar(a.columns);
        if (same_name(name, "TRANSPOSE")) {
            output = a;
            output.rows = a.columns;
            output.columns = a.rows;
            for (std::size_t r = 0; r < a.rows; ++r)
                for (std::size_t column = 0; column < a.columns; ++column)
                    output.items[column * a.rows + r] = a.items[r * a.columns + column];
            return Error::none;
        }
        if (same_name(name, "DET")) {
            double determinant{};
            const Error result = matrix_reduce(a, output, false, &determinant);
            return result == Error::none ? scalar(determinant) : result;
        }
        return matrix_reduce(a, output, same_name(name, "INV"));
    }
    if (same_name(name, "GET")) {
        if (!a.is_list || b == nullptr || !b->scalar_real()) return Error::type;
        std::int64_t row{}, column = 1;
        if (!integer_value(b->items[0], row)) return Error::range;
        if (a.rows != 0U) {
            if (c == nullptr || !c->scalar_real() || !integer_value(c->items[0], column))
                return Error::type;
            if (row < 1 || row > a.rows || column < 1 || column > a.columns) return Error::range;
            return scalar(a.items[static_cast<std::size_t>((row - 1) * a.columns + column - 1)]);
        }
        if (c != nullptr || row < 1 || row > a.count) return Error::range;
        return scalar(a.items[static_cast<std::size_t>(row - 1)]);
    }
    if (same_name(name, "SEQ")) {
        if (!a.scalar_real() || b == nullptr || !b->scalar_real() || c == nullptr ||
            !c->scalar_real())
            return Error::type;
        std::int64_t count{};
        if (!integer_value(c->items[0], count) || count < 1 ||
            count > static_cast<std::int64_t>(maximum_list_items))
            return Error::range;
        output.clear();
        output.is_list = true;
        output.count = static_cast<std::uint8_t>(count);
        for (std::size_t i = 0; i < output.count; ++i) {
            output.items[i] = a.items[0] + static_cast<double>(i) * b->items[0];
            if (!finite(output.items[i])) return Error::range;
        }
        return Error::none;
    }
    if (same_name(name, "CUMSUM") || same_name(name, "DIFF") || same_name(name, "PRODUCT")) {
        if (!a.vector() || b != nullptr) return Error::type;
        if (same_name(name, "DIFF") && a.count < 2U) return Error::list_size;
        output = a;
        double total = same_name(name, "PRODUCT") ? 1.0 : 0.0;
        if (same_name(name, "DIFF")) --output.count;
        for (std::size_t i = 0; i < output.count; ++i) {
            if (same_name(name, "DIFF"))
                total = a.items[i + 1U] - a.items[i];
            else if (same_name(name, "PRODUCT"))
                total *= a.items[i];
            else
                total += a.items[i];
            if (!finite(total)) return Error::range;
            output.items[i] = total;
        }
        return same_name(name, "PRODUCT") ? scalar(total) : Error::none;
    }
    if (same_name(name, "APPEND")) {
        if (!a.vector() || b == nullptr || (!b->vector() && !b->scalar_real()) || c != nullptr)
            return Error::type;
        if (a.count + b->count > maximum_list_items) return Error::list_size;
        output = a;
        for (std::size_t i = 0; i < b->count; ++i) output.items[output.count++] = b->items[i];
        return Error::none;
    }
    if (!a.scalar_real()) return Error::unknown_name;
    const double x = a.items[0];
    if (b == nullptr) {
        if (same_name(name, "SINH")) return scalar(math::sinh(x));
        if (same_name(name, "COSH")) return scalar(math::cosh(x));
        if (same_name(name, "TANH")) return scalar(math::tanh(x));
        if (same_name(name, "SIGN")) return scalar(x > 0.0 ? 1.0 : x < 0.0 ? -1.0 : 0.0);
        if (same_name(name, "RAD")) return scalar(x * pi / 180.0);
        if (same_name(name, "DEG")) return scalar(x * 180.0 / pi);
        if (same_name(name, "TRUNC")) return scalar(math::trunc(x));
    }
    if (same_name(name, "ROUND") && b != nullptr) {
        std::int64_t places{};
        if (!b->scalar_real() || c != nullptr || !integer_value(b->items[0], places) ||
            places < -12 || places > 12)
            return Error::range;
        const double scale = math::pow(10.0, static_cast<double>(places));
        return scalar(math::round(x * scale) / scale);
    }
    if (same_name(name, "MOD") || same_name(name, "ATAN2")) {
        if (b == nullptr || !b->scalar_real() || c != nullptr) return Error::type;
        if (same_name(name, "MOD"))
            return b->items[0] == 0.0 ? Error::divide_by_zero : scalar(math::fmod(x, b->items[0]));
        if (x == 0.0 && b->items[0] == 0.0) return Error::range;
        return scalar(math::atan2(x, b->items[0]) *
                      (state.angle_mode == State::AngleMode::degrees ? 180.0 / pi : 1.0));
    }
    if (same_name(name, "NORMALPDF") || same_name(name, "NORMALCDF") ||
        same_name(name, "INVNORM")) {
        if ((b == nullptr) != (c == nullptr) ||
            (b != nullptr && (!b->scalar_real() || !c->scalar_real())))
            return Error::type;
        const double mean = b == nullptr ? 0.0 : b->items[0], sd = c == nullptr ? 1.0 : c->items[0];
        if (sd <= 0.0) return Error::range;
        if (same_name(name, "INVNORM")) {
            if (x <= 0.0 || x >= 1.0) return Error::range;
            double low = -38.0, high = 38.0;
            for (unsigned i = 0; i < 80U; ++i) {
                const double mid = (low + high) * 0.5;
                if (0.5 * math::erfc(-mid / math::sqrt(2.0)) < x)
                    low = mid;
                else
                    high = mid;
            }
            return scalar(mean + sd * (low + high) * 0.5);
        }
        const double z = (x - mean) / sd;
        return scalar(same_name(name, "NORMALPDF")
                          ? math::exp(-0.5 * z * z) / (sd * math::sqrt(two_pi))
                          : 0.5 * math::erfc(-z / math::sqrt(2.0)));
    }
    if (same_name(name, "BINOMPDF") || same_name(name, "BINOMCDF")) {
        std::int64_t n{}, k{};
        if (b == nullptr || c == nullptr || !b->scalar_real() || !c->scalar_real())
            return Error::type;
        const double p = b->items[0];
        if (!integer_value(x, n) || !integer_value(c->items[0], k) || n < 0 || n > 1000 ||
            p < 0.0 || p > 1.0)
            return Error::range;
        if (k < 0) return scalar(0.0);
        if (k > n) return scalar(same_name(name, "BINOMCDF") ? 1.0 : 0.0);
        if (p == 0.0) return scalar(same_name(name, "BINOMCDF") || k == 0 ? 1.0 : 0.0);
        if (p == 1.0) return scalar(k == n ? 1.0 : 0.0);
        double total{};
        for (std::int64_t i = same_name(name, "BINOMCDF") ? 0 : k; i <= k; ++i)
            total += math::exp(math::lgamma(x + 1.0) - math::lgamma(static_cast<double>(i) + 1.0) -
                               math::lgamma(x - static_cast<double>(i) + 1.0) +
                               static_cast<double>(i) * math::log(p) +
                               (x - static_cast<double>(i)) * math::log(1.0 - p));
        return scalar(total > 1.0 ? 1.0 : total);
    }
    if (same_name(name, "POISSONPDF") || same_name(name, "POISSONCDF")) {
        std::int64_t k{};
        if (b == nullptr || !b->scalar_real() || c != nullptr) return Error::type;
        if (x < 0.0 || x > 1000.0 || !integer_value(b->items[0], k) || k > 10000)
            return Error::range;
        if (k < 0) return scalar(0.0);
        if (x == 0.0) return scalar(same_name(name, "POISSONCDF") || k == 0 ? 1.0 : 0.0);
        double total{};
        for (std::int64_t i = same_name(name, "POISSONCDF") ? 0 : k; i <= k; ++i)
            total += math::exp(-x + static_cast<double>(i) * math::log(x) -
                               math::lgamma(static_cast<double>(i) + 1.0));
        return scalar(total > 1.0 ? 1.0 : total);
    }
    return Error::unknown_name;
}

class Parser final {
   public:
    Parser(const std::string_view text, const State& state, const std::string_view local_name = {},
           const Value* local_value = nullptr)
        : text_(text), state_(state), local_name_(local_name), local_value_(local_value) {}

    Error parse(Value& output) {
        skip();
        const std::size_t start = position_;
        const auto name = identifier();
        if (!name.empty()) {
            skip();
            if (take('=')) {
                assignment_name_ = name;
                Error result = expression(output);
                skip();
                if (result == Error::none && position_ != text_.size()) result = Error::syntax;
                return result;
            }
        }
        position_ = start;
        Error result = expression(output);
        skip();
        if (result == Error::none && position_ != text_.size()) result = Error::syntax;
        return result;
    }

    [[nodiscard]] std::string_view assignment_name() const { return assignment_name_; }

   private:
    // List-capable Values are large. Keep recursive temporaries in one bounded
    // workspace instead of multiplying them across every parser stack frame.
    struct ScratchValue {
        Parser& parser;
        Value* value{};
        explicit ScratchValue(Parser& owner, bool needed = true) : parser(owner) {
            if (needed && parser.scratch_used_ < parser.scratch_.size()) {
                value = &parser.scratch_[parser.scratch_used_++];
                value->clear();
            }
        }
        ~ScratchValue() {
            if (value != nullptr) --parser.scratch_used_;
        }
        ScratchValue(const ScratchValue&) = delete;
        ScratchValue& operator=(const ScratchValue&) = delete;
    };

    static Error combine(char operation, Value& left, const Value& right) {
        Value combined;
        const Error result = apply_binary(operation, left, right, combined);
        if (result == Error::none) left = combined;
        return result;
    }

    void skip() {
        while (position_ < text_.size() && (text_[position_] == ' ' || text_[position_] == '\t'))
            ++position_;
    }

    bool take(const char value) {
        skip();
        if (position_ >= text_.size() || text_[position_] != value) return false;
        ++position_;
        return true;
    }

    // Only close a successfully parsed group at end of input. Recursive
    // parsing supplies the required closing order without rewriting the input
    // or guessing a missing delimiter in the middle of an expression.
    bool close_group(const char value) {
        return take(value) || position_ == text_.size();
    }

    std::string_view identifier() {
        skip();
        const std::size_t start = position_;
        if (position_ >= text_.size() || !name_start(text_[position_])) return {};
        ++position_;
        while (position_ < text_.size() && name_continue(text_[position_])) ++position_;
        return {text_.data() + start, position_ - start};
    }

    Error expression(Value& output) {
        Error result = term(output);
        while (result == Error::none) {
            skip();
            if (position_ >= text_.size() || (text_[position_] != '+' && text_[position_] != '-'))
                break;
            const char operation = text_[position_++];
            ScratchValue right(*this);
            if (right.value == nullptr) return Error::expression_limit;
            result = term(*right.value);
            if (result == Error::none) {
                result = combine(operation, output, *right.value);
            }
        }
        return result;
    }

    Error term(Value& output) {
        Error result = unary(output);
        while (result == Error::none) {
            skip();
            if (position_ >= text_.size()) break;
            char operation = text_[position_];
            if (operation == '*' || operation == '/')
                ++position_;
            else if (operation == '(' || operation == '{' || operation == '[' ||
                     name_start(operation))
                operation = '*';
            else
                break;
            ScratchValue right(*this);
            if (right.value == nullptr) return Error::expression_limit;
            result = unary(*right.value);
            if (result == Error::none) {
                result = combine(operation, output, *right.value);
            }
        }
        return result;
    }

    Error power(Value& output) {
        Error result = postfix(output);
        if (result == Error::none && take('^')) {
            ScratchValue right(*this);
            if (right.value == nullptr) return Error::expression_limit;
            result = unary(*right.value);
            if (result == Error::none) {
                if (state_.complex_mode && output.scalar_real() && output.items[0] < 0.0 &&
                    right.value->scalar_real() &&
                    math::trunc(right.value->items[0]) != right.value->items[0])
                    output.assign_complex(output.items[0], 0.0);
                result = combine('^', output, *right.value);
            }
        }
        return result;
    }

    Error unary(Value& output) {
        if (depth_ >= 16U) return Error::expression_limit;
        struct DepthGuard {
            std::size_t& depth;
            explicit DepthGuard(std::size_t& value) : depth(value) { ++depth; }
            ~DepthGuard() { --depth; }
        } guard(depth_);
        if (take('+')) return unary(output);
        if (take('-')) {
            const Error result = unary(output);
            if (result != Error::none) return result;
            if (output.is_string) return Error::type;
            for (std::size_t index = 0U; index < output.count; ++index)
                output.items[index] = -output.items[index];
            return Error::none;
        }
        return power(output);
    }

    Error postfix(Value& output) {
        Error result = primary(output);
        while (result == Error::none) {
            if (take('!')) {
                result = apply_unary(output, output, factorial);
            } else if (take('%')) {
                if (output.is_string) return Error::type;
                for (std::size_t index = 0U; index < output.count; ++index)
                    output.items[index] /= 100.0;
            } else
                break;
        }
        return result;
    }

    Error primary(Value& output) {
        skip();
        if (position_ < text_.size() && text_[position_] == '"') return string_literal(output);
        if (take('(')) {
            const Error result = expression(output);
            if (result != Error::none) return result;
            return close_group(')') ? Error::none : Error::syntax;
        }
        if (take('{') || take('[')) {
            const char closing = text_[position_ - 1U] == '{' ? '}' : ']';
            output.clear();
            output.is_list = true;
            output.count = 0U;
            if (take(closing)) return Error::list_size;
            while (output.count < maximum_list_items) {
                ScratchValue item(*this);
                if (item.value == nullptr) return Error::expression_limit;
                const Error result = expression(*item.value);
                if (result != Error::none) return result;
                if (item.value->is_string || item.value->is_complex || item.value->rows != 0U)
                    return Error::type;
                if (item.value->is_list) {
                    if (item.value->count > 5U || output.rows >= 5U ||
                        (output.rows == 0U && output.count != 0U) ||
                        (output.rows != 0U && output.columns != item.value->count))
                        return Error::list_size;
                    output.columns = item.value->count;
                    ++output.rows;
                    for (std::size_t i = 0; i < item.value->count; ++i)
                        output.items[output.count++] = item.value->items[i];
                } else {
                    if (output.rows != 0U) return Error::type;
                    output.items[output.count++] = item.value->items[0];
                }
                if (close_group(closing)) return output.count == 0U ? Error::list_size : Error::none;
                if (!take(',')) return Error::syntax;
            }
            return Error::list_size;
        }
        if (position_ < text_.size() && (digit(text_[position_]) || text_[position_] == '.'))
            return number(output);
        const auto name = identifier();
        if (name.empty()) return Error::syntax;
        if (take('(')) {
            if (same_name(name, "RAND")) {
                if (!close_group(')')) return Error::syntax;
                std::uint64_t bits{};
                if (!state_.random_bits || !state_.random_bits(state_.random_context, bits))
                    return Error::random_unavailable;
                output.assign_scalar(static_cast<double>(bits >> 11U) * 0x1p-53);
                return Error::none;
            }
            ScratchValue argument(*this);
            if (argument.value == nullptr) return Error::expression_limit;
            Error result = expression(*argument.value);
            if (result != Error::none) return result;
            const bool has_second = take(',');
            ScratchValue second(*this, has_second);
            if (has_second && second.value == nullptr) return Error::expression_limit;
            bool has_third{};
            if (has_second) {
                result = expression(*second.value);
                if (result != Error::none) return result;
                has_third = take(',');
            }
            ScratchValue third(*this, has_third);
            if (has_third && third.value == nullptr) return Error::expression_limit;
            if (has_third) {
                result = expression(*third.value);
                if (result != Error::none) return result;
            }
            if (!close_group(')')) return Error::syntax;
            return function(name, *argument.value, second.value, third.value, output);
        }
        if (same_name(name, "ANS")) {
            if (!state_.ans_set) return Error::unassigned;
            output = state_.ans;
            return Error::none;
        }
        if (same_name(name, "PI")) {
            output.assign_scalar(pi);
            return Error::none;
        }
        if (same_name(name, "EULER")) {
            output.assign_scalar(euler);
            return Error::none;
        }
        if (same_name(name, "I")) {
            output.assign_complex(0.0, 1.0);
            return Error::none;
        }
        if (local_value_ != nullptr && same_name(name, local_name_)) {
            output = *local_value_;
            return Error::none;
        }
        const Value* variable = find_variable(state_, name);
        if (variable == nullptr) return Error::unassigned;
        output = *variable;
        return Error::none;
    }

    Error string_literal(Value& output) {
        if (position_ >= text_.size() || text_[position_] != '"') return Error::syntax;
        ++position_;
        std::array<char, maximum_string_bytes + 1U> bytes{};
        std::size_t size{};
        while (position_ < text_.size() && text_[position_] != '"') {
            char character = text_[position_++];
            if (character == '\\') {
                if (position_ >= text_.size()) return Error::syntax;
                character = text_[position_++];
                if (character != '\\' && character != '"') return Error::syntax;
            } else if (static_cast<unsigned char>(character) < 0x20U)
                return Error::syntax;
            if (size == maximum_string_bytes) return Error::range;
            bytes[size++] = character;
        }
        if (position_ >= text_.size() || text_[position_] != '"') return Error::syntax;
        ++position_;
        const std::string_view text(bytes.data(), size);
        if (!valid_utf8_text(text)) return Error::syntax;
        output.clear();
        output.is_string = true;
        output.count = 0U;
        output.string_size = static_cast<std::uint8_t>(size);
        for (std::size_t index = 0U; index < size; ++index) output.string[index] = bytes[index];
        return Error::none;
    }

    Error number(Value& output) {
        double value{};
        bool digits{};
        while (position_ < text_.size() && digit(text_[position_])) {
            digits = true;
            value = value * 10.0 + static_cast<double>(text_[position_++] - '0');
        }
        if (position_ < text_.size() && text_[position_] == '.') {
            ++position_;
            double place = 0.1;
            while (position_ < text_.size() && digit(text_[position_])) {
                digits = true;
                value += static_cast<double>(text_[position_++] - '0') * place;
                place *= 0.1;
            }
        }
        if (!digits) return Error::syntax;
        if (position_ < text_.size() && (text_[position_] == 'e' || text_[position_] == 'E')) {
            ++position_;
            bool negative{};
            if (position_ < text_.size() && (text_[position_] == '+' || text_[position_] == '-'))
                negative = text_[position_++] == '-';
            if (position_ >= text_.size() || !digit(text_[position_])) return Error::syntax;
            std::uint32_t exponent{};
            while (position_ < text_.size() && digit(text_[position_])) {
                exponent = exponent * 10U + static_cast<std::uint32_t>(text_[position_++] - '0');
                if (exponent > 99U) return Error::range;
            }
            for (std::uint32_t step = 0U; step < exponent; ++step)
                value = negative ? value / 10.0 : value * 10.0;
        }
        if (!finite(value)) return Error::range;
        output.assign_scalar(value);
        return Error::none;
    }

    Error function(const std::string_view name, const Value& argument, const Value* second,
                   const Value* third, Value& output) const {
        if (const Value* named = find_variable(state_, name); named != nullptr && named->is_list) {
            if (third != nullptr) return Error::type;
            return extended_function("GET", *named, &argument, second, state_, output);
        }
        if (same_name(name, "RANDINT")) {
            if (!second || third) return Error::syntax;
            if (!argument.scalar_real() || !second->scalar_real()) return Error::type;
            const double low = argument.items[0], high = second->items[0];
            constexpr double limit = 9007199254740991.0; // Binary64 safe integers.
            if (!finite(low) || !finite(high) || low < -limit || high > limit ||
                low > high || math::trunc(low) != low || math::trunc(high) != high)
                return Error::range;
            const auto first = static_cast<std::int64_t>(low);
            const auto width = static_cast<std::uint64_t>(static_cast<std::int64_t>(high) - first) + 1U;
            if (width == 1U) { output.assign_scalar(low); return Error::none; }
            // Reject the incomplete residue block instead of biasing small ranges.
            const std::uint64_t threshold = (std::uint64_t{0} - width) % width;
            for (unsigned attempt = 0; attempt < 32U; ++attempt) {
                std::uint64_t bits{};
                if (!state_.random_bits || !state_.random_bits(state_.random_context, bits))
                    return Error::random_unavailable;
                if (bits < threshold) continue;
                output.assign_scalar(static_cast<double>(first + static_cast<std::int64_t>(bits % width)));
                return Error::none;
            }
            return Error::random_unavailable; // Bound a faulty or unavailable source.
        }
        const Error extended = extended_function(name, argument, second, third, state_, output);
        if (extended != Error::unknown_name) return extended;
        if (argument.is_complex || argument.rows != 0U ||
            (second != nullptr && (second->is_complex || second->rows != 0U)) ||
            (third != nullptr && (third->is_complex || third->rows != 0U)))
            return Error::type;
        if ((same_name(name, "LEN") || same_name(name, "LENGTH")) && second == nullptr &&
            third == nullptr) {
            if (argument.is_string) {
                std::size_t characters{};
                if (!valid_utf8_text({argument.string.data(), argument.string_size}, &characters))
                    return Error::type;
                output.assign_scalar(static_cast<double>(characters));
                return Error::none;
            }
            if (argument.is_list) {
                output.assign_scalar(static_cast<double>(argument.count));
                return Error::none;
            }
            return Error::type;
        }
        if (same_name(name, "INSTRING")) {
            if (second == nullptr || !argument.is_string || !second->is_string ||
                (third != nullptr && (third->is_string || third->is_list)))
                return Error::type;
            std::int64_t start = 1;
            if (third != nullptr && (!integer_value(third->items[0], start) || start < 1))
                return Error::range;
            const std::string_view text(argument.string.data(), argument.string_size);
            const std::string_view needle(second->string.data(), second->string_size);
            std::size_t start_byte{};
            std::size_t ignored{};
            if (!utf8_byte_range(text, static_cast<std::size_t>(start - 1), 0U, start_byte,
                                 ignored)) {
                output.assign_scalar(0.0);
                return Error::none;
            }
            std::size_t character = static_cast<std::size_t>(start - 1);
            for (std::size_t position = start_byte; position <= text.size();) {
                if (needle.size() <= text.size() - position &&
                    std::string_view(text.data() + position, needle.size()) == needle) {
                    output.assign_scalar(static_cast<double>(character + 1U));
                    return Error::none;
                }
                if (position == text.size()) break;
                std::size_t bytes{};
                if (!utf8_sequence(text, position, bytes)) return Error::type;
                position += bytes;
                ++character;
            }
            output.assign_scalar(0.0);
            return Error::none;
        }
        if (same_name(name, "SUB")) {
            if (second == nullptr || third == nullptr || !argument.is_string || second->is_string ||
                second->is_list || third->is_string || third->is_list)
                return Error::type;
            std::int64_t begin{};
            std::int64_t length{};
            if (!integer_value(second->items[0], begin) ||
                !integer_value(third->items[0], length) || begin < 1 || length < 0)
                return Error::range;
            const std::string_view text(argument.string.data(), argument.string_size);
            std::size_t first_byte{};
            std::size_t last_byte{};
            if (!utf8_byte_range(text, static_cast<std::size_t>(begin - 1),
                                 static_cast<std::size_t>(length), first_byte, last_byte) ||
                last_byte < first_byte)
                return Error::range;
            output =
                Value::text(std::string_view(text.data() + first_byte, last_byte - first_byte));
            return Error::none;
        }
        if (third != nullptr) return Error::syntax;
        if (argument.is_string || (second != nullptr && second->is_string)) return Error::type;
        if (same_name(name, "LINREG")) {
            if (second == nullptr) return Error::syntax;
            LinearRegression regression;
            const Error result = linear_regression(argument, *second, regression);
            if (result != Error::none) return result;
            output = {};
            output.is_list = true;
            output.count = 3U;
            output.items[0] = regression.slope;
            output.items[1] = regression.intercept;
            output.items[2] = regression.r_squared;
            return Error::none;
        }
        if (same_name(name, "CROSS")) {
            if (second == nullptr) return Error::syntax;
            if (!argument.is_list || !second->is_list) return Error::type;
            if (argument.count != 3U || second->count != 3U) return Error::list_size;
            output = {};
            output.is_list = true;
            output.count = 3U;
            output.items[0] =
                argument.items[1] * second->items[2] - argument.items[2] * second->items[1];
            output.items[1] =
                argument.items[2] * second->items[0] - argument.items[0] * second->items[2];
            output.items[2] =
                argument.items[0] * second->items[1] - argument.items[1] * second->items[0];
            for (std::size_t index = 0U; index < output.count; ++index)
                if (!finite(output.items[index])) return Error::range;
            return Error::none;
        }
        if (same_name(name, "DOT")) {
            if (second == nullptr) return Error::syntax;
            if (!argument.is_list || !second->is_list) return Error::type;
            if (argument.count != second->count) return Error::list_size;
            double value{};
            for (std::size_t index = 0U; index < argument.count; ++index)
                value += argument.items[index] * second->items[index];
            if (!finite(value)) return Error::range;
            output.assign_scalar(value);
            return Error::none;
        }
        if (second != nullptr) {
            if (argument.is_list || second->is_list) return Error::type;
            const double first = argument.items[0];
            const double next = second->items[0];
            if (same_name(name, "ROOT")) {
                std::int64_t degree{};
                if (!integer_value(next, degree) || degree == 0 || absolute(next) > 63.0)
                    return Error::range;
                if (first < 0.0 && (degree & 1) == 0) return Error::range;
                double magnitude{};
                Error result = power_value(absolute(first), 1.0 / next, magnitude);
                if (result == Error::none)
                    output.assign_scalar(first < 0.0 ? -magnitude : magnitude);
                return result;
            }
            if (same_name(name, "GCD") || same_name(name, "LCM")) {
                std::int64_t a{};
                std::int64_t b{};
                if (!integer_value(first, a) || !integer_value(next, b) ||
                    absolute(first) > 2.0e9 || absolute(next) > 2.0e9)
                    return Error::range;
                if (a < 0) a = -a;
                if (b < 0) b = -b;
                const std::int64_t original_a = a;
                const std::int64_t original_b = b;
                while (b != 0) {
                    const std::int64_t remainder = a % b;
                    a = b;
                    b = remainder;
                }
                if (same_name(name, "GCD"))
                    output.assign_scalar(static_cast<double>(a));
                else {
                    if (a == 0)
                        output.assign_scalar(0.0);
                    else
                        output.assign_scalar(static_cast<double>((original_a / a) * original_b));
                }
                return Error::none;
            }
            if (same_name(name, "NCR") || same_name(name, "NPR")) {
                std::int64_t n{};
                std::int64_t r{};
                if (!integer_value(first, n) || !integer_value(next, r) || n < 0 || r < 0 ||
                    r > n || n > 100)
                    return Error::range;
                if (same_name(name, "NCR") && r > n - r) r = n - r;
                double value = 1.0;
                for (std::int64_t step = 0; step < r; ++step) {
                    value *= static_cast<double>(n - step);
                    if (same_name(name, "NCR")) value /= static_cast<double>(step + 1);
                    if (!finite(value)) return Error::range;
                }
                output.assign_scalar(value);
                return Error::none;
            }
            return Error::unknown_name;
        }

        if (same_name(name, "ABS")) {
            output = argument;
            for (std::size_t index = 0U; index < output.count; ++index)
                output.items[index] = absolute(output.items[index]);
            return Error::none;
        }
        if (same_name(name, "SUMSQ") || same_name(name, "NORM") || same_name(name, "UNIT")) {
            if (same_name(name, "UNIT") && !argument.is_list) return Error::type;
            double sum{};
            double scale{};
            for (std::size_t index = 0U; index < argument.count; ++index)
                if (absolute(argument.items[index]) > scale)
                    scale = absolute(argument.items[index]);
            const bool sum_squares = same_name(name, "SUMSQ");
            for (std::size_t index = 0U; index < argument.count; ++index) {
                const double component = sum_squares || scale == 0.0
                                             ? argument.items[index]
                                             : argument.items[index] / scale;
                sum += component * component;
            }
            if (!finite(sum)) return Error::range;
            if (sum_squares) {
                output.assign_scalar(sum);
                return Error::none;
            }
            double magnitude{};
            const Error result = square_root(sum, magnitude);
            if (result != Error::none) return result;
            if (!same_name(name, "UNIT")) {
                magnitude *= scale;
                if (!finite(magnitude)) return Error::range;
                output.assign_scalar(magnitude);
                return Error::none;
            }
            if (magnitude == 0.0) return Error::range;
            output = argument;
            for (std::size_t index = 0U; index < output.count; ++index)
                output.items[index] = (output.items[index] / scale) / magnitude;
            return Error::none;
        }
        if (same_name(name, "SQRT")) return apply_unary(argument, output, square_root);
        if (same_name(name, "FACT")) return apply_unary(argument, output, factorial);
        if (same_name(name, "LN")) return apply_unary(argument, output, natural_log);
        if (same_name(name, "EXP")) return apply_unary(argument, output, exponential);
        if (same_name(name, "LOG")) {
            Error result = apply_unary(argument, output, natural_log);
            if (result == Error::none)
                for (std::size_t index = 0U; index < output.count; ++index)
                    output.items[index] /= 2.30258509299404568402;
            return result;
        }
        if (same_name(name, "SIN") || same_name(name, "COS") || same_name(name, "TAN")) {
            output = argument;
            for (std::size_t index = 0U; index < output.count; ++index) {
                double radians = output.items[index];
                if (state_.angle_mode == State::AngleMode::degrees) radians *= pi / 180.0;
                Error result{};
                if (same_name(name, "SIN"))
                    result = sine(radians, output.items[index]);
                else if (same_name(name, "COS"))
                    result = cosine(radians, output.items[index]);
                else {
                    double numerator{};
                    double denominator{};
                    result = sine(radians, numerator);
                    if (result == Error::none) result = cosine(radians, denominator);
                    if (result == Error::none && absolute(denominator) < 1.0e-12)
                        result = Error::range;
                    if (result == Error::none) output.items[index] = numerator / denominator;
                }
                if (result != Error::none) return result;
            }
            return Error::none;
        }
        if (same_name(name, "ATAN") || same_name(name, "ASIN") || same_name(name, "ACOS")) {
            output = argument;
            for (std::size_t index = 0U; index < output.count; ++index) {
                const double value = output.items[index];
                double angle{};
                Error result{};
                if (same_name(name, "ATAN"))
                    result = arctangent(value, angle);
                else {
                    if (value < -1.0 || value > 1.0) return Error::range;
                    double root{};
                    result = square_root(1.0 - value * value, root);
                    if (result == Error::none) {
                        if (same_name(name, "ASIN")) {
                            if (root == 0.0)
                                angle = value < 0.0 ? -half_pi : half_pi;
                            else
                                result = arctangent(value / root, angle);
                        } else {
                            if (value == 0.0)
                                angle = half_pi;
                            else {
                                result = arctangent(root / value, angle);
                                if (value < 0.0) angle += pi;
                            }
                        }
                    }
                }
                if (result != Error::none) return result;
                output.items[index] =
                    state_.angle_mode == State::AngleMode::degrees ? angle * 180.0 / pi : angle;
            }
            return Error::none;
        }
        if (same_name(name, "FLOOR") || same_name(name, "CEIL") || same_name(name, "ROUND")) {
            output = argument;
            for (std::size_t index = 0U; index < output.count; ++index) {
                const double value = output.items[index];
                if (absolute(value) > 9.0e15) return Error::range;
                std::int64_t integer = static_cast<std::int64_t>(value);
                if (same_name(name, "FLOOR") && value < static_cast<double>(integer))
                    --integer;
                else if (same_name(name, "CEIL") && value > static_cast<double>(integer))
                    ++integer;
                else if (same_name(name, "ROUND"))
                    integer = static_cast<std::int64_t>(value >= 0.0 ? value + 0.5 : value - 0.5);
                output.items[index] = static_cast<double>(integer);
            }
            return Error::none;
        }
        if (!argument.is_list) return Error::type;
        if (same_name(name, "SORTA") || same_name(name, "SORTD")) {
            output = argument;
            for (std::size_t index = 1U; index < output.count; ++index) {
                const double value = output.items[index];
                std::size_t position = index;
                while (position != 0U &&
                       (same_name(name, "SORTA") ? output.items[position - 1U] > value
                                                 : output.items[position - 1U] < value)) {
                    output.items[position] = output.items[position - 1U];
                    --position;
                }
                output.items[position] = value;
            }
            return Error::none;
        }
        OneVarStats stats;
        const Error stats_result = one_var_stats(argument, stats);
        if (stats_result != Error::none) return stats_result;
        if (same_name(name, "SUM"))
            output.assign_scalar(stats.sum);
        else if (same_name(name, "MEAN"))
            output.assign_scalar(stats.mean);
        else if (same_name(name, "MIN"))
            output.assign_scalar(stats.minimum);
        else if (same_name(name, "MAX"))
            output.assign_scalar(stats.maximum);
        else if (same_name(name, "MEDIAN"))
            output.assign_scalar(stats.median);
        else if (same_name(name, "STDDEV")) {
            if (stats.count < 2U) return Error::range;
            output.assign_scalar(stats.sample_deviation);
        } else if (same_name(name, "PSTDDEV"))
            output.assign_scalar(stats.population_deviation);
        else
            return Error::unknown_name;
        return Error::none;
    }

    std::string_view text_;
    const State& state_;
    std::string_view local_name_{};
    const Value* local_value_{};
    std::size_t position_{};
    std::size_t depth_{};
    std::array<Value, 16U> scratch_{};
    std::size_t scratch_used_{};
    std::string_view assignment_name_{};
};

inline void put16(std::uint8_t* output, const std::uint16_t value) {
    output[0] = static_cast<std::uint8_t>(value);
    output[1] = static_cast<std::uint8_t>(value >> 8U);
}
inline void put32(std::uint8_t* output, const std::uint32_t value) {
    for (std::size_t index = 0U; index < 4U; ++index)
        output[index] = static_cast<std::uint8_t>(value >> (index * 8U));
}
inline void put64(std::uint8_t* output, const std::uint64_t value) {
    for (std::size_t index = 0U; index < 8U; ++index)
        output[index] = static_cast<std::uint8_t>(value >> (index * 8U));
}
inline std::uint16_t get16(const std::uint8_t* input) {
    return static_cast<std::uint16_t>(input[0]) | static_cast<std::uint16_t>(input[1]) << 8U;
}
inline std::uint32_t get32(const std::uint8_t* input) {
    std::uint32_t value{};
    for (std::size_t index = 0U; index < 4U; ++index)
        value |= static_cast<std::uint32_t>(input[index]) << (index * 8U);
    return value;
}
inline std::uint64_t get64(const std::uint8_t* input) {
    std::uint64_t value{};
    for (std::size_t index = 0U; index < 8U; ++index)
        value |= static_cast<std::uint64_t>(input[index]) << (index * 8U);
    return value;
}
inline std::uint32_t crc32(const std::span<const std::uint8_t> bytes) {
    std::uint32_t crc = 0xffffffffU;
    for (const std::uint8_t byte : bytes) {
        crc ^= byte;
        for (std::uint32_t bit = 0U; bit < 8U; ++bit)
            crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? 0xedb88320U : 0U);
    }
    return ~crc;
}

}  // namespace detail

inline Error one_var_stats(const Value& value, OneVarStats& output) {
    if (!value.vector() || value.count == 0U) return Error::type;
    output = {};
    output.count = value.count;
    std::array<double, maximum_list_items> sorted{};
    for (std::size_t index = 0U; index < value.count; ++index) {
        output.sum += value.items[index];
        sorted[index] = value.items[index];
    }
    output.mean = output.sum / static_cast<double>(value.count);
    for (std::size_t index = 1U; index < value.count; ++index) {
        const double item = sorted[index];
        std::size_t position = index;
        while (position != 0U && sorted[position - 1U] > item) {
            sorted[position] = sorted[position - 1U];
            --position;
        }
        sorted[position] = item;
    }
    auto median_range = [&](const std::size_t begin, const std::size_t end) {
        const std::size_t count = end - begin;
        const std::size_t middle = begin + count / 2U;
        return (count & 1U) != 0U ? sorted[middle] : (sorted[middle - 1U] + sorted[middle]) * 0.5;
    };
    output.minimum = sorted[0];
    output.maximum = sorted[value.count - 1U];
    output.median = median_range(0U, value.count);
    if (value.count == 1U) {
        output.first_quartile = output.median;
        output.third_quartile = output.median;
    } else {
        const std::size_t lower_end = value.count / 2U;
        const std::size_t upper_begin = (value.count + 1U) / 2U;
        output.first_quartile = median_range(0U, lower_end);
        output.third_quartile = median_range(upper_begin, value.count);
    }
    double scale{};
    for (std::size_t index = 0U; index < value.count; ++index) {
        const double difference = detail::absolute(value.items[index] - output.mean);
        if (difference > scale) scale = difference;
    }
    double squared{};
    if (scale != 0.0)
        for (std::size_t index = 0U; index < value.count; ++index) {
            const double difference = (value.items[index] - output.mean) / scale;
            squared += difference * difference;
        }
    Error result = detail::square_root(squared / static_cast<double>(value.count),
                                       output.population_deviation);
    if (result == Error::none && value.count > 1U)
        result = detail::square_root(squared / static_cast<double>(value.count - 1U),
                                     output.sample_deviation);
    output.population_deviation *= scale;
    output.sample_deviation *= scale;
    if (!detail::finite(output.sum) || !detail::finite(output.mean)) return Error::range;
    return result;
}

inline Error linear_regression(const Value& x, const Value& y, LinearRegression& output) {
    if (!x.vector() || !y.vector()) return Error::type;
    if (x.count != y.count || x.count < 2U) return Error::list_size;
    double mean_x{};
    double mean_y{};
    for (std::size_t index = 0U; index < x.count; ++index) {
        mean_x += x.items[index];
        mean_y += y.items[index];
    }
    mean_x /= static_cast<double>(x.count);
    mean_y /= static_cast<double>(x.count);
    double scale_x{}, scale_y{};
    for (std::size_t index = 0U; index < x.count; ++index) {
        const double dx = detail::absolute(x.items[index] - mean_x);
        const double dy = detail::absolute(y.items[index] - mean_y);
        if (dx > scale_x) scale_x = dx;
        if (dy > scale_y) scale_y = dy;
    }
    if (scale_x == 0.0 || scale_y == 0.0) return Error::range;
    double variance_x{};
    double variance_y{};
    double covariance{};
    for (std::size_t index = 0U; index < x.count; ++index) {
        const double dx = (x.items[index] - mean_x) / scale_x;
        const double dy = (y.items[index] - mean_y) / scale_y;
        variance_x += dx * dx;
        variance_y += dy * dy;
        covariance += dx * dy;
    }
    if (variance_x == 0.0 || variance_y == 0.0) return Error::range;
    output = {};
    output.count = x.count;
    output.slope = (covariance / variance_x) * (scale_y / scale_x);
    output.intercept = mean_y - output.slope * mean_x;
    output.r_squared = (covariance * covariance) / (variance_x * variance_y);
    double denominator{};
    Error result = detail::square_root(variance_x * variance_y, denominator);
    if (result == Error::none) output.correlation = covariance / denominator;
    if (!detail::finite(output.slope) || !detail::finite(output.intercept) ||
        !detail::finite(output.correlation) || !detail::finite(output.r_squared))
        return Error::range;
    return result;
}

// Keep the bounded parser workspace out of long-lived UI caller stack frames.
#if defined(_MSC_VER)
#define PICOOS_CALCULATOR_NOINLINE __declspec(noinline)
#else
#define PICOOS_CALCULATOR_NOINLINE __attribute__((noinline))
#endif

PICOOS_CALCULATOR_NOINLINE inline Error evaluate(State& state, const std::string_view expression,
                                                 Value& output, bool& assigned) {
    detail::Parser parser(expression, state);
    Error result = parser.parse(output);
    assigned = false;
    if (result != Error::none) return result;
    const std::string_view target = parser.assignment_name();
    if (!target.empty()) {
        result = set_variable(state, target, output);
        if (result != Error::none) return result;
        assigned = true;
    }
    state.ans = output;
    state.ans_set = true;
    return Error::none;
}

PICOOS_CALCULATOR_NOINLINE inline Error evaluate_expression(const State& state,
                                                            const std::string_view expression,
                                                            Value& output) {
    detail::Parser parser(expression, state);
    const Error result = parser.parse(output);
    if (result != Error::none) return result;
    return parser.assignment_name().empty() ? Error::none : Error::type;
}

PICOOS_CALCULATOR_NOINLINE inline Error evaluate_expression_with_variable(
    const State& state, const std::string_view expression, const std::string_view name,
    const double value, Value& output) {
    if (!valid_variable_name(name) || !detail::finite(value)) return Error::range;
    const Value local = Value::scalar(value);
    detail::Parser parser(expression, state, name, &local);
    const Error result = parser.parse(output);
    if (result != Error::none) return result;
    return parser.assignment_name().empty() ? Error::none : Error::type;
}

#undef PICOOS_CALCULATOR_NOINLINE

inline Error serialize(const State& state, const std::span<std::uint8_t> output,
                       std::size_t& size) {
    static_assert(sizeof(double) == 8U);
    if (output.size() < 20U) return Error::range;
    size = 16U;
    std::uint16_t entries{};
    auto append = [&](const std::uint8_t kind, const std::string_view name, const Value& value) {
        if ((value.is_list && value.is_string) ||
            (!value.is_list && !value.is_string && !value.is_complex && value.count != 1U) ||
            (value.is_complex && (value.is_list || value.is_string || value.count != 2U)) ||
            ((value.rows != 0U || value.columns != 0U) &&
             (!value.is_list || value.rows < 1U || value.rows > 5U || value.columns < 1U ||
              value.columns > 5U || value.rows * value.columns != value.count)) ||
            (value.is_list && (value.count == 0U || value.count > maximum_list_items)) ||
            (value.is_string &&
             (value.string_size > maximum_string_bytes ||
              !detail::valid_utf8_text({value.string.data(), value.string_size}))))
            return false;
        const std::uint8_t type = value.rows != 0U   ? 4U
                                  : value.is_complex ? 3U
                                  : value.is_string  ? 2U
                                  : value.is_list    ? 1U
                                                     : 0U;
        const std::uint16_t count = value.is_string ? value.string_size : value.count;
        const std::size_t payload = value.is_string ? count : static_cast<std::size_t>(count) * 8U;
        const std::size_t required = 8U + name.size() + payload;
        if (size + required + 4U > output.size()) return false;
        output[size++] = kind;
        output[size++] = type;
        output[size++] = static_cast<std::uint8_t>(name.size());
        output[size++] = value.rows;
        detail::put16(output.data() + size, count);
        size += 2U;
        detail::put16(output.data() + size, value.columns);
        size += 2U;
        for (const char character : name) output[size++] = static_cast<std::uint8_t>(character);
        if (value.is_string) {
            for (std::size_t byte = 0U; byte < value.string_size; ++byte)
                output[size++] = static_cast<std::uint8_t>(value.string[byte]);
        } else {
            for (std::size_t item = 0U; item < value.count; ++item) {
                if (!detail::finite(value.items[item])) return false;
                detail::put64(output.data() + size,
                              std::bit_cast<std::uint64_t>(value.items[item]));
                size += 8U;
            }
        }
        ++entries;
        return true;
    };
    if (state.variable_count > maximum_variables) return Error::range;
    for (std::size_t index = 0U; index < state.variable_count; ++index) {
        const Variable& variable = state.variables[index];
        const std::string_view name(variable.name.data(), variable.name_size);
        if (!valid_variable_name(name) || !append(0U, name, variable.value)) return Error::range;
    }
    if (state.ans_set && !append(1U, {}, state.ans)) return Error::range;
    output[0] = 'C';
    output[1] = 'V';
    output[2] = 'A';
    output[3] = 'R';
    detail::put16(output.data() + 4U, 3U);
    detail::put16(output.data() + 6U, 16U);
    detail::put32(output.data() + 8U, static_cast<std::uint32_t>(size + 4U));
    detail::put16(output.data() + 12U, entries);
    detail::put16(output.data() + 14U, 0U);
    detail::put32(output.data() + size,
                  detail::crc32(std::span<const std::uint8_t>(output.data(), size)));
    size += 4U;
    return Error::none;
}

inline Error deserialize(const std::span<const std::uint8_t> input, State& state) {
    static_assert(sizeof(double) == 8U);
    if (input.size() < 20U || input[0] != 'C' || input[1] != 'V' || input[2] != 'A' ||
        input[3] != 'R' || detail::get16(input.data() + 4U) != 3U ||
        detail::get16(input.data() + 6U) != 16U ||
        detail::get32(input.data() + 8U) != input.size() ||
        detail::get16(input.data() + 14U) != 0U ||
        detail::get32(input.data() + input.size() - 4U) !=
            detail::crc32(input.first(input.size() - 4U)))
        return Error::corrupt_data;
    struct Entry {
        std::string_view name;
        std::size_t payload{};
        std::uint16_t count{};
        std::uint8_t kind{};
        std::uint8_t type{};
        std::uint8_t rows{};
        std::uint8_t columns{};
    };
    std::array<Entry, maximum_variables + 1U> decoded{};
    std::size_t variables{};
    bool has_ans{};
    std::size_t position = 16U;
    const std::uint16_t entries = detail::get16(input.data() + 12U);
    if (entries > maximum_variables + 1U) return Error::corrupt_data;
    for (std::uint16_t entry = 0U; entry < entries; ++entry) {
        if (position + 8U > input.size() - 4U) return Error::corrupt_data;
        const std::uint8_t kind = input[position++];
        const std::uint8_t type = input[position++];
        const std::uint8_t name_size = input[position++];
        const std::uint8_t rows = input[position++];
        const std::uint16_t count = detail::get16(input.data() + position);
        position += 2U;
        const std::uint8_t columns = input[position++];
        if (input[position++] != 0U) return Error::corrupt_data;
        if (type > 4U || (type != 4U && (rows != 0U || columns != 0U)) ||
            (type == 4U &&
             (rows < 1U || rows > 5U || columns < 1U || columns > 5U || rows * columns != count)) ||
            (type == 3U && count != 2U) ||
            (kind == 0U && (name_size == 0U || name_size > maximum_variable_name_bytes)) ||
            (kind == 1U && name_size != 0U) || kind > 1U ||
            position + name_size > input.size() - 4U)
            return Error::corrupt_data;
        const std::string_view name(reinterpret_cast<const char*>(input.data() + position),
                                    name_size);
        position += name_size;
        if (kind == 0U) {
            if (!valid_variable_name(name) || variable_names_equal(name, "ANS") ||
                variable_names_equal(name, "PI") || variable_names_equal(name, "EULER") ||
                variable_names_equal(name, "I") || ++variables > maximum_variables)
                return Error::corrupt_data;
            for (std::size_t prior = 0U; prior < entry; ++prior)
                if (decoded[prior].kind == 0U && variable_names_equal(decoded[prior].name, name))
                    return Error::corrupt_data;
        } else {
            if (has_ans) return Error::corrupt_data;
            has_ans = true;
        }
        decoded[entry] = {name, position, count, kind, type, rows, columns};
        if (type == 2U) {
            if (count > maximum_string_bytes || position + count > input.size() - 4U)
                return Error::corrupt_data;
            const std::string_view text(reinterpret_cast<const char*>(input.data() + position),
                                        count);
            if (!detail::valid_utf8_text(text)) return Error::corrupt_data;
            position += count;
        } else {
            if (count == 0U || count > maximum_list_items || (type == 0U && count != 1U) ||
                position + static_cast<std::size_t>(count) * 8U > input.size() - 4U)
                return Error::corrupt_data;
            for (std::size_t item = 0U; item < count; ++item) {
                const double number = std::bit_cast<double>(detail::get64(input.data() + position));
                position += 8U;
                if (!detail::finite(number)) return Error::corrupt_data;
            }
        }
    }
    if (position != input.size() - 4U) return Error::corrupt_data;
    // Only commit after validating the whole record. Descriptors reference the
    // immutable input, avoiding a second 19 KiB State on the device task stack.
    reset_state(state);
    for (std::size_t entry = 0U; entry < entries; ++entry) {
        const Entry& source = decoded[entry];
        Value* value = &state.ans;
        if (source.kind == 0U) {
            Variable& variable = state.variables[state.variable_count++];
            variable.name_size = static_cast<std::uint8_t>(source.name.size());
            for (std::size_t index = 0U; index < source.name.size(); ++index)
                variable.name[index] = source.name[index];
            value = &variable.value;
        } else
            state.ans_set = true;
        if (source.type == 2U) {
            value->is_string = true;
            value->count = 0U;
            value->string_size = static_cast<std::uint8_t>(source.count);
            for (std::size_t index = 0U; index < source.count; ++index)
                value->string[index] = static_cast<char>(input[source.payload + index]);
        } else {
            value->is_list = source.type == 1U || source.type == 4U;
            value->is_complex = source.type == 3U;
            value->rows = source.rows;
            value->columns = source.columns;
            value->count = static_cast<std::uint8_t>(source.count);
            for (std::size_t index = 0U; index < source.count; ++index)
                value->items[index] = std::bit_cast<double>(
                    detail::get64(input.data() + source.payload + index * 8U));
        }
    }
    return Error::none;
}

enum class NumberFormat : std::uint8_t { normal, scientific, engineering };
inline bool format_number(const double number, char* output, const std::size_t capacity,
                          std::size_t& length, NumberFormat format = NumberFormat::normal,
                          unsigned precision = 12U) {
    length = 0U;
    if (capacity == 0U || !detail::finite(number) || precision < 1U || precision > 14U)
        return false;
    auto put = [&](char c) {
        if (length + 1U >= capacity) return false;
        output[length++] = c;
        output[length] = '\0';
        return true;
    };
    if (number == 0.0) return put('0');
    double normalized = detail::absolute(number);
    int exponent{};
    while (normalized >= 10.0) {
        normalized *= 0.1;
        ++exponent;
    }
    while (normalized < 1.0) {
        normalized *= 10.0;
        --exponent;
    }
    std::uint64_t scale = 1;
    for (unsigned i = 1; i < precision; ++i) scale *= 10U;
    auto significant = static_cast<std::uint64_t>(normalized * static_cast<double>(scale) + 0.5);
    if (significant >= scale * 10U) {
        significant /= 10U;
        ++exponent;
    }
    std::array<char, 14> digits{};
    for (unsigned i = precision; i > 0; --i) {
        digits[i - 1] = static_cast<char>('0' + significant % 10U);
        significant /= 10U;
    }
    unsigned count = precision;
    while (count > 1U && digits[count - 1U] == '0') --count;
    int display_exponent{};
    if (format == NumberFormat::scientific ||
        (format == NumberFormat::normal &&
         (exponent >= static_cast<int>(precision) || exponent < -4)))
        display_exponent = exponent;
    if (format == NumberFormat::engineering)
        display_exponent = exponent >= 0 ? (exponent / 3) * 3 : ((exponent - 2) / 3) * 3;
    const int point = exponent - display_exponent + 1;
    if (number < 0.0 && !put('-')) return false;
    if (point <= 0) {
        if (!put('0') || !put('.')) return false;
        for (int i = 0; i < -point; ++i)
            if (!put('0')) return false;
    }
    for (int i = 0; i < static_cast<int>(count) || i < point; ++i) {
        if (i == point && i > 0 && !put('.')) return false;
        if (!put(i < static_cast<int>(count) ? digits[static_cast<std::size_t>(i)] : '0'))
            return false;
    }
    if (display_exponent != 0 || format != NumberFormat::normal) {
        if (!put('E') || !put(display_exponent < 0 ? '-' : '+')) return false;
        unsigned magnitude =
            static_cast<unsigned>(display_exponent < 0 ? -display_exponent : display_exponent);
        std::array<char, 4> reversed{};
        unsigned n{};
        do {
            reversed[n++] = static_cast<char>('0' + magnitude % 10U);
            magnitude /= 10U;
        } while (magnitude);
        while (n)
            if (!put(reversed[--n])) return false;
    }
    return true;
}

inline bool format_value(const Value& value, char* output, const std::size_t capacity,
                         std::size_t& length, NumberFormat format = NumberFormat::normal,
                         unsigned precision = 12U) {
    length = 0U;
    if (capacity == 0U) return false;
    if (value.is_string) {
        if (value.string_size + 1U > capacity) return false;
        for (std::size_t index = 0U; index < value.string_size; ++index)
            output[length++] = value.string[index];
        output[length] = '\0';
        return true;
    }
    if (value.is_complex) {
        if (!format_number(value.items[0], output, capacity, length, format, precision))
            return false;
        if (length + 3U >= capacity) return false;
        output[length++] = value.items[1] < 0.0 ? '-' : '+';
        std::size_t written{};
        if (!format_number(detail::absolute(value.items[1]), output + length, capacity - length,
                           written, format, precision))
            return false;
        length += written;
        if (length + 2U > capacity) return false;
        output[length++] = 'i';
        output[length] = '\0';
        return true;
    }
    if (value.is_list) output[length++] = '[';
    for (std::size_t index = 0U; index < value.count; ++index) {
        if (index != 0U) {
            if (length + 1U >= capacity) return false;
            output[length++] = ',';
        }
        if (value.rows != 0U && index % value.columns == 0U) {
            if (length + 1U >= capacity) return false;
            output[length++] = '[';
        }
        std::size_t written{};
        if (!format_number(value.items[index], output + length, capacity - length, written, format,
                           precision))
            return false;
        length += written;
        if (value.rows != 0U && (index + 1U) % value.columns == 0U) {
            if (length + 1U >= capacity) return false;
            output[length++] = ']';
        }
    }
    if (value.is_list) {
        if (length + 1U >= capacity) return false;
        output[length++] = ']';
    }
    output[length] = '\0';
    return true;
}

}  // namespace picoos::calculator

#endif
