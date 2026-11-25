#include <algorithm>
#include <array>
#include <calc/cpp.hpp>
#include <calc/data_grid.hpp>
#include <calc/shared_files.hpp>
#include <calc/versioned_settings.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "calculator_engine.hpp"
#include "graph_model.hpp"
#include "workspace_model.hpp"

namespace {

using picoos::calculator::Error;
using picoos::calculator::LinearRegression;
using picoos::calculator::OneVarStats;
using picoos::calculator::State;
using picoos::calculator::Value;

constexpr calc::sdk::ApplicationId application_id{0x7e, 0x7b, 0x4e, 0x2a, 0x6e, 0x53, 0x4a, 0x32,
                                                  0x9d, 0x0c, 0x4e, 0x06, 0xf2, 0xfa, 0x21, 0x43};
constexpr std::string_view variables_path = "variables.cvar";
constexpr std::string_view settings_path = "calculator.pset";
constexpr CalcColor background = CALC_COLOR_RGB(8, 13, 27);
constexpr CalcColor panel = CALC_COLOR_RGB(17, 29, 53);
constexpr CalcColor foreground = CALC_COLOR_RGB(230, 238, 255);
constexpr CalcColor accent = CALC_COLOR_RGB(255, 139, 26);
constexpr CalcColor secondary = CALC_COLOR_RGB(117, 164, 255);
constexpr CalcColor selected = CALC_COLOR_RGB(39, 75, 137);
constexpr CalcColor muted = CALC_COLOR_RGB(100, 112, 140);
constexpr std::uint32_t graph_width = 288U;
constexpr std::uint32_t graph_height = 190U;
constexpr std::size_t graph_bytes = (graph_width * graph_height + 1U) / 2U;

std::array<std::uint8_t, picoos::calculator::serialized_capacity> persistence_buffer{};
std::array<std::uint8_t, graph_bytes> graph_pixels{};
State calculator_state{};
State transaction_state{};
bool store_writable{true};
CalcResult save_state(const calc::sdk::SharedFiles&, const State&);
volatile std::uint32_t launch_marker = 0x43414c43U;

std::array<std::string_view, 6U> list_names{{"L1", "L2", "L3", "L4", "L5", "L6"}};

Value* list_value(State& state, const std::size_t index) {
    return index < list_names.size() ? picoos::calculator::find_variable(state, list_names[index])
                                     : nullptr;
}

struct VariableGridContext {
    State* state{};
    std::array<char, 225U> formatted{};

    static std::string_view read(void* opaque, const std::size_t row, const std::size_t column) {
        auto& context = *static_cast<VariableGridContext*>(opaque);
        if (context.state == nullptr || row >= context.state->variable_count) return {};
        const auto& variable = context.state->variables[row];
        if (column == 0U) return {variable.name.data(), variable.name_size};
        if (column == 1U) {
            if (variable.value.is_string) return "TEXT";
            return variable.value.rows         ? "MAT"
                   : variable.value.is_complex ? "CPLX"
                   : variable.value.is_list    ? "LIST"
                                               : "NUM";
        }
        std::size_t length{};
        if (!picoos::calculator::format_value(variable.value, context.formatted.data(),
                                              context.formatted.size(), length))
            return "range";
        return {context.formatted.data(), length};
    }
};

struct ListGridContext {
    State* state{};
    const CalcSharedFilesApi* files{};
    Error last_error{Error::none};
    std::array<char, 48U> formatted{};

    static std::string_view read(void* opaque, const std::size_t row, const std::size_t column) {
        auto& context = *static_cast<ListGridContext*>(opaque);
        if (context.state == nullptr || column >= list_names.size()) return {};
        const Value* list = picoos::calculator::find_variable(*context.state, list_names[column]);
        if (list == nullptr || !list->vector() || row >= list->count) return {};
        std::size_t length{};
        if (!picoos::calculator::format_number(list->items[row], context.formatted.data(),
                                               context.formatted.size(), length))
            return "range";
        return {context.formatted.data(), length};
    }

    static bool write(void* opaque, const std::size_t row, const std::size_t column,
                      const std::string_view text) {
        auto& context = *static_cast<ListGridContext*>(opaque);
        context.last_error = Error::none;
        if (context.state == nullptr || column >= list_names.size() || text.empty()) {
            context.last_error = Error::syntax;
            return false;
        }
        Value value;
        context.last_error = picoos::calculator::evaluate_expression(*context.state, text, value);
        if (context.last_error == Error::none && !value.scalar_real())
            context.last_error = Error::type;
        if (context.last_error == Error::none) {
            transaction_state = *context.state;
            context.last_error = picoos::calculator::set_list_cell(
                transaction_state, list_names[column], row, value.items[0]);
            if (context.last_error == Error::none) {
                if (save_state(calc::sdk::SharedFiles(context.files), transaction_state) == CALC_OK)
                    *context.state = transaction_state;
                else
                    context.last_error = Error::corrupt_data;
            }
        }
        return context.last_error == Error::none;
    }
};

using picoos::calculator::GraphWindow;

class GraphRaster final {
   public:
    void clear(const std::uint8_t color) {
        const auto packed = static_cast<std::uint8_t>((color << 4U) | color);
        std::fill(graph_pixels.begin(), graph_pixels.end(), packed);
    }

    void pixel(const int x, const int y, const std::uint8_t color) {
        if (x < 0 || y < 0 || x >= static_cast<int>(graph_width) ||
            y >= static_cast<int>(graph_height))
            return;
        const std::size_t offset =
            static_cast<std::size_t>(y) * graph_width + static_cast<std::size_t>(x);
        std::uint8_t& byte = graph_pixels[offset / 2U];
        if ((offset & 1U) == 0U)
            byte = static_cast<std::uint8_t>((byte & 0x0fU) | (color << 4U));
        else
            byte = static_cast<std::uint8_t>((byte & 0xf0U) | color);
    }

    void line(int x0, int y0, const int x1, const int y1, const std::uint8_t color) {
        const int dx = x1 > x0 ? x1 - x0 : x0 - x1;
        const int sx = x0 < x1 ? 1 : -1;
        const int absolute_dy = y1 > y0 ? y1 - y0 : y0 - y1;
        const int dy = -absolute_dy;
        const int sy = y0 < y1 ? 1 : -1;
        int error = dx + dy;
        for (;;) {
            pixel(x0, y0, color);
            if (x0 == x1 && y0 == y1) break;
            const int twice = error * 2;
            if (twice >= dy) {
                error += dy;
                x0 += sx;
            }
            if (twice <= dx) {
                error += dx;
                y0 += sy;
            }
        }
    }

    void vertical(const int x, const std::uint8_t color) {
        for (int y = 0; y < static_cast<int>(graph_height); ++y) pixel(x, y, color);
    }

    void horizontal(const int y, const std::uint8_t color) {
        for (int x = 0; x < static_cast<int>(graph_width); ++x) pixel(x, y, color);
    }
};

constexpr std::array<CalcColor, 10U> graph_palette{
    {panel, muted, foreground, accent, CALC_COLOR_RGB(65, 205, 255), CALC_COLOR_RGB(136, 230, 110),
     CALC_COLOR_RGB(255, 110, 170), CALC_COLOR_RGB(192, 145, 255), CALC_COLOR_RGB(255, 224, 92),
     CALC_COLOR_RGB(255, 255, 255)}};

template <std::size_t Capacity>
class LineEditor final {
   public:
    [[nodiscard]] std::string_view text() const { return {bytes_.data(), size_}; }
    [[nodiscard]] std::size_t size() const { return size_; }
    [[nodiscard]] bool empty() const { return size_ == 0U; }

    void clear() {
        bytes_.fill('\0');
        size_ = 0U;
        cursor_ = 0U;
    }

