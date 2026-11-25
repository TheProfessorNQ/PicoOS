#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>

#include "calculator_engine.hpp"
#include "graph_model.hpp"
#include "workspace_model.hpp"

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

bool near(const double left, const double right, const double tolerance = 1.0e-7) {
    const double difference = left > right ? left - right : right - left;
    return difference <= tolerance;
}

}  // namespace

int main() {
    using namespace picoos::calculator;
    State state;
    Value value;
    bool assigned{};
    struct RandomFixture {
        std::uint64_t bits{};
        unsigned calls{};
        bool fail{}, increment{};
        static bool next(void* context, std::uint64_t& output) {
            auto& self = *static_cast<RandomFixture*>(context);
            ++self.calls; output = self.bits;
            if (self.increment) ++self.bits;
            return !self.fail;
        }
    } random;
    state.random_context = &random;
    state.random_bits = RandomFixture::next;
    require(evaluate(state,"RAND()",value,assigned)==Error::none && value.items[0]==0,
            "RAND includes zero");
    random.bits=~std::uint64_t{0};
    require(evaluate(state,"rand()",value,assigned)==Error::none &&
            value.items[0]==1.0-0x1p-53 && value.items[0]<1.0,
            "RAND excludes one at maximum source bits");
    random.bits=std::uint64_t{1}<<63U;
    require(evaluate(state,"2*RAND()+1",value,assigned)==Error::none && value.items[0]==2,
            "RAND composes in expressions");
    random.bits=0; random.increment=true; random.calls=0;
    require(evaluate(state,"RANDINT(1,6)",value,assigned)==Error::none &&
            value.items[0]==5 && random.calls==5, "RANDINT rejects biased residues before sampling");
    std::array<unsigned,6> counts{};
    for(std::uint64_t bits=4;bits<16;++bits) {
        random.bits=bits;
        require(evaluate(state,"RANDINT(-3,2)",value,assigned)==Error::none,
                "negative and positive inclusive bounds");
        ++counts[static_cast<std::size_t>(value.items[0]+3)];
    }
    for(auto count:counts) require(count==2,"each residue appears equally, including both endpoints");
    random.increment=false;
    const auto previous_calls=random.calls;
    require(evaluate(state,"RANDINT(7,7)",value,assigned)==Error::none && value.items[0]==7 &&
            random.calls==previous_calls,"singleton range needs no random draw");
    constexpr std::uint64_t wide=18014398509481983ULL;
    random.bits=wide;
    require(evaluate(state,"RANDINT(-9007199254740991,9007199254740991)",value,assigned)==Error::none &&
            value.items[0]==-9007199254740991.0,"widest supported lower endpoint");
    random.bits=wide-1;
    require(evaluate(state,"RANDINT(-9007199254740991,9007199254740991)",value,assigned)==Error::none &&
            value.items[0]==9007199254740991.0,"widest supported upper endpoint");
    for(auto text:{"RANDINT(6,1)","RANDINT(1.5,6)","RANDINT(1,6.5)",
                   "RANDINT(-9007199254740992,0)","RANDINT(0,9007199254740992)"})
        require(evaluate(state,text,value,assigned)==Error::range,"invalid integer bounds rejected");
    for(auto text:{"RAND(1)","RANDINT()","RANDINT(1)","RANDINT(1,2,3)"})
        require(evaluate(state,text,value,assigned)==Error::syntax,"random function arity checked");
    for(auto text:{"RANDINT([1,2],6)","RANDINT(1,\"6\")","RANDINT(i,6)"})
        require(evaluate(state,text,value,assigned)==Error::type,"random bounds must be real scalars");
    random.fail=true;
    require(evaluate(state,"RAND()",value,assigned)==Error::random_unavailable,
            "entropy failure is explicit");
    random.fail=false; random.bits=0; random.calls=0;
    require(evaluate(state,"RANDINT(1,6)",value,assigned)==Error::random_unavailable && random.calls==32,
            "faulty-source rejection loop is bounded");
    state.random_bits=nullptr;
    require(evaluate(state,"RAND()",value,assigned)==Error::random_unavailable,
            "missing source must not invent randomness");
    state.random_bits=RandomFixture::next;
    auto expression = [&](std::string_view text) {
        const auto result = evaluate(state, text, value, assigned);
        if (result != Error::none) std::cerr << text << ": " << error_text(result) << '\n';
        require(result == Error::none, "expanded expression evaluates");
    };
    expression("2(3+4)+3PI");
    require(near(value.items[0], 14 + 3 * 3.141592653589793), "implicit multiplication");
    expression("2*(3+4");
    require(value.items[0] == 14, "missing final parenthesis closes at end");
    expression("MEAN({6,2,5");
    require(near(value.items[0], 13.0 / 3.0), "nested brace and function close in order");
    expression("MEAN([6,2,5 \t");
    require(near(value.items[0], 13.0 / 3.0), "square list and function close after whitespace");
    expression("SUM({SQRT(9),2*(3+4");
    require(value.items[0] == 17, "several pending groups close inside out");
    expression("DET([[1,2],[3,4");
    require(near(value.items[0], -2), "matrix row, matrix and function completion");
    expression("LENGTH(\"([{\"");
    require(value.items[0] == 3, "brackets inside a string are data");
    expression("closedlist={6,2,5");
    require(assigned && find_variable(state, "closedlist")->count == 3,
            "completed list assignment persists normally");
    require(evaluate_expression(state, "MEAN({6,2,5", value) == Error::none &&
                near(value.items[0], 13.0 / 3.0), "read-only entry uses the same completion");
    require(evaluate_expression_with_variable(state, "2*(X+1", "X", 3, value) == Error::none &&
                value.items[0] == 8, "graph/form evaluator uses the same completion");
    const double prior_answer = state.ans.items[0];
    for (const auto invalid : {"(1+2]", "MEAN({6,2,5)", "[1,2}", "1)",
                               "(1+", "MEAN({6,2,", "SQRT(", "[", "MEAN(\"abc",
                               "bad=(1+", "1e"}) {
        require(evaluate(state, invalid, value, assigned) != Error::none,
                "completion never invents operands, fixes mismatches or closes strings");
        require(!assigned && state.ans.items[0] == prior_answer &&
                    find_variable(state, "bad") == nullptr,
                "failed completion leaves answer and variables unchanged");
    }
    require(evaluate_expression(state, "((((((((((((((((((1", value) == Error::expression_limit,
            "implicit closers preserve parser nesting limit");
    expression("(1+2i)*(3-4i)");
    require(value.is_complex && near(value.items[0], 11) && near(value.items[1], 2),
            "complex multiplication");
    expression("(1+2i)/(3-4i)");
    require(near(value.items[0], -0.2) && near(value.items[1], 0.4), "complex division");
    state.complex_mode = true;
    expression("SQRT(-9)");
    require(value.is_complex && near(value.items[1], 3), "complex square root mode");
    state.complex_mode = false;
    expression("matrix=[[1,2],[3,4]]");
    require(value.rows == 2 && value.columns == 2, "matrix literal");
    expression("DET(matrix)");
    require(near(value.items[0], -2), "determinant");
    expression("matrix*INV(matrix)");
    require(value.rows == 2 && near(value.items[0], 1) && near(value.items[1], 0) &&
                near(value.items[3], 1),
            "matrix inverse product");
    expression("matrix(2,1)");
    require(value.items[0] == 3, "named matrix indexing");
    expression("matrix^2");
    require(value.items[0] == 7 && value.items[3] == 22, "matrix positive power");
    expression("matrix^0");
    require(value.items[0] == 1 && value.items[1] == 0 && value.items[3] == 1,
            "matrix zeroth power");
    expression("matrix^-2*matrix^2");
    require(near(value.items[0], 1) && near(value.items[3], 1), "matrix negative power");
    {
        std::array<char, 48> text{};
        std::size_t length{};
        require(format_number(12345.6789, text.data(), text.size(), length,
                              NumberFormat::engineering, 6) &&
                    std::string_view(text.data(), length) == "12.3457E+3",
                "engineering notation");
        require(format_number(0.00123456, text.data(), text.size(), length,
                              NumberFormat::scientific, 4) &&
                    std::string_view(text.data(), length) == "1.235E-3",
                "scientific precision");
        require(
            format_number(9.999999, text.data(), text.size(), length, NumberFormat::normal, 6) &&
                std::string_view(text.data(), length) == "10",
            "rounded exponent carry");
        require(format_number(1.0 / 3.0, text.data(), text.size(), length) &&
                    std::string_view(text.data(), length) == "0.333333333333",
                "default twelve significant digits");
    }
    expression("RREF([[1,2,5],[3,4,11]])");
    require(
        value.rows == 2 && value.columns == 3 && near(value.items[2], 1) && near(value.items[5], 2),
        "augmented system rref");
    require(evaluate_expression(state, "INV([[1,2],[2,4]])", value) == Error::range,
            "singular inverse rejected");
    require(evaluate_expression(state, "[[1,2],[3]]", value) != Error::none,
            "ragged matrix rejected");
    require(set_list_cell(state, "matrix", 0, 9) == Error::type,
            "list editor cannot overwrite a matrix");
    expression("DIFF(SEQ(2,3,4))");
    require(value.count == 3 && value.items[0] == 3 && value.items[2] == 3, "sequence differences");
    expression("CUMSUM([1,2,3])");
    require(value.items[2] == 6, "cumulative sum");
    expression("ROUND(12.3456,2)");
    require(near(value.items[0], 12.35), "decimal rounding");
    expression("NORMALCDF(0)");
    require(near(value.items[0], 0.5), "normal cumulative distribution");
    expression("INVNORM(0.975)");
    require(near(value.items[0], 1.95996398454), "inverse normal");
    expression("BINOMPDF(10,0.5,5)");
    require(near(value.items[0], 0.24609375), "binomial probability");
    expression("POISSONCDF(2,3)");
    require(near(value.items[0], 0.8571234605), "poisson cumulative probability");
    {
        std::array<std::uint8_t, serialized_capacity> data{};
        std::size_t size{};
        State restored;
        expression("z=3+4i");
        require(serialize(state, data, size) == Error::none &&
                    deserialize({data.data(), size}, restored) == Error::none,
                "v3 round trip");
        require(find_variable(restored, "z")->is_complex &&
                    find_variable(restored, "matrix")->rows == 2,
                "v3 preserves types");
    }
    {
        double result{}, y{};
        FunctionSampler fn{state, "X^2-4"};
        require(numerical_root(fn, 0, 4, result) == Error::none && near(result, 2),
                "bracketed root");
        fn.remaining = 4096;
        require(numerical_derivative(fn, 3, result) == Error::none && near(result, 6),
                "numerical derivative");
        fn.remaining = 4096;
        require(numerical_integral(fn, 0, 3, result) == Error::none && near(result, -3),
                "definite integral");
        fn.remaining = 4096;
        require(numerical_extremum(fn, -3, 4, false, result, y) == Error::none &&
                    near(result, 0, 1e-6) && near(y, -4),
                "minimum");
        FunctionSampler pole{state, "1/X"};
        require(numerical_root(pole, -1, 1, result) != Error::none, "pole is not a root");
        FunctionSampler bounded{state, "X^2", {}, nullptr, nullptr, 1};
        require(numerical_integral(bounded, 0, 1, result) == Error::expression_limit,
                "analysis budget enforced");
    }
    {
        WorkspaceDocument doc, restored;
        doc.reset();
        doc.graph.functions[4].assign("SIN(X)");
        doc.graph.window.x_min = -7;
        std::array<std::uint8_t, workspace_payload_size> data{};
        encode_workspace(doc, data);
        require(decode_workspace(data, restored) &&
                    restored.graph.functions[4].text() == "SIN(X)" &&
                    restored.graph.window.x_min == -7,
                "workspace round trip");
        data[0] = 3;
        require(!decode_workspace(data, restored) && restored.graph.window.x_min == -7,
                "bad workspace is transactional");
    }
    reset_state(state);
    require(evaluate(state, "((((((((((((((((1))))))))))))))))", value, assigned) ==
                Error::expression_limit,
            "excessive expression nesting returns an error before exhausting app stack");
    require(evaluate(state, "((((((((((((1))))))))))))", value, assigned) == Error::none &&
                value.items[0] == 1.0 &&
                evaluate(state, "(1/0)", value, assigned) == Error::divide_by_zero &&
                evaluate(state, "(SQRT(-1))", value, assigned) == Error::range,
            "ordinary nesting works and parentheses preserve the underlying error");
    std::string nested = "1";
    for (unsigned level = 0U; level < 15U; ++level) nested = "ABS(" + nested + ")";
    require(evaluate(state, nested, value, assigned) == Error::none && value.items[0] == 1.0 &&
                evaluate(state, "ABS(" + nested + ")", value, assigned) == Error::expression_limit,
            "parser nesting succeeds at its boundary and fails cleanly beyond it");
    nested = "1";
    for (unsigned level = 0U; level < 9U; ++level) nested = "NCR(2," + nested + ")";
    require(evaluate(state, nested, value, assigned) == Error::expression_limit &&
                evaluate(state, "5!+2*3^2", value, assigned) == Error::none &&
                value.items[0] == 138.0,
            "scratch workspace exhaustion rejects and does not affect subsequent calculations");
    for (const double input : {1.0e-98, 1.0e-20, 0.25, 2.0, 1.0e20, 1.0e98}) {
        double actual{};
        const double expected = std::sqrt(input);
        require(detail::square_root(input, actual) == Error::none &&
                    std::abs(actual / expected - 1.0) < 1.0e-13,
                "square root maintains relative accuracy across the supported scale");
    }
    for (const double input : {-10.0, -1.001, 0.99, 1.0, 1.001, 1.1, 2.0, 10.0}) {
        double actual{};
        require(detail::arctangent(input, actual) == Error::none &&
                    std::abs(actual - std::atan(input)) < 1.0e-13,
                "inverse tangent is accurate across reciprocal reduction boundary");
    }
    require(evaluate(state, "NORM({3E60,4E60})", value, assigned) == Error::none &&
                std::abs(value.items[0] / 5.0e60 - 1.0) < 1.0e-13 &&
                evaluate(state, "UNIT({3E-90,4E-90})", value, assigned) == Error::none &&
                near(value.items[0], 0.6) && near(value.items[1], 0.8),
            "vector norm and normalization are scale stable");
    GraphWindow window;
    require(window.valid(), "default plot window is valid");
    window.x_max = window.x_min;
    require(!window.valid(), "collapsed plot window rejects");
    window = {};
    window.y_max = 1.0e99;
    require(!window.valid(), "unbounded plot zoom rejects");
    double graph_y{};
    require(graph_value(state, "{1,2}", 0.0, graph_y) == Error::type &&
                graph_value(state, "\"text\"", 0.0, graph_y) == Error::type &&
                graph_value(state, "SQRT(X-100)", 0.0, graph_y) == Error::range &&
                graph_value(state, "SQRT(X-100)", 104.0, graph_y) == Error::none &&
                near(graph_y, 2.0),
            "graph distinguishes domain gaps from incompatible types");
    require(evaluate(state, "2+3*4", value, assigned) == Error::none && !value.is_list &&
                value.items[0] == 14.0 && !assigned,
            "operator precedence evaluates");
    require(evaluate(state, "-2^2", value, assigned) == Error::none && value.items[0] == -4.0 &&
                evaluate(state, "9^0.5", value, assigned) == Error::none &&
                near(value.items[0], 3.0),
            "power precedence and real exponents evaluate");
    require(evaluate(state, "5!+NCR(5,2)+NPR(5,2)", value, assigned) == Error::none &&
                value.items[0] == 150.0 &&
                evaluate(state, "GCD(84,30)+LCM(4,6)", value, assigned) == Error::none &&
                value.items[0] == 18.0,
            "integer math and combinatorics evaluate");
    require(evaluate(state, "SQRT(2)^2", value, assigned) == Error::none &&
                near(value.items[0], 2.0) &&
                evaluate(state, "ROOT(-8,3)", value, assigned) == Error::none &&
                near(value.items[0], -2.0, 1.0e-6) &&
                evaluate(state, "LN(EULER)+LOG(1000)", value, assigned) == Error::none &&
                near(value.items[0], 4.0, 1.0e-6),
            "roots logarithms and constants evaluate");
    require(evaluate(state, "200*15%", value, assigned) == Error::none && value.items[0] == 30.0,
            "postfix percent evaluates");
    require(evaluate(state, "SIN(30)^2+COS(30)^2", value, assigned) == Error::none &&
                near(value.items[0], 1.0, 1.0e-7) &&
                evaluate(state, "ASIN(0.5)", value, assigned) == Error::none &&
                near(value.items[0], 30.0, 1.0e-6),
            "degree trigonometry evaluates");
    state.angle_mode = State::AngleMode::radians;
    require(evaluate(state, "SIN(PI/2)", value, assigned) == Error::none &&
                near(value.items[0], 1.0, 1.0e-7),
            "radian trigonometry evaluates");
    state.angle_mode = State::AngleMode::degrees;
    require(evaluate(state, "radius=12", value, assigned) == Error::none && assigned &&
                find_variable(state, "RADIUS") != nullptr &&
                find_variable(state, "radius")->items[0] == 12.0,
            "user-named scalar assignment is case insensitive");
    require(evaluate(state, "L1=[1,2,3]", value, assigned) == Error::none && assigned &&
                find_variable(state, "L1") != nullptr && find_variable(state, "L1")->count == 3U,
            "familiar L1 name stores a list in the general variable table");
    require(evaluate(state, "samples=[1,2]", value, assigned) == Error::none &&
                find_variable(state, "samples")->is_list,
            "custom names accept list values");
    require(evaluate(state, "L1*2+radius", value, assigned) == Error::none && value.is_list &&
                value.items[0] == 14.0 && value.items[1] == 16.0 && value.items[2] == 18.0,
            "scalar values broadcast over lists");
    require(evaluate(state, "project=\"PicoCalc\"", value, assigned) == Error::none && assigned &&
                value.is_string &&
                evaluate(state, "label=project+\" Calculator\"", value, assigned) == Error::none &&
                value.is_string &&
                std::string_view(value.string.data(), value.string_size) == "PicoCalc Calculator",
            "named strings store and concatenate");
    require(evaluate(state, "LENGTH(label)", value, assigned) == Error::none &&
                value.items[0] == 19.0 &&
                evaluate(state, "INSTRING(label,\"Calc\")", value, assigned) == Error::none &&
                value.items[0] == 5.0 &&
                evaluate(state, "SUB(label,5,4)", value, assigned) == Error::none &&
                value.is_string &&
                std::string_view(value.string.data(), value.string_size) == "Calc",
            "TI-familiar string length search and substring functions evaluate");
    require(evaluate(state, "project+2", value, assigned) == Error::type,
            "mixed string and numeric arithmetic rejects");
    require(evaluate(state, "symbol=\"µm\"", value, assigned) == Error::none &&
                evaluate(state, "LENGTH(symbol)", value, assigned) == Error::none &&
                value.items[0] == 2.0 &&
                evaluate(state, "SUB(symbol,1,1)", value, assigned) == Error::none &&
                std::string_view(value.string.data(), value.string_size) == "µ",
            "UTF-8 strings count and slice complete code points");
    require(evaluate(state, "PI=3", value, assigned) == Error::unknown_name,
            "built-in constants cannot be overwritten");
    require(evaluate(state, "SUM(L1)+MEAN(L1)", value, assigned) == Error::none &&
                value.items[0] == 8.0,
            "list functions evaluate");
    require(evaluate(state, "MEDIAN(L1)+STDDEV(L1)+PSTDDEV(L1)", value, assigned) == Error::none &&
                near(value.items[0], 2.0 + 1.0 + 0.816496580927726),
            "descriptive statistics evaluate");
    require(evaluate(state, "SQRT([1,4,9])", value, assigned) == Error::none && value.is_list &&
                value.items[0] == 1.0 && value.items[1] == 2.0 && value.items[2] == 3.0 &&
                evaluate(state, "SORTD([2,1,3])", value, assigned) == Error::none &&
                value.items[0] == 3.0 && value.items[1] == 2.0 && value.items[2] == 1.0,
            "unary science and sorting operate on lists");
    require(evaluate(state, "CROSS({1,0,0},{0,1,0})", value, assigned) == Error::none &&
                value.is_list && value.count == 3U && value.items[0] == 0.0 &&
                value.items[1] == 0.0 && value.items[2] == 1.0,
            "three-dimensional cross product follows the right-hand rule");
    require(evaluate(state, "DOT({1,2,3},{4,5,6})", value, assigned) == Error::none &&
                !value.is_list && value.items[0] == 32.0,
            "dot product accepts equal-length lists");
    require(
        evaluate(state, "SUMSQ({3,4})", value, assigned) == Error::none && value.items[0] == 25.0 &&
            evaluate(state, "SQRT(SUMSQ({3,4}))", value, assigned) == Error::none &&
            value.items[0] == 5.0 &&
            evaluate(state, "NORM({3,4})", value, assigned) == Error::none && value.items[0] == 5.0,
        "sum of squares and vector magnitude support the daily Excel pattern");
    require(evaluate(state, "UNIT({3,4})", value, assigned) == Error::none && value.is_list &&
                value.count == 2U && near(value.items[0], 0.6) && near(value.items[1], 0.8),
            "unit vector divides components by magnitude");
    require(evaluate(state, "CROSS({1,2},{3,4})", value, assigned) == Error::list_size &&
                evaluate(state, "DOT({1,2},{3})", value, assigned) == Error::list_size &&
                evaluate(state, "UNIT({0,0,0})", value, assigned) == Error::range &&
                evaluate(state, "UNIT(2)", value, assigned) == Error::type,
            "vector functions reject invalid dimensions");
    OneVarStats stats;
    const Value* l1 = find_variable(state, "L1");
    require(l1 != nullptr && one_var_stats(*l1, stats) == Error::none && stats.count == 3U &&
                stats.minimum == 1.0 && stats.first_quartile == 1.0 && stats.median == 2.0 &&
                stats.third_quartile == 3.0 && stats.maximum == 3.0,
            "one-variable summary exposes named values");
    require(evaluate(state, "L2=[3,5,7]", value, assigned) == Error::none &&
                evaluate(state, "LINREG(L1,L2)", value, assigned) == Error::none && value.is_list &&
                value.count == 3U && value.items[0] == 2.0 && value.items[1] == 1.0 &&
                value.items[2] == 1.0,
            "linear regression returns slope intercept and r squared");
    LinearRegression regression;
    const Value* l2 = find_variable(state, "L2");
    require(l2 != nullptr && linear_regression(*l1, *l2, regression) == Error::none &&
                regression.count == 3U && regression.slope == 2.0 && regression.intercept == 1.0 &&
                regression.correlation == 1.0 && regression.r_squared == 1.0,
            "linear regression exposes named values");
    require(evaluate(state, "[1,2]+[3]", value, assigned) == Error::list_size,
            "mismatched list sizes reject");
    require(evaluate(state, "1/0", value, assigned) == Error::divide_by_zero,
            "division by zero rejects");

    require(set_list_cell(state, "L3", 0U, 4.5) == Error::none &&
                set_list_cell(state, "L3", 1U, 6.5) == Error::none &&
                set_list_cell(state, "L3", 3U, 8.5) == Error::list_size &&
                find_variable(state, "L3") != nullptr && find_variable(state, "L3")->count == 2U &&
                erase_list_cell(state, "L3", 0U) && find_variable(state, "L3")->count == 1U &&
                find_variable(state, "L3")->items[0] == 6.5 && erase_list_cell(state, "L3", 0U) &&
                find_variable(state, "L3") == nullptr,
            "DataGrid list-cell helpers append, reject gaps, compact, and remove empty lists");
    require(evaluate(state, "X=99", value, assigned) == Error::none &&
                evaluate_expression_with_variable(state, "X^2-1", "X", 3.0, value) == Error::none &&
                value.items[0] == 8.0 && find_variable(state, "X")->items[0] == 99.0 &&
                evaluate_expression_with_variable(state, "X=2", "X", 3.0, value) == Error::type,
            "graph evaluation binds X locally without mutating saved variables or assigning");

    State capacity_state;
    for (std::size_t index = 0U; index < maximum_variables; ++index) {
        std::array<char, 4U> name{{'V', static_cast<char>('0' + index / 10U),
                                   static_cast<char>('0' + index % 10U), '\0'}};
        require(set_variable(capacity_state, std::string_view(name.data(), 3U),
                             Value::scalar(static_cast<double>(index))) == Error::none,
                "named-variable table accepts its documented capacity");
    }
    require(set_variable(capacity_state, "overflow", Value::scalar(1.0)) == Error::range &&
                erase_variable(capacity_state, 10U) &&
                set_variable(capacity_state, "replacement", Value::scalar(2.0)) == Error::none,
            "named-variable capacity fails clearly and deleted slots are reusable");

    std::array<std::uint8_t, serialized_capacity> bytes{};
    std::size_t size{};
    require(serialize(state, bytes, size) == Error::none && size > 20U,
            "variable store serializes");
    State restored;
    require(
        deserialize(std::span<const std::uint8_t>(bytes.data(), size), restored) == Error::none &&
            find_variable(restored, "radius") != nullptr &&
            find_variable(restored, "L1") != nullptr &&
            find_variable(restored, "label") != nullptr &&
            find_variable(restored, "radius")->items[0] == 12.0 &&
            find_variable(restored, "L1")->count == 3U &&
            find_variable(restored, "label")->is_string,
        "typed named-variable store round trips");
    bytes[4] = 1U;
    detail::put32(bytes.data() + size - 4U,
                  detail::crc32(std::span<const std::uint8_t>(bytes.data(), size - 4U)));
    require(deserialize(std::span<const std::uint8_t>(bytes.data(), size), restored) ==
                Error::corrupt_data,
            "obsolete CVAR version fails closed even with a valid checksum");
    bytes[4] = 3U;
    detail::put32(bytes.data() + size - 4U,
                  detail::crc32(std::span<const std::uint8_t>(bytes.data(), size - 4U)));
    bytes[17] ^= 0x40U;
    require(deserialize(std::span<const std::uint8_t>(bytes.data(), size), restored) ==
                Error::corrupt_data,
            "variable store CRC detects corruption");

    State record_state;
    require(set_variable(record_state, "aa", Value::scalar(1.0)) == Error::none &&
                set_variable(record_state, "bb", Value::text("ok")) == Error::none &&
                serialize(record_state, bytes, size) == Error::none,
            "two-entry record fixture serializes");
    constexpr std::size_t second_entry = 16U + 8U + 2U + 8U;
    auto reseal = [&]() {
        detail::put32(bytes.data() + size - 4U,
                      detail::crc32(std::span<const std::uint8_t>(bytes.data(), size - 4U)));
    };
    auto rejected_without_mutation = [&]() {
        return deserialize(std::span<const std::uint8_t>(bytes.data(), size), restored) ==
                   Error::corrupt_data &&
               find_variable(restored, "radius") != nullptr &&
               find_variable(restored, "radius")->items[0] == 12.0 &&
               find_variable(restored, "aa") == nullptr;
    };
    bytes[second_entry + 8U] = 'A';
    bytes[second_entry + 9U] = 'A';
    reseal();
    require(rejected_without_mutation(),
            "duplicate folded names reject without partial replacement");
    bytes[second_entry + 8U] = 'P';
    bytes[second_entry + 9U] = 'I';
    reseal();
    require(rejected_without_mutation(), "reserved names reject without partial replacement");
    bytes[second_entry + 8U] = 'b';
    bytes[second_entry + 9U] = 'b';
    bytes[second_entry + 10U] = 0xFFU;
    reseal();
    require(rejected_without_mutation(), "late invalid UTF-8 rejects without partial replacement");
    require(serialize(capacity_state, bytes, size) == Error::none &&
                deserialize(std::span<const std::uint8_t>(bytes.data(), size), record_state) ==
                    Error::none &&
                record_state.variable_count == maximum_variables,
            "two-pass reader accepts a full variable table");

    std::array<char, 64U> text{};
    std::size_t length{};
    Value list;
    list.is_list = true;
    list.count = 3U;
    list.items[0] = 1.0;
    list.items[1] = 2.5;
    list.items[2] = -3.0;
    require(format_value(list, text.data(), text.size(), length) &&
                std::string_view(text.data(), length) == "[1,2.5,-3]",
            "values format without a hosted runtime");
    require(format_number(0.0000000125, text.data(), text.size(), length) &&
                std::string_view(text.data(), length) == "1.25E-8",
            "small values use scientific notation");
    Value string = Value::text("hello");
    require(format_value(string, text.data(), text.size(), length) &&
                std::string_view(text.data(), length) == "hello",
            "string results display without source quotes like a TI home screen");
    std::cout << "Calculator engine tests passed\n";
    return 0;
}
