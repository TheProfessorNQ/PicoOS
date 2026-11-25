#ifndef PICOOS_CALCULATOR_GRAPH_MODEL_HPP
#define PICOOS_CALCULATOR_GRAPH_MODEL_HPP

#include "calculator_engine.hpp"

namespace picoos::calculator {
constexpr std::size_t graph_function_count = 6U;
struct GraphFunction {
    std::array<char, 97U> expression{};
    bool enabled{true};
    std::string_view text() const {
        std::size_t size{};
        while (size < expression.size() && expression[size] != '\0') ++size;
        return {expression.data(), size};
    }
    bool assign(std::string_view text) {
        if (text.size() >= expression.size()) return false;
        expression.fill('\0');
        for (std::size_t i = 0; i < text.size(); ++i) expression[i] = text[i];
        return true;
    }
};
struct GraphWindow {
    double x_min{-10.0};
    double x_max{10.0};
    double y_min{-10.0};
    double y_max{10.0};

    bool valid() const {
        const auto axis = [](double low, double high) {
            return detail::finite(low) && detail::finite(high) && detail::absolute(low) <= 1.0e12 &&
                   detail::absolute(high) <= 1.0e12 && high - low >= 1.0e-9 &&
                   high - low <= 1.0e12 && (high - low) > detail::absolute(low) * 1.0e-12;
        };
        return axis(x_min, x_max) && axis(y_min, y_max);
    }
};

struct GraphDocument {
    std::array<GraphFunction, graph_function_count> functions{};
    GraphWindow window{};
    double table_start{};
    double table_step{1.0};
    bool grid{true};
    bool axes{true};
    bool scatter{};
    bool connected{true};
    void reset() {
        for (auto& function : functions) {
            function.assign({});
            function.enabled = true;
        }
        functions[0].assign("X^2-4");
        window = {};
        table_start = 0.0;
        table_step = 1.0;
        grid = true;
        axes = true;
        scatter = false;
        connected = true;
    }
};

// A domain error at one sample is a gap, not evidence that the formula is invalid.
inline Error graph_value(const State& state, std::string_view expression, double x, double& y) {
    Value value;
    const Error result = evaluate_expression_with_variable(state, expression, "X", x, value);
    if (result != Error::none) return result;
    if (!value.scalar_real()) return Error::type;
    y = value.items[0];
    return Error::none;
}

// A bounded sampler shared by plotting, table, and analysis. The caller can
// yield to the OS between samples, including propagation of F10/cancellation.
struct FunctionSampler {
    const State& state;
    std::string_view expression;
    std::string_view subtract{};
    bool (*yield)(void*){};
    void* context{};
    std::size_t remaining{4096U};
    Error operator()(double x, double& y) {
        if (remaining == 0U) return Error::expression_limit;
        --remaining;
        if (yield != nullptr && !yield(context)) return Error::expression_limit;
        Error result = graph_value(state, expression, x, y);
        if (result == Error::none && !subtract.empty()) {
            double other{};
            result = graph_value(state, subtract, x, other);
            y -= other;
        }
        return result == Error::none && !detail::finite(y) ? Error::range : result;
    }
};

template <typename Function>
Error numerical_derivative(Function& function, double x, double& result) {
    if (!detail::finite(x)) return Error::range;
    double h = (detail::absolute(x) + 1.0) * 1.0e-4;
    double previous{};
    for (unsigned iteration = 0; iteration < 10U; ++iteration) {
        double left{}, right{}, half_left{}, half_right{};
        if (x + h == x || x - h == x) return Error::range;
        Error error = function(x - h, left);
        if (error == Error::none) error = function(x + h, right);
        if (error == Error::none) error = function(x - h * 0.5, half_left);
        if (error == Error::none) error = function(x + h * 0.5, half_right);
        if (error != Error::none) return error;
        const double coarse = (right - left) / (2.0 * h);
        const double fine = (half_right - half_left) / h;
        result = (4.0 * fine - coarse) / 3.0;
        if (!detail::finite(result)) return Error::range;
        if (iteration != 0U &&
            detail::absolute(result - previous) <= 1.0e-8 * (1.0 + detail::absolute(result)))
            return Error::none;
        previous = result;
        h *= 0.5;
    }
    return Error::range;
}

template <typename Function>
Error numerical_root(Function& function, double low, double high, double& root) {
    if (!detail::finite(low) || !detail::finite(high) || low >= high) return Error::range;
    double a{}, b{};
    Error error = function(low, a);
    if (error == Error::none) error = function(high, b);
    if (error != Error::none) return error;
    if (a == 0.0) {
        root = low;
        return Error::none;
    }
    if (b == 0.0) {
        root = high;
        return Error::none;
    }
    if ((a > 0.0) == (b > 0.0)) return Error::range;
    const double tolerance =
        1.0e-10 * (1.0 + (detail::absolute(a) < detail::absolute(b) ? detail::absolute(a)
                                                                    : detail::absolute(b)));
    for (unsigned iteration = 0; iteration < 80U; ++iteration) {
        root = low + (high - low) * 0.5;
        double value{};
        error = function(root, value);
        if (error != Error::none) return error;
        if (detail::absolute(value) <= tolerance) return Error::none;
        if (root == low || root == high) break;
        if ((value > 0.0) == (a > 0.0)) {
            low = root;
            a = value;
        } else
            high = root;
    }
    // A sign change at a pole must not be presented as a root.
    return Error::range;
}

template <typename Function>
Error numerical_extremum(Function& function, double low, double high, bool maximum, double& x,
                         double& y) {
    if (!detail::finite(low) || !detail::finite(high) || low >= high) return Error::range;
    constexpr double ratio = 0.6180339887498948482;
    double left = high - ratio * (high - low), right = low + ratio * (high - low);
    double fl{}, fr{};
    Error error = function(left, fl);
    if (error == Error::none) error = function(right, fr);
    if (error != Error::none) return error;
    for (unsigned iteration = 0; iteration < 80U; ++iteration) {
        if ((fl < fr) != maximum) {
            high = right;
            right = left;
            fr = fl;
            left = high - ratio * (high - low);
            error = function(left, fl);
        } else {
            low = left;
            left = right;
            fl = fr;
            right = low + ratio * (high - low);
            error = function(right, fr);
        }
        if (error != Error::none) return error;
        if (high - low < 1.0e-9 * (1.0 + detail::absolute(low))) break;
    }
    x = low + (high - low) * 0.5;
    return function(x, y);
}

template <typename Function>
Error numerical_integral(Function& function, double low, double high, double& result) {
    if (!detail::finite(low) || !detail::finite(high)) return Error::range;
    if (low == high) {
        result = 0.0;
        return Error::none;
    }
    double sign = 1.0;
    if (low > high) {
        const double swap = low;
        low = high;
        high = swap;
        sign = -1.0;
    }
    struct Segment {
        double a, b, fa, fm, fb, area, tolerance;
        unsigned depth;
    };
    std::array<Segment, 18U> pending{};
    double fa{}, fm{}, fb{};
    Error error = function(low, fa);
    if (error == Error::none) error = function(low + (high - low) * 0.5, fm);
    if (error == Error::none) error = function(high, fb);
    if (error != Error::none) return error;
    const double initial = (high - low) * (fa + 4.0 * fm + fb) / 6.0;
    pending[0] = {low, high, fa, fm, fb, initial, 1.0e-8 * (1.0 + detail::absolute(initial)), 0U};
    std::size_t count = 1U;
    result = 0.0;
    while (count != 0U) {
        const Segment segment = pending[--count];
        const double middle = segment.a + (segment.b - segment.a) * 0.5;
        double left{}, right{};
        error = function(segment.a + (middle - segment.a) * 0.5, left);
        if (error == Error::none) error = function(middle + (segment.b - middle) * 0.5, right);
        if (error != Error::none) return error;
        const double area_left =
            (middle - segment.a) * (segment.fa + 4.0 * left + segment.fm) / 6.0;
        const double area_right =
            (segment.b - middle) * (segment.fm + 4.0 * right + segment.fb) / 6.0;
        const double delta = area_left + area_right - segment.area;
        if (detail::absolute(delta) <= 15.0 * segment.tolerance)
            result += area_left + area_right + delta / 15.0;
        else {
            if (segment.depth >= 16U || count + 2U > pending.size()) return Error::range;
            pending[count++] = {middle,
                                segment.b,
                                segment.fm,
                                right,
                                segment.fb,
                                area_right,
                                segment.tolerance * 0.5,
                                segment.depth + 1U};
            pending[count++] = {segment.a,
                                middle,
                                segment.fa,
                                left,
                                segment.fm,
                                area_left,
                                segment.tolerance * 0.5,
                                segment.depth + 1U};
        }
        if (!detail::finite(result)) return Error::range;
    }
    result *= sign;
    return Error::none;
}
}  // namespace picoos::calculator
#endif