    bool assign(const std::string_view value) {
        if (value.size() > Capacity) return false;
        clear();
        for (const char character : value) bytes_[size_++] = character;
        bytes_[size_] = '\0';
        cursor_ = size_;
        return true;
    }

    bool insert(const std::uint32_t codepoint) {
        if (codepoint < 0x20U || codepoint > 0x10ffffU ||
            (codepoint >= 0xd800U && codepoint <= 0xdfffU))
            return false;
        std::array<char, 4U> encoded{};
        std::size_t count{};
        if (codepoint < 0x80U) {
            encoded[0] = static_cast<char>(codepoint);
            count = 1U;
        } else if (codepoint < 0x800U) {
            encoded[0] = static_cast<char>(0xc0U | (codepoint >> 6U));
            encoded[1] = static_cast<char>(0x80U | (codepoint & 0x3fU));
            count = 2U;
        } else if (codepoint < 0x10000U) {
            encoded[0] = static_cast<char>(0xe0U | (codepoint >> 12U));
            encoded[1] = static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU));
            encoded[2] = static_cast<char>(0x80U | (codepoint & 0x3fU));
            count = 3U;
        } else {
            encoded[0] = static_cast<char>(0xf0U | (codepoint >> 18U));
            encoded[1] = static_cast<char>(0x80U | ((codepoint >> 12U) & 0x3fU));
            encoded[2] = static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU));
            encoded[3] = static_cast<char>(0x80U | (codepoint & 0x3fU));
            count = 4U;
        }
        if (size_ + count > Capacity) return false;
        for (std::size_t index = size_ + count; index > cursor_ + count - 1U; --index)
            bytes_[index] = bytes_[index - count];
        for (std::size_t index = 0U; index < count; ++index)
            bytes_[cursor_ + index] = encoded[index];
        cursor_ += count;
        size_ += count;
        bytes_[size_] = '\0';
        return true;
    }

    bool backspace() {
        if (cursor_ == 0U) return false;
        const std::size_t previous = previous_codepoint(cursor_);
        const std::size_t removed = cursor_ - previous;
        for (std::size_t index = previous; index + removed <= size_; ++index)
            bytes_[index] = bytes_[index + removed];
        cursor_ = previous;
        size_ -= removed;
        return true;
    }

    bool move_left() {
        if (cursor_ == 0U) return false;
        cursor_ = previous_codepoint(cursor_);
        return true;
    }

    void move_home() { cursor_ = 0U; }
    void move_end() { cursor_ = size_; }

    bool delete_forward() {
        if (cursor_ == size_) return false;
        const auto removed = codepoint_bytes(cursor_);
        for (std::size_t index = cursor_; index + removed <= size_; ++index)
            bytes_[index] = bytes_[index + removed];
        size_ -= removed;
        return true;
    }

    bool move_right() {
        if (cursor_ == size_) return false;
        cursor_ += codepoint_bytes(cursor_);
        return true;
    }

    [[nodiscard]] std::string_view viewport(const std::size_t characters,
                                            std::size_t& cursor_column) const {
        std::size_t cursor_character{};
        for (std::size_t position = 0U; position < cursor_; position += codepoint_bytes(position))
            ++cursor_character;
        std::size_t total = cursor_character;
        for (std::size_t position = cursor_; position < size_;
             position += codepoint_bytes(position))
            ++total;
        std::size_t start_character{};
        if (cursor_character >= characters) start_character = cursor_character - characters + 1U;
        if (cursor_ == size_ && total > characters) start_character = total - characters;
        std::size_t start{};
        for (std::size_t index = 0U; index < start_character; ++index)
            start += codepoint_bytes(start);
        std::size_t end = start;
        for (std::size_t index = 0U; index < characters && end < size_; ++index)
            end += codepoint_bytes(end);
        cursor_column = cursor_character - start_character;
        return {bytes_.data() + start, end - start};
    }

   private:
    [[nodiscard]] std::size_t codepoint_bytes(const std::size_t position) const {
        const auto first = static_cast<std::uint8_t>(bytes_[position]);
        if (first < 0x80U) return 1U;
        if ((first & 0xe0U) == 0xc0U) return 2U;
        if ((first & 0xf0U) == 0xe0U) return 3U;
        return 4U;
    }

    [[nodiscard]] std::size_t previous_codepoint(std::size_t position) const {
        --position;
        while (position != 0U && (static_cast<std::uint8_t>(bytes_[position]) & 0xc0U) == 0x80U)
            --position;
        return position;
    }

    std::array<char, Capacity + 1U> bytes_{};
    std::size_t size_{};
    std::size_t cursor_{};
};

struct HistoryEntry {
    std::array<char, 97U> input{};
    std::array<char, 225U> output{};
};

enum class Mode : std::uint8_t {
    home,
    menu,
    catalog,
    variables,
    list_editor,
    statistics,
    graph_setup,
    graph_view
};
enum class MenuCategory : std::uint8_t {
    math,
    trig,
    statistics,
    variables,
    lists,
    matrices,
    complex,
    probability
};
enum class MenuAction : std::uint8_t {
    insert,
    catalog,
    variable_browser,
    list_editor,
    one_var,
    regression,
    graph,
    toggle_angle,
    solver,
    matrices
};
enum class StatisticsView : std::uint8_t { one_var, regression };

struct MenuItem {
    const char* label;
    const char* insertion;
    MenuAction action{MenuAction::insert};
};

constexpr std::array<MenuItem, 22U> math_items{{
    {"CATALOG  all commands", "", MenuAction::catalog},
    {"Y= / Graph", "", MenuAction::graph},
    {"Numeric solver", "", MenuAction::solver},
    {"Matrix editor", "", MenuAction::matrices},
    {"√(  square root", "SQRT("},
    {"x²  square", "^2"},
    {"x^y  power", "^"},
    {"ABS(  absolute", "ABS("},
    {"LOG(  base 10", "LOG("},
    {"LN(  natural log", "LN("},
    {"EXP(  e^x", "EXP("},
    {"!  factorial", "!"},
    {"NCR(  combinations", "NCR("},
    {"NPR(  permutations", "NPR("},
    {"ROOT(x,n)", "ROOT("},
    {"GCD(a,b)", "GCD("},
    {"LCM(a,b)", "LCM("},
    {"ROUND(", "ROUND("},
    {"FLOOR(", "FLOOR("},
    {"CEIL(", "CEIL("},
    {"RAND()  random 0 to <1", "RAND()"},
    {"RANDINT(min,max)", "RANDINT("},
}};

constexpr std::array<MenuItem, 80U> catalog_items{{
    {"ABS(value)", "ABS("},
    {"ACOS(value)", "ACOS("},
    {"ANS", "ANS"},
    {"APPEND(list,value/list)", "APPEND("},
    {"ARG(complex)", "ARG("},
    {"ASIN(value)", "ASIN("},
    {"ATAN(value)", "ATAN("},
    {"ATAN2(y,x)", "ATAN2("},
    {"BINOMCDF(n,p,k)", "BINOMCDF("},
    {"BINOMPDF(n,p,k)", "BINOMPDF("},
    {"CEIL(value)", "CEIL("},
    {"COLS(matrix)", "COLS("},
    {"COMPLEX(real,imag)", "COMPLEX("},
    {"CONJ(complex)", "CONJ("},
    {"COS(value)", "COS("},
    {"COSH(x)", "COSH("},
    {"CROSS(a,b)", "CROSS("},
    {"CUMSUM(list)", "CUMSUM("},
    {"DEG(radians)", "DEG("},
    {"DET(matrix)", "DET("},
    {"DIFF(list)", "DIFF("},
    {"DOT(a,b)", "DOT("},
    {"EULER", "EULER"},
    {"EXP(value)", "EXP("},
    {"FACT(value)", "FACT("},
    {"FLOOR(value)", "FLOOR("},
    {"GCD(a,b)", "GCD("},
    {"GET(list,index)", "GET("},
    {"i", "i"},
    {"IDENTITY(size)", "IDENTITY("},
    {"IM(complex)", "IM("},
    {"INSTRING(text,find[,start])", "INSTRING("},
    {"INV(matrix)", "INV("},
    {"INVNORM(p[,mean,sd])", "INVNORM("},
    {"LCM(a,b)", "LCM("},
    {"LENGTH(text/list)", "LENGTH("},
    {"LINREG(x,y)", "LINREG("},
    {"LN(value)", "LN("},
    {"LOG(value)", "LOG("},
    {"MAT(rows,cols,list)", "MAT("},
    {"MAX(list)", "MAX("},
    {"MEAN(list)", "MEAN("},
    {"MEDIAN(list)", "MEDIAN("},
    {"MIN(list)", "MIN("},
    {"MOD(a,b)", "MOD("},
    {"NCR(n,r)", "NCR("},
    {"NORM(vector)", "NORM("},
    {"NORMALCDF(x[,mean,sd])", "NORMALCDF("},
    {"NORMALPDF(x[,mean,sd])", "NORMALPDF("},
    {"NPR(n,r)", "NPR("},
    {"PI", "PI"},
    {"POISSONCDF(mean,k)", "POISSONCDF("},
    {"POISSONPDF(mean,k)", "POISSONPDF("},
    {"POLAR(radius,angle)", "POLAR("},
    {"PRODUCT(list)", "PRODUCT("},
    {"PSTDDEV(list)", "PSTDDEV("},
    {"RAD(degrees)", "RAD("},
    {"RAND()", "RAND()"},
    {"RANDINT(min,max)", "RANDINT("},
    {"RE(complex)", "RE("},
    {"ROOT(value,n)", "ROOT("},
    {"ROUND(value[,places])", "ROUND("},
    {"ROWS(matrix)", "ROWS("},
    {"RREF(matrix)", "RREF("},
    {"SEQ(start,step,count)", "SEQ("},
    {"SIGN(x)", "SIGN("},
    {"SIN(value)", "SIN("},
    {"SINH(x)", "SINH("},
    {"SORTA(list)", "SORTA("},
    {"SORTD(list)", "SORTD("},
    {"SQRT(value)", "SQRT("},
    {"STDDEV(list)", "STDDEV("},
    {"SUB(text,start,length)", "SUB("},
    {"SUM(list)", "SUM("},
    {"SUMSQ(list)", "SUMSQ("},
    {"TAN(value)", "TAN("},
    {"TANH(x)", "TANH("},
    {"TRANSPOSE(matrix)", "TRANSPOSE("},
    {"TRUNC(x)", "TRUNC("},
    {"UNIT(vector)", "UNIT("},
}};

constexpr std::array<MenuItem, 13U> trig_items{{
    {"SIN(", "SIN("},
    {"COS(", "COS("},
    {"TAN(", "TAN("},
    {"ASIN(", "ASIN("},
    {"ACOS(", "ACOS("},
    {"ATAN(", "ATAN("},
    {"Mode / display", "", MenuAction::toggle_angle},
    {"ATAN2(y,x)", "ATAN2("},
    {"SINH(x)", "SINH("},
    {"COSH(x)", "COSH("},
    {"TANH(x)", "TANH("},
    {"RAD(degrees)", "RAD("},
    {"DEG(radians)", "DEG("},
}};

constexpr std::array<MenuItem, 11U> statistics_items{{
    {"1-Var / paired-list statistics", "", MenuAction::one_var},
    {"Regression / scatter plot", "", MenuAction::regression},
    {"MEAN(", "MEAN("},
    {"MEDIAN(", "MEDIAN("},
    {"STDDEV(  sample", "STDDEV("},
    {"PSTDDEV(  population", "PSTDDEV("},
    {"SUM(", "SUM("},
    {"MIN(", "MIN("},
    {"MAX(", "MAX("},
    {"LEN(", "LEN("},
    {"LINREG(x,y)", "LINREG("},
}};

constexpr std::array<MenuItem, 8U> variable_items{{
    {"Browse saved variables", "", MenuAction::variable_browser},
    {"\"text\"  string literal", "\""},
    {"ANS  last answer", "ANS"},
    {"π  pi", "PI"},
    {"e  Euler constant", "EULER"},
    {"LENGTH(  text/list length", "LENGTH("},
    {"INSTRING(text,find)", "INSTRING("},
    {"SUB(text,start,length)", "SUB("},
}};

constexpr std::array<MenuItem, 20U> list_items{{
    {"List editor", "", MenuAction::list_editor},
    {"SEQ(start,step,count)", "SEQ("},
    {"GET(list,index)", "GET("},
    {"CUMSUM(list)", "CUMSUM("},
    {"DIFF(list)", "DIFF("},
    {"APPEND(list,value)", "APPEND("},
    {"L1", "L1"},
    {"L2", "L2"},
    {"L3", "L3"},
    {"L4", "L4"},
    {"L5", "L5"},
    {"L6", "L6"},
    {"[  list literal", "["},
    {"SORTA(  ascending", "SORTA("},
    {"SORTD(  descending", "SORTD("},
    {"SUMSQ(  sum of squares", "SUMSQ("},
    {"NORM(  vector magnitude", "NORM("},
    {"UNIT(  unit vector", "UNIT("},
    {"DOT(a,b)  dot product", "DOT("},
    {"CROSS(a,b)  3D cross product", "CROSS("},
}};

constexpr std::array<MenuItem, 8U> matrix_items{{
    {"MAT(rows,cols,list)", "MAT("},
    {"IDENTITY(size)", "IDENTITY("},
    {"DET(matrix)", "DET("},
    {"INV(matrix)", "INV("},
    {"RREF(matrix)", "RREF("},
    {"TRANSPOSE(matrix)", "TRANSPOSE("},
    {"ROWS(matrix)", "ROWS("},
    {"COLS(matrix)", "COLS("},
}};
constexpr std::array<MenuItem, 6U> complex_items{{
    {"COMPLEX(real,imag)", "COMPLEX("},
    {"POLAR(radius,angle)", "POLAR("},
    {"RE(value)", "RE("},
    {"IM(value)", "IM("},
    {"CONJ(value)", "CONJ("},
    {"ARG(value)", "ARG("},
}};
constexpr std::array<MenuItem, 9U> probability_items{{
    {"NORMALPDF(x[,mean,sd])", "NORMALPDF("},
    {"NORMALCDF(x[,mean,sd])", "NORMALCDF("},
    {"INVNORM(p[,mean,sd])", "INVNORM("},
    {"BINOMPDF(n,p,k)", "BINOMPDF("},
    {"BINOMCDF(n,p,k)", "BINOMCDF("},
    {"POISSONPDF(mean,k)", "POISSONPDF("},
    {"POISSONCDF(mean,k)", "POISSONCDF("},
    {"RAND()  random 0 to <1", "RAND()"},
    {"RANDINT(min,max)", "RANDINT("},
}};
constexpr std::array<const char*, 8U> category_names{
    {"Math", "Trig", "Stat", "Vars", "List", "Matr", "Cplx", "Prob"}};

// Absolute category positions, independent of the visible scroll window.
constexpr std::string_view menu_shortcuts = "1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static_assert(math_items.size() <= menu_shortcuts.size() &&
              trig_items.size() <= menu_shortcuts.size() &&
              statistics_items.size() <= menu_shortcuts.size() &&
              variable_items.size() <= menu_shortcuts.size() &&
              list_items.size() <= menu_shortcuts.size() &&
              matrix_items.size() <= menu_shortcuts.size() &&
              complex_items.size() <= menu_shortcuts.size() &&
              probability_items.size() <= menu_shortcuts.size());

std::size_t menu_shortcut_index(std::uint32_t codepoint) {
    if (codepoint >= 'a' && codepoint <= 'z') codepoint -= 'a' - 'A';
    if (codepoint > 0x7fU) return std::string_view::npos;
    return menu_shortcuts.find(static_cast<char>(codepoint));
}

std::span<const MenuItem> category_items(const MenuCategory category) {
    switch (category) {
        case MenuCategory::math:
            return math_items;
        case MenuCategory::trig:
            return trig_items;
        case MenuCategory::statistics:
            return statistics_items;
        case MenuCategory::variables:
            return variable_items;
        case MenuCategory::lists:
            return list_items;
        case MenuCategory::matrices:
            return matrix_items;
        case MenuCategory::complex:
            return complex_items;
        case MenuCategory::probability:
            return probability_items;
    }
    return math_items;
}

template <std::size_t Capacity>
void copy_text(std::array<char, Capacity>& destination, const std::string_view source) {
    const std::size_t count = source.size() < Capacity - 1U ? source.size() : Capacity - 1U;
    for (std::size_t index = 0U; index < count; ++index) destination[index] = source[index];
    destination[count] = '\0';
}

template <std::size_t Capacity>
void insert_text(LineEditor<Capacity>& input, const char* text) {
    for (std::size_t index = 0U; text[index] != '\0'; ++index)
        if (!input.insert(static_cast<std::uint32_t>(static_cast<unsigned char>(text[index]))))
            break;
}

bool valid(const CalcApi* api) {
    return calc::sdk::compatible(api,
                                 CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                     CALC_CAPABILITY_INPUT | CALC_CAPABILITY_FILES |
                                     CALC_CAPABILITY_SHARED_FILES,
                                 16U) &&
           api->input != nullptr && api->files != nullptr && api->shared_files != nullptr &&
           api->input->poll_event != nullptr;
}

CalcResult save_state(const calc::sdk::SharedFiles& files, const State& state) {
    std::size_t size{};
    if (!store_writable) return CALC_ERROR_IO;
    if (picoos::calculator::serialize(state, persistence_buffer, size) != Error::none)
        return CALC_ERROR_NO_SPACE;
    return files.replace(application_id, variables_path,
                         std::span<const std::uint8_t>(persistence_buffer.data(), size));
}

CalcResult load_state(const calc::sdk::SharedFiles& files, State& state) {
    std::size_t size{};
    const CalcResult result = files.read(application_id, variables_path, persistence_buffer, size);
    if (result != CALC_OK) return result;
    return picoos::calculator::deserialize(
               std::span<const std::uint8_t>(persistence_buffer.data(), size), state) == Error::none
               ? CALC_OK
               : CALC_ERROR_IO;
}

CalcResult recover_store(const calc::sdk::SharedFiles& files, const State& state) {
    // Never replace a previous recovery copy. The user explicitly chooses this
    // operation with a second F9; opening an incompatible file never writes it.
    constexpr std::string_view backup = "variables-recovery.cvar";
    std::size_t size{};
    if (files.read(application_id, backup, persistence_buffer, size) != CALC_ERROR_NOT_FOUND)
        return CALC_ERROR_ALREADY_EXISTS;
    auto result = files.read(application_id, variables_path, persistence_buffer, size);
    if (result != CALC_OK) return result;
    result = files.replace(application_id, backup, {persistence_buffer.data(), size});
    if (result != CALC_OK) return result;
    store_writable = true;
    result = save_state(files, state);
    if (result != CALC_OK) store_writable = false;
    return result;
}

const char* angle_name(const State& state) {
    return state.angle_mode == State::AngleMode::degrees ? "DEG" : "RAD";
}

MenuCategory function_category(const std::uint32_t key, bool& matched) {
    matched = true;
    switch (key) {
        case CALC_KEY_MENU:
            return MenuCategory::math;
        case CALC_KEY_FUNCTION_2:
            return MenuCategory::trig;
        case CALC_KEY_FUNCTION_3:
            return MenuCategory::statistics;
        case CALC_KEY_FUNCTION_4:
            return MenuCategory::variables;
        case CALC_KEY_FUNCTION_5:
            return MenuCategory::lists;
        default:
            matched = false;
            return MenuCategory::math;
    }
}

bool function_list_index(const std::uint32_t key, std::size_t& index) {
    switch (key) {
        case CALC_KEY_MENU:
            index = 0U;
            return true;
        case CALC_KEY_FUNCTION_2:
            index = 1U;
            return true;
        case CALC_KEY_FUNCTION_3:
            index = 2U;
            return true;
        case CALC_KEY_FUNCTION_4:
            index = 3U;
            return true;
        case CALC_KEY_FUNCTION_5:
            index = 4U;
            return true;
        case CALC_KEY_FUNCTION_6:
            index = 5U;
            return true;
        default:
            return false;
    }
}

#include "workbench.hpp"

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api, const CalcLaunchInfo* launch) {
    if (!valid(api) || launch == nullptr) return CALC_ERROR_INCOMPATIBLE_ABI;
    if (launch_marker < 0x43414c43U) return CALC_ERROR_IO;
    launch_marker = launch_marker + 1U;

    const calc::sdk::Canvas canvas(api->display);
    const calc::sdk::SharedFiles shared(api->shared_files);
    State& state = calculator_state;
    picoos::calculator::reset_state(state);
    const CalcResult load_result = load_state(shared, state);
    calc::sdk::SecureRandom random(api);
    state.random_context = &random;
    state.random_bits = [](void* context, std::uint64_t& bits) {
        std::array<std::uint8_t, 8> bytes{};
        if (static_cast<calc::sdk::SecureRandom*>(context)->fill(bytes) != CALC_OK) return false;
        bits = 0;
        for (unsigned i = 0; i < bytes.size(); ++i) bits |= static_cast<std::uint64_t>(bytes[i]) << (i * 8U);
        return true;
    };
    store_writable = load_result == CALC_OK || load_result == CALC_ERROR_NOT_FOUND;
    static Workbench workbench;
    workbench.initialize(api, state);
    for (std::size_t i = 0; i < 6; ++i) list_names[i] = workbench.list_name(i);
    const char* status = load_result == CALC_OK ? "Variables loaded • arrows recall/edit"
                         : load_result == CALC_ERROR_NOT_FOUND
                             ? "Ready • type an expression"
                             : "Store incompatible • F9 recovery (file kept)";
    bool recovery_confirm{};

    std::array<HistoryEntry, 8U> history{};
    std::size_t history_count{};
    std::size_t history_recall{};
    LineEditor<96U> input;
    VariableGridContext variable_grid_context{&state};
    std::array<calc::ui::DataGridColumn, 3U> variable_columns{{
        {"Name", 92U},
        {"Type", 52U},
        {"Value", 160U},
    }};
    calc::ui::Style variable_grid_style = calc::ui::default_style;
    variable_grid_style.foreground = foreground;
    variable_grid_style.background = panel;
    variable_grid_style.border = muted;
    variable_grid_style.focus = selected;
    variable_grid_style.accent = accent;
    calc::ui::DataGrid<96U> variable_grid(1U, {8, 48, 304U, 216U}, variable_grid_style);
    variable_grid.set_row_height(20U);
    variable_grid.set_data(state.variable_count, variable_columns,
                           {&variable_grid_context, VariableGridContext::read, nullptr});
    variable_grid.set_focused(true);
    ListGridContext list_grid_context{&state, api->shared_files};
    std::array<calc::ui::DataGridColumn, 6U> list_columns{{
        {"L1", 100U, true, true},
        {"L2", 100U, true, true},
        {"L3", 100U, true, true},
        {"L4", 100U, true, true},
        {"L5", 100U, true, true},
        {"L6", 100U, true, true},
    }};
    calc::ui::DataGrid<48U> list_grid(2U, {8, 38, 304U, 220U}, variable_grid_style);
    list_grid.set_focus_color(calc::ui::default_style.focus);
    list_grid.set_row_height(20U);
    list_grid.set_data(picoos::calculator::maximum_list_items, list_columns,
                       {&list_grid_context, ListGridContext::read, ListGridContext::write});
    list_grid.set_focused(true);
    Mode mode{Mode::home};
    MenuCategory menu_category{MenuCategory::math};
    std::size_t menu_selected{};
    std::size_t menu_scroll{};
    std::size_t selected_list{};
    std::size_t pending_variable_delete{picoos::calculator::maximum_variables};
    // Retain small rendered values, not a framebuffer. Ordinary edits must not
    // erase the LCD before repainting it; present() is not a buffered swap.
    struct PaintState {
        bool valid{}, rejected{};
        Mode mode{};
        MenuCategory category{};
        std::size_t selection{}, scroll{}, cursor{}, variables{};
        std::array<HistoryEntry, 4U> history{};
        std::array<char, 97U> input{};
        std::array<char, 128U> status{};
        std::array<char, 48U> coordinate{};
    };
    static PaintState painted;
    painted = {};
    bool full_paint{true};

    auto draw_status = [&](const int y) -> CalcResult {
        if (!full_paint && std::string_view(painted.status.data()) == status) return CALC_OK;
        auto result = canvas.rectangle(7, y, 313U, 8U, background);
        if (result == CALC_OK) result = canvas.text(7, y, status, muted);
        if (result == CALC_OK) copy_text(painted.status, status);
        return result;
    };

    auto toggle_angle = [&]() {
        workbench.open(Workbench::Page::options);
        mode = Mode::graph_setup;
    };
    auto push_history = [&](const std::string_view expression, const char* result_text) {
        if (history_count == history.size()) {
            for (std::size_t index = 1U; index < history.size(); ++index)
                history[index - 1U] = history[index];
            --history_count;
        }
        copy_text(history[history_count].input, expression);
        copy_text(history[history_count].output, result_text);
        ++history_count;
        history_recall = history_count;
    };

    auto calculate = [&](const std::string_view expression) -> Error {
        Value value;
        bool assigned{};
        transaction_state = state;
        const Error error =
            picoos::calculator::evaluate(transaction_state, expression, value, assigned);
        if (error != Error::none) {
            push_history(expression, picoos::calculator::error_text(error));
            status = "Correct the expression and try again";
            return error;
        }
        std::array<char, 225U> formatted{};
        std::size_t length{};
        if (!picoos::calculator::format_value(value, formatted.data(), formatted.size(), length,
                                              workbench.document.format,
                                              workbench.document.precision))
            copy_text(formatted, "Large result • Enter on empty line for details");
        const CalcResult saved = save_state(shared, transaction_state);
        if (saved == CALC_OK) {
            state = transaction_state;
            workbench.invalidate();
        }
        push_history(expression, saved == CALC_OK ? formatted.data()
                                                  : "SD SAVE FAILED • previous values retained");
        variable_grid.set_row_count(state.variable_count);
        status = saved == CALC_OK ? (assigned ? "Variable saved • Enter for details"
                                              : "Answer saved • Enter for details")
                                  : "Save failed; edit kept, values unchanged";
        return saved == CALC_OK ? Error::none : Error::corrupt_data;
    };

    auto select_menu = [&](const MenuCategory category) {
        menu_category = category;
        menu_selected = 0U;
        menu_scroll = 0U;
        mode = Mode::menu;
    };

    auto open_catalog = [&]() {
        menu_selected = 0U;
        menu_scroll = 0U;
        mode = Mode::catalog;
        status = "Type a letter to jump • Enter pastes";
    };

    auto open_list_editor = [&]() {
        mode = Mode::list_editor;
        const auto current = list_grid.selected_cell();
        static_cast<void>(list_grid.select_cell({current.row, selected_list}));
        list_grid.set_focused(true);
        status = "Type to replace • Enter saves and advances";
    };

    auto open_graph_setup = [&]() {
        mode = Mode::graph_setup;
        workbench.open(Workbench::Page::functions);
    };
    auto open_variable_browser = [&]() {
        mode = Mode::variables;
        pending_variable_delete = picoos::calculator::maximum_variables;
        variable_grid.set_row_count(state.variable_count);
        variable_grid.set_focused(true);
        status = state.variable_count == 0U ? "Create one with name=value on Home"
                                            : "Named numbers • lists • UTF-8 text";
    };

    auto recall_history = [&](const bool older) {
        if (history_count == 0U) return;
        if (older) {
            if (history_recall > 0U) --history_recall;
        } else if (history_recall < history_count)
            ++history_recall;
        if (history_recall == history_count)
            input.clear();
        else
            static_cast<void>(input.assign(history[history_recall].input.data()));
        status = "History recalled • edit then Enter";
    };

    auto draw_header = [&](const std::string_view title) -> CalcResult {
        CalcResult result = canvas.rectangle(0, 0, 320U, 29U, panel);
        if (result == CALC_OK) result = canvas.text(8, 5, title, accent, 2U);
        if (result == CALC_OK) result = canvas.text(286, 9, angle_name(state), secondary);
        return result;
    };

    auto redraw_home = [&]() -> CalcResult {
        CalcResult result = full_paint ? canvas.clear(background) : static_cast<CalcResult>(CALC_OK);
        if (result == CALC_OK && full_paint) result = draw_header("Calculator");
        const std::size_t visible = history_count < 4U ? history_count : 4U;
        const std::size_t first = history_count - visible;
        for (std::size_t row = 0U; result == CALC_OK && row < 4U; ++row) {
            const HistoryEntry empty{};
            const auto& entry = row < visible ? history[first + row] : empty;
            if (!full_paint && entry.input == painted.history[row].input &&
                entry.output == painted.history[row].output) continue;
            const std::int32_t y = 36 + static_cast<std::int32_t>(row * 43U);
            if (!full_paint) result = canvas.rectangle(0, y, 320U, 43U, background);
            if (result == CALC_OK)
                result = canvas.text(10, y, entry.input.data(), secondary);
            if (result == CALC_OK)
                result = canvas.text(22, y + 16, entry.output.data(), foreground);
            painted.history[row] = entry;
        }
        if (result == CALC_OK && full_paint) {
            result = canvas.rectangle(7, 211, 306U, 43U, panel);
            if (result == CALC_OK) result = canvas.text(13, 226, ">", accent);
        }
        std::size_t cursor_column{};
        const std::string_view view = input.viewport(45U, cursor_column);
        if (result == CALC_OK && (full_paint || view != painted.input.data() ||
                                  cursor_column != painted.cursor)) {
            result = canvas.rectangle(27, 225, 276U, 9U, panel);
            if (result == CALC_OK) result = canvas.text(27, 226, view, foreground);
            if (result == CALC_OK)
                result = canvas.rectangle(27 + static_cast<std::int32_t>(cursor_column * 6U),
                                          225, 1U, 9U, accent);
            copy_text(painted.input, view);
            painted.cursor = cursor_column;
        }
        if (result == CALC_OK) result = draw_status(260);
        if (result == CALC_OK && full_paint)
            result = canvas.text(7, 279, "F1 Math F2 Trig F3 Stat F4 Vars F5 Graph", secondary);
        if (result == CALC_OK && full_paint)
            result = canvas.text(7, 297, "F6 Mode F7 Lists F8 Ans F9 Clear F10 Exit", foreground);
        return result == CALC_OK ? canvas.present() : result;
    };

    auto redraw_menu = [&]() -> CalcResult {
        CalcResult result = full_paint ? canvas.clear(background) : static_cast<CalcResult>(CALC_OK);
        const bool category_changed = full_paint || painted.category != menu_category;
        const bool rows_changed = category_changed || painted.scroll != menu_scroll;
        if (result == CALC_OK && category_changed)
            result = draw_header(category_names[static_cast<std::size_t>(menu_category)]);
        if (result == CALC_OK && category_changed)
            result = canvas.rectangle(0, 30, 320U, 21U, background);
        for (std::size_t index = 0U; category_changed && result == CALC_OK && index < category_names.size(); ++index) {
            const std::int32_t x = static_cast<std::int32_t>(index * 40U);
            if (index == static_cast<std::size_t>(menu_category))
                result = canvas.rectangle(x, 30, 40U, 21U, selected);
            if (result == CALC_OK)
                result = canvas.text(
                    x + 5, 36, category_names[index],
                    index == static_cast<std::size_t>(menu_category) ? foreground : muted);
        }
        const auto items = category_items(menu_category);
        constexpr std::size_t visible = 9U;
        for (std::size_t row = 0U; result == CALC_OK && row < visible; ++row) {
            const std::size_t index = menu_scroll + row;
            if (!rows_changed && (painted.selection == menu_selected ||
                (index != painted.selection && index != menu_selected))) continue;
            const std::int32_t y = 61 + static_cast<std::int32_t>(row * 23U);
            result = canvas.rectangle(6, y - 4, 308U, 20U,
                                      index == menu_selected ? selected : background);
            if (index >= items.size()) continue;
            std::array<char, 3U> number{{menu_shortcuts[index], ':', '\0'}};
            if (result == CALC_OK) result = canvas.text(12, y, number.data(), accent);
            if (result == CALC_OK)
                result = canvas.text(32, y, items[index].label,
                                     index == menu_selected ? foreground : secondary);
        }
        if (result == CALC_OK && full_paint)
            result = canvas.text(7, 278, "←/→ category  ↑/↓ choose  Enter insert", foreground);
        if (result == CALC_OK && full_paint) result = canvas.text(7, 298, "1-9 0 A-Z fixed shortcuts  Esc home", muted);
        return result == CALC_OK ? canvas.present() : result;
    };

    auto redraw_variables = [&]() -> CalcResult {
        CalcResult result = full_paint ? canvas.clear(background) : static_cast<CalcResult>(CALC_OK);
        if (result == CALC_OK && full_paint) result = draw_header("Variables");
        if (result == CALC_OK && !full_paint && painted.variables != state.variable_count)
            result = canvas.rectangle(8, 48, 304U, 216U, background);
        if (result == CALC_OK && state.variable_count == 0U &&
            (full_paint || painted.variables != 0U)) {
            result = canvas.text(18, 82, "No saved variables", accent, 2U);
            if (result == CALC_OK)
                result = canvas.text(18, 116, "Home example: radius=12.5", secondary);
            if (result == CALC_OK)
                result = canvas.text(18, 136, "Text example: note=\"inspect ID\"", secondary);
        } else if (result == CALC_OK && state.variable_count != 0U)
            result = full_paint ? variable_grid.draw(canvas) : variable_grid.draw_updates(canvas);
        if (result == CALC_OK) result = draw_status(276);
        if (result == CALC_OK && full_paint)
            result = canvas.text(7, 298, "Enter paste  F9 delete  Esc home", foreground);
        return result == CALC_OK ? canvas.present() : result;
    };

    auto redraw_catalog = [&]() -> CalcResult {
        CalcResult result = full_paint ? canvas.clear(background) : static_cast<CalcResult>(CALC_OK);
        if (result == CALC_OK && full_paint) result = draw_header("CATALOG");
        constexpr std::size_t visible = 10U;
        for (std::size_t row = 0U; result == CALC_OK && row < visible; ++row) {
            const std::size_t index = menu_scroll + row;
            if (!full_paint && painted.scroll == menu_scroll &&
                (painted.selection == menu_selected ||
                 (index != painted.selection && index != menu_selected))) continue;
            const std::int32_t y = 48 + static_cast<std::int32_t>(row * 22U);
            result = canvas.rectangle(6, y - 4, 308U, 20U,
                                      index == menu_selected ? selected : background);
            if (index >= catalog_items.size()) continue;
            if (result == CALC_OK)
                result = canvas.text(13, y, catalog_items[index].label,
                                     index == menu_selected ? foreground : secondary);
        }
        if (result == CALC_OK) result = draw_status(276);
        if (result == CALC_OK && full_paint)
            result = canvas.text(7, 298, "Letter jump  Enter paste  Esc home", foreground);
        return result == CALC_OK ? canvas.present() : result;
    };

    auto redraw_list_editor = [&]() -> CalcResult {
        CalcResult result = full_paint ? canvas.clear(background) : static_cast<CalcResult>(CALC_OK);
        if (result == CALC_OK && full_paint) result = draw_header("List editor");
        if (full_paint)
            for (std::size_t i = 0; i < 6; ++i) list_columns[i] = {list_names[i], 100U, true, true};
        if (result == CALC_OK)
            result = full_paint ? list_grid.draw(canvas) : list_grid.draw_updates(canvas);
        const auto cell = list_grid.selected_cell();
        std::array<char, 48U> coordinate{};
        std::size_t coordinate_size{};
        for (char c : list_names[cell.column]) coordinate[coordinate_size++] = c;
        coordinate[coordinate_size++] = '[';
        std::array<char, 8U> row{};
        std::size_t row_size{};
        static_cast<void>(picoos::calculator::format_number(static_cast<double>(cell.row + 1U),
                                                            row.data(), row.size(), row_size));
        for (std::size_t index = 0U; index < row_size; ++index)
            coordinate[coordinate_size++] = row[index];
        coordinate[coordinate_size++] = ']';
        if (result == CALC_OK && (full_paint || coordinate != painted.coordinate ||
                                 painted.rejected != list_grid.commit_rejected())) {
            result = canvas.rectangle(7, 264, 306U, 8U, background);
            if (result == CALC_OK)
            result = canvas.text(7, 264, std::string_view(coordinate.data(), coordinate_size),
                                 list_grid.commit_rejected() ? accent : secondary);
            painted.coordinate = coordinate;
            painted.rejected = list_grid.commit_rejected();
        }
        if (result == CALC_OK) result = draw_status(277);
        if (result == CALC_OK && full_paint)
            result = canvas.text(7, 290, "F1-F6 jump  F8 columns  F9 delete", foreground);
        if (result == CALC_OK && full_paint)
            result = canvas.text(7, 305, "Type edit  Enter save  Esc home", muted);
        return result == CALC_OK ? canvas.present() : result;
    };

    auto redraw = [&]() -> CalcResult {
        full_paint = !painted.valid || painted.mode != mode;
        CalcResult result;
        if (mode == Mode::home) result = redraw_home();
        else if (mode == Mode::menu) result = redraw_menu();
        else if (mode == Mode::catalog) result = redraw_catalog();
        else if (mode == Mode::variables) result = redraw_variables();
        else if (mode == Mode::list_editor) result = redraw_list_editor();
        else result = workbench.draw(canvas, full_paint);
        painted.valid = result == CALC_OK;
        painted.mode = mode;
        painted.category = menu_category;
        painted.selection = menu_selected;
        painted.scroll = menu_scroll;
        painted.variables = state.variable_count;
        return result;
    };

    auto activate_menu_item = [&]() {
        const auto items = category_items(menu_category);
        if (menu_selected >= items.size()) return;
        const MenuItem& item = items[menu_selected];
        if (item.action == MenuAction::catalog)
            open_catalog();
        else if (item.action == MenuAction::graph)
            open_graph_setup();
        else if (item.action == MenuAction::solver) {
            mode = Mode::graph_setup;
            workbench.open(Workbench::Page::solver);
        } else if (item.action == MenuAction::matrices) {
            mode = Mode::graph_setup;
            workbench.open(Workbench::Page::matrix_setup);
        } else if (item.action == MenuAction::variable_browser)
            open_variable_browser();
        else if (item.action == MenuAction::list_editor)
            open_list_editor();
        else if (item.action == MenuAction::one_var) {
            mode = Mode::graph_setup;
            workbench.open(Workbench::Page::statistics);
        } else if (item.action == MenuAction::regression) {
            mode = Mode::graph_setup;
            workbench.open(Workbench::Page::statistics);
        } else if (item.action == MenuAction::toggle_angle) {
            toggle_angle();
        } else {
            insert_text(input, item.insertion);
            mode = Mode::home;
            status = "Command inserted • fill arguments";
        }
    };

    if ((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) {
        state.angle_mode = State::AngleMode::degrees;
        if (calculate("SIN(30)") != Error::none || calculate("L1=[1,2,3]") != Error::none ||
            calculate("L2=[3,5,7]") != Error::none || calculate("LINREG(L1,L2)") != Error::none ||
            calculate("project=\"PicoCalc\"") != Error::none ||
            calculate("label=project+\" calculator\"") != Error::none ||
            calculate("CROSS({1,0,0},{0,1,0})") != Error::none ||
            calculate("SQRT(SUMSQ({3,4}))") != Error::none ||
            calculate("UNIT({3,4})") != Error::none)
            return CALC_ERROR_IO;
        picoos::calculator::reset_state(state);
        if (load_state(shared, state) != CALC_OK) return CALC_ERROR_IO;
        LinearRegression regression;
        const Value* restored_l1 = list_value(state, 0U);
        const Value* restored_l2 = list_value(state, 1U);
        const Value* restored_label = picoos::calculator::find_variable(state, "label");
        if (restored_l1 == nullptr || restored_l2 == nullptr || restored_label == nullptr ||
            !restored_label->is_string ||
            picoos::calculator::linear_regression(*restored_l1, *restored_l2, regression) !=
                Error::none ||
            regression.slope != 2.0 || regression.intercept != 1.0 || regression.r_squared != 1.0)
            return CALC_ERROR_IO;
        open_list_editor();
        if (!list_grid.select_cell({0U, 2U})) return CALC_ERROR_IO;
        for (const char c : std::string_view("1/8")) {
            CalcInputEvent typed{sizeof(CalcInputEvent),
                                 CALC_INPUT_EVENT_TEXT,
                                 CALC_KEY_NONE,
                                 0U,
                                 static_cast<std::uint32_t>(c),
                                 0U};
            static_cast<void>(list_grid.handle(typed));
        }
        CalcInputEvent commit{
            sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN, CALC_KEY_CONFIRM, 0U, 0U, 0U};
        if (list_grid.handle(commit) != calc::ui::Action::changed ||
            list_grid.selected_cell().row != 1U)
            return CALC_ERROR_IO;
        const Value* edited = list_value(state, 2U);
        if (edited == nullptr || edited->items[0] != 0.125) return CALC_ERROR_IO;
        if (redraw() != CALC_OK) return CALC_ERROR_IO;
        workbench.open(Workbench::Page::plot);
        mode = Mode::graph_setup;
        status = "Y1 = X^2-4";
        return redraw();
    }

    CalcResult result = redraw();
    if (result != CALC_OK) return result;
    for (;;) {
        CalcInputEvent event{
            sizeof(CalcInputEvent), CALC_INPUT_EVENT_NONE, CALC_KEY_NONE, 0U, 0U, 0U};
        result = workbench.poll_event(event);
        if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
        if (result == CALC_ERROR_WOULD_BLOCK) {
            api->core->sleep_milliseconds(api->core->context, 10U);
            continue;
        }
        if (result != CALC_OK) return result;

        const bool key_down = event.type == CALC_INPUT_EVENT_KEY_DOWN;
        if (!key_down || event.key != CALC_KEY_FUNCTION_9) recovery_confirm = false;

        if (mode == Mode::home) {
            bool matched{};
            if (key_down) {
                if (event.key == CALC_KEY_FUNCTION_5)
                    open_graph_setup();
                else if (event.key == CALC_KEY_FUNCTION_4)
                    open_variable_browser();
                else {
                    const MenuCategory category = function_category(event.key, matched);
                    if (matched)
                        select_menu(category);
                    else if (event.key == CALC_KEY_FUNCTION_6)
                        toggle_angle();
                    else if (event.key == CALC_KEY_FUNCTION_7)
                        open_list_editor();
                    else if (event.key == CALC_KEY_FUNCTION_8) {
                        insert_text(input, "ANS");
                        status = "ANS inserted";
                    } else if (event.key == CALC_KEY_FUNCTION_9) {
                        if (!store_writable) {
                            if (!recovery_confirm) {
                                recovery_confirm = true;
                                status = "F9 again: back up old store, start a new one";
                            } else {
                                const auto recovered = recover_store(shared, state);
                                recovery_confirm = false;
                                status = recovered == CALC_OK
                                             ? "Old file backed up • new store ready"
                                         : recovered == CALC_ERROR_ALREADY_EXISTS
                                             ? "Recovery copy exists; move it before retrying"
                                             : "Recovery failed; original file kept";
                            }
                        } else {
                            if (!input.empty())
                                input.clear();
                            else
                                history_count = 0U;
                            history_recall = history_count;
                            status = "Cleared";
                        }
                    } else if (event.key == CALC_KEY_TAB)
                        select_menu(MenuCategory::math);
                    else if (event.key == CALC_KEY_CONFIRM) {
                        if (!input.empty()) {
                            if (calculate(input.text()) == Error::none) input.clear();
                        } else {
                            workbench.open(Workbench::Page::result);
                            mode = Mode::graph_setup;
                        }
                    } else if (event.key == CALC_KEY_BACKSPACE) {
                        static_cast<void>(input.backspace());
                    } else if (event.key == CALC_KEY_BACK)
                        status = "Already home • F10 exits";
                    else if (event.key == CALC_KEY_HOME ||
                             (event.key == CALC_KEY_LEFT &&
                              (event.modifiers & CALC_INPUT_MODIFIER_SHIFT) != 0U))
                        input.move_home();
                    else if (event.key == CALC_KEY_END ||
                             (event.key == CALC_KEY_RIGHT &&
                              (event.modifiers & CALC_INPUT_MODIFIER_SHIFT) != 0U))
                        input.move_end();
                    else if (event.key == CALC_KEY_DELETE)
                        static_cast<void>(input.delete_forward());
                    else if (event.key == CALC_KEY_LEFT)
                        static_cast<void>(input.move_left());
                    else if (event.key == CALC_KEY_RIGHT)
                        static_cast<void>(input.move_right());
                    else if (event.key == CALC_KEY_UP)
                        recall_history(true);
                    else if (event.key == CALC_KEY_DOWN)
                        recall_history(false);
                    else
                        continue;
                }
            } else if (event.type == CALC_INPUT_EVENT_TEXT) {
                if (!input.insert(event.codepoint)) continue;
                history_recall = history_count;
                status = "Enter evaluates • arrows edit/recall";
            } else
                continue;
        } else if (mode == Mode::menu) {
            bool matched{};
            if (key_down) {
                const MenuCategory category = function_category(event.key, matched);
                if (matched)
                    select_menu(category);
                else if (event.key == CALC_KEY_FUNCTION_6) {
                    toggle_angle();
                } else if (event.key == CALC_KEY_FUNCTION_7)
                    open_list_editor();
                else if (event.key == CALC_KEY_FUNCTION_8) {
                    insert_text(input, "ANS");
                    mode = Mode::home;
                    status = "ANS inserted";
                } else if (event.key == CALC_KEY_BACK)
                    mode = Mode::home;
                else if (event.key == CALC_KEY_LEFT) {
                    const std::size_t current = static_cast<std::size_t>(menu_category);
                    select_menu(static_cast<MenuCategory>((current + 7U) % 8U));
                } else if (event.key == CALC_KEY_RIGHT || event.key == CALC_KEY_TAB) {
                    const std::size_t current = static_cast<std::size_t>(menu_category);
                    select_menu(static_cast<MenuCategory>((current + 1U) % 8U));
                } else if (event.key == CALC_KEY_UP) {
                    if (menu_selected != 0U) --menu_selected;
                } else if (event.key == CALC_KEY_DOWN) {
                    if (menu_selected + 1U < category_items(menu_category).size()) ++menu_selected;
                } else if (event.key == CALC_KEY_CONFIRM)
                    activate_menu_item();
                else
                    continue;
            } else if (event.type == CALC_INPUT_EVENT_TEXT) {
                const std::size_t selection = menu_shortcut_index(event.codepoint);
                if (selection >= category_items(menu_category).size()) continue;
                menu_selected = selection;
                activate_menu_item();
            } else
                continue;
            constexpr std::size_t visible = 9U;
            if (menu_selected < menu_scroll)
                menu_scroll = menu_selected;
            else if (menu_selected >= menu_scroll + visible)
                menu_scroll = menu_selected - visible + 1U;
        } else if (mode == Mode::catalog) {
            if (key_down && event.key == CALC_KEY_BACK)
                mode = Mode::home;
            else if (key_down && event.key == CALC_KEY_UP) {
                if (menu_selected != 0U) --menu_selected;
            } else if (key_down && event.key == CALC_KEY_DOWN) {
                if (menu_selected + 1U < catalog_items.size()) ++menu_selected;
            } else if (key_down && event.key == CALC_KEY_CONFIRM) {
                insert_text(input, catalog_items[menu_selected].insertion);
                mode = Mode::home;
                status = "Command pasted from CATALOG";
            } else if (event.type == CALC_INPUT_EVENT_TEXT &&
                       ((event.codepoint >= 'A' && event.codepoint <= 'Z') ||
                        (event.codepoint >= 'a' && event.codepoint <= 'z'))) {
                const char letter = static_cast<char>(
                    event.codepoint >= 'a' ? event.codepoint - ('a' - 'A') : event.codepoint);
                for (std::size_t index = 0U; index < catalog_items.size(); ++index) {
                    if (catalog_items[index].label[0] == letter) {
                        menu_selected = index;
                        break;
                    }
                }
                status = "Letter jump • Enter pastes command";
            } else
                continue;
            constexpr std::size_t visible = 10U;
            if (menu_selected < menu_scroll)
                menu_scroll = menu_selected;
            else if (menu_selected >= menu_scroll + visible)
                menu_scroll = menu_selected - visible + 1U;
        } else if (mode == Mode::variables) {
            if (key_down && event.key == CALC_KEY_BACK) {
                mode = Mode::home;
                pending_variable_delete = picoos::calculator::maximum_variables;
            } else if (key_down && event.key == CALC_KEY_FUNCTION_9) {
                if (state.variable_count == 0U) {
                    status = "No variables to delete";
                } else {
                    const std::size_t row = variable_grid.selected_cell().row;
                    if (row >= state.variable_count) continue;
                    if (pending_variable_delete != row) {
                        pending_variable_delete = row;
                        status = "Press F9 again to delete selected variable";
                    } else {
                        transaction_state = state;
                        static_cast<void>(
                            picoos::calculator::erase_variable(transaction_state, row));
                        const auto saved = save_state(shared, transaction_state);
                        if (saved == CALC_OK) {
                            state = transaction_state;
                            workbench.invalidate();
                        }
                        variable_grid.set_row_count(state.variable_count);
                        pending_variable_delete = picoos::calculator::maximum_variables;
                        status = saved == CALC_OK ? "Variable deleted" : "SD save failed";
                    }
                }
            } else {
                const calc::ui::Action action = variable_grid.handle(event);
                if (action == calc::ui::Action::activated && state.variable_count != 0U) {
                    const std::size_t row = variable_grid.selected_cell().row;
                    if (row < state.variable_count) {
                        insert_text(input, state.variables[row].name.data());
                        mode = Mode::home;
                        status = "Variable pasted • Enter recalls value";
                    }
                } else if (action == calc::ui::Action::ignored)
                    continue;
                else
                    pending_variable_delete = picoos::calculator::maximum_variables;
            }
        } else if (mode == Mode::graph_setup) {
            if (workbench.handle(event)) {
                mode =
                    workbench.page() == Workbench::Page::columns ? Mode::list_editor : Mode::home;
                status = workbench.message;
                for (std::size_t i = 0; i < 6; ++i) list_names[i] = workbench.list_name(i);
                variable_grid.set_row_count(state.variable_count);
            }
        } else {
            std::size_t function_list{};
            if (key_down && !list_grid.editing() && event.key == CALC_KEY_FUNCTION_8) {
                workbench.open(Workbench::Page::columns);
                mode = Mode::graph_setup;
            } else if (key_down && !list_grid.editing() &&
                       function_list_index(event.key, function_list)) {
                selected_list = function_list;
                static_cast<void>(
                    list_grid.select_cell({list_grid.selected_cell().row, selected_list}));
                status = "List selected • type to replace a cell";
            } else if (key_down && !list_grid.editing() && event.key == CALC_KEY_FUNCTION_9) {
                const auto cell = list_grid.selected_cell();
                transaction_state = state;
                if (picoos::calculator::erase_list_cell(transaction_state, list_names[cell.column],
                                                        cell.row)) {
                    const auto saved = save_state(shared, transaction_state);
                    if (saved == CALC_OK) {
                        state = transaction_state;
                        workbench.invalidate();
                        list_grid.invalidate(); // Deletion shifts all following values.
                    }
                    variable_grid.set_row_count(state.variable_count);
                    status = saved == CALC_OK ? "Cell cleared" : "SD save failed; cell retained";
                } else
                    status = "Cell is already empty";
            } else if (key_down && event.key == CALC_KEY_BACK && !list_grid.editing()) {
                mode = Mode::home;
            } else {
                const bool tab = key_down && event.key == CALC_KEY_TAB;
                const calc::ui::Action action = list_grid.handle(event);
                if (list_grid.commit_rejected()) {
                    status = list_grid_context.last_error == Error::none ? "Cell value was rejected"
                             : list_grid_context.last_error == Error::corrupt_data
                                 ? "SD save failed; cell unchanged"
                                 : picoos::calculator::error_text(list_grid_context.last_error);
                } else if (action == calc::ui::Action::changed) {
                    variable_grid.set_row_count(state.variable_count);
                    status = "Cell saved";
                    workbench.invalidate();
                } else if (action == calc::ui::Action::ignored && !tab) {
                    continue;
                }
                if (tab && !list_grid.editing() && !list_grid.commit_rejected()) {
                    const auto cell = list_grid.selected_cell();
                    selected_list = (cell.column + 1U) % list_names.size();
                    static_cast<void>(list_grid.select_cell({cell.row, selected_list}));
                    status = "Next list selected";
                } else {
                    selected_list = list_grid.selected_cell().column;
                }
            }
        }

        result = redraw();
        if (result != CALC_OK) return result;
    }
}
