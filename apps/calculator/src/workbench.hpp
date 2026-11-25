// Included inside the application's private namespace, after its drawing helpers.
namespace engine = picoos::calculator;

class Workbench {
   public:
    enum class Page {
        functions,
        window,
        plot,
        trace,
        table,
        analysis,
        solver,
        options,
        columns,
        statistics,
        matrix_setup,
        matrix,
        display,
        result
    };
    engine::WorkspaceDocument document{};
    bool exit_requested{};
    const char* message = "Ready";

    void initialize(const CalcApi* api, State& state) {
        api_ = api;
        state_ = &state;
        document.reset();
        exit_requested = false;
        pending_count_ = 0U;
        cancelled_ = false;
        input_error_ = CALC_OK;
        dirty_ = true;
        calc::sdk::VersionedSettings<engine::workspace_payload_size> settings(api->files,
                                                                              settings_path);
        const auto loaded = settings.load();
        if (loaded.state == calc::sdk::SettingsLoadState::loaded && loaded.schema == 3U &&
            engine::decode_workspace(loaded.payload, document))
            message = "Workspace restored";
        else if (loaded.state != calc::sdk::SettingsLoadState::missing)
            message = "Old or damaged settings ignored";
        apply_modes();
        style_ = calc::ui::default_style;
        style_.foreground = foreground;
        style_.background = panel;
        style_.border = muted;
        style_.focus = accent;
        style_.accent = accent;
        style_.padding = 4;
        for (auto& field : fields_) field.set_style(style_);
        for (auto& box : checks_) box.set_style(style_);
        for (auto& button : buttons_) button.set_style(style_);
        curve_.set_style(style_);
        operation_.set_style(style_);
        grid_.set_style(style_);
        grid_.set_row_height(23U);
        auto trace_style = style_;
        trace_style.padding = 0U;
        trace_style.background = background;
        trace_x_label_.set_style(trace_style);
        trace_x_label_.set_foreground(secondary);
        trace_curve_label_.set_style(trace_style);
        trace_curve_label_.set_foreground(accent);
        trace_value_label_.set_style(trace_style);
    }
    std::string_view list_name(std::size_t index) const { return document.list(index); }
    CalcResult save() {
        std::array<std::uint8_t, engine::workspace_payload_size> bytes{};
        engine::encode_workspace(document, bytes);
        calc::sdk::VersionedSettings<engine::workspace_payload_size> settings(api_->files,
                                                                              settings_path);
        const auto result = settings.save(3U, bytes);
        message = result == CALC_OK ? "Workspace saved" : "SD save failed; session only";
        return result;
    }
    void invalidate() { dirty_ = true; }
    CalcResult poll_event(CalcInputEvent& event) {
        if (exit_requested) return CALC_ERROR_EXIT_REQUESTED;
        if (input_error_ != CALC_OK) return input_error_;
        if (pending_count_ != 0U) {
            event = pending_[0];
            for (std::size_t i = 1; i < pending_count_; ++i) pending_[i - 1] = pending_[i];
            --pending_count_;
            return CALC_OK;
        }
        return api_->input->poll_event(api_->input->context, &event);
    }
    Page page() const { return page_; }
    void open(Page page) {
        painted_ = false;
        page_ = page;
        reset_form();
        switch (page_) {
            case Page::functions:
                title_ = "Y= Functions";
                for (std::size_t i = 0; i < 6; ++i) {
                    checks_[i].set_bounds({8, 38 + static_cast<int>(i) * 31, 40, 26});
                    checks_[i].set_text(curve_names_[i]);
                    checks_[i].set_foreground(graph_palette[i + 3U]);
                    checks_[i].set_checked(document.graph.functions[i].enabled);
                    checks_[i].set_visible(true);
                    form_.add(checks_[i]);
                    fields_[i].set_bounds({53, 38 + static_cast<int>(i) * 31, 259, 26});
                    static_cast<void>(fields_[i].assign(document.graph.functions[i].text()));
                    fields_[i].set_visible(true);
                    form_.add(fields_[i]);
                }
                buttons({"Graph", "Window", "Table", "Analyze", "Solver", "Home"});
                form_.focus(1U);
                message = "Enter next • checkbox toggles a curve";
                break;
            case Page::window:
                title_ = "Window & Table";
                field(0, "X minimum", document.graph.window.x_min);
                field(1, "X maximum", document.graph.window.x_max);
                field(2, "Y minimum", document.graph.window.y_min);
                field(3, "Y maximum", document.graph.window.y_max);
                field(4, "Table start", document.graph.table_start);
                field(5, "Table step", document.graph.table_step);
                buttons({"Apply", "Standard", "Trig", "Square", "Fit Y", "Back"});
                message = "Bounds accept expressions, e.g. -2PI";
                break;
            case Page::plot:
                title_ = "Graph";
                buttons({"Y=", "Window", "Zoom +", "Zoom -", "Trace", "Table"});
                message = "Arrows pan • F7 Analyze • F9 Fit Y";
                break;
            case Page::trace:
                title_ = "Trace";
                reset_trace_steps();
                fields_[0].set_bounds({30, 231, 110, 24});
                number(fields_[0], trace_x_);
                fields_[0].set_visible(true);
                form_.add(fields_[0]);
                form_.add(trace_x_label_);
                form_.add(trace_curve_label_);
                form_.add(trace_value_label_);
                buttons({"Y=", "Window", "Zoom +", "Zoom -", "Graph", "Table"});
                message = "←/→ step X • ↑/↓ curve • Enter sets X";
                break;
            case Page::table:
                title_ = "Table";
                grid_.set_bounds({8, 38, 304, 207});
                grid_.set_focused(true);
                table_columns_[0] = {"X", 82U};
                for (std::size_t i = 0; i < 6; ++i) table_columns_[i + 1] = {curve_names_[i], 104U};
                grid_.set_data(1000U, table_columns_, {this, read_table, nullptr});
                form_.add(grid_);
                buttons({"Y=", "Setup", "Graph", "Start -", "Start +", "Home"});
                message = "Arrows scroll • 1000 rows from start";
                break;
            case Page::analysis:
                title_ = "Graph Calculations";
                answer_valid_ = false;
                answer_text_.fill('\0');
                answer_label_.fill('\0');
                combo(curve_, 0, "Function", curve_names_);
                curve_.set_selected(trace_curve_);
                combo(operation_, 1, "Operation", analysis_names_);
                operation_.set_selected(analysis_operation_);
                field(0, "X / Lower", trace_x_, 2);
                field(1, "Upper", document.graph.window.x_max, 3);
                field(2, "Other Y #", 2.0, 4);
                analysis_controls();
                buttons({"Calculate", "To Ans", "Graph", "Window", "Y=", "Home"});
                message = "Zero/intersect need a sign-change bracket";
                break;
            case Page::solver:
                title_ = "Numeric Solver";
                answer_valid_ = false;
                answer_text_.fill('\0');
                answer_label_.fill('\0');
                field(0, "0 = f(X)", solver_expression_.data());
                field(1, "Lower", document.graph.window.x_min);
                field(2, "Upper", document.graph.window.x_max);
                buttons({"Solve", "To Ans", "Graph", "Y=", "Window", "Home"});
                message = "Use X; enter left side minus right side";
                break;
            case Page::options: {
                title_ = "Mode & Display";
                const bool values[]{document.degrees,         document.complex,
                                    document.graph.grid,      document.graph.axes,
                                    document.graph.connected, document.graph.scatter};
                constexpr std::string_view labels[]{"Degrees (off = radians)",
                                                    "Complex results (a+bi)",
                                                    "Graph grid",
                                                    "Graph axes",
                                                    "Connect curve points",
                                                    "Scatter: first two list columns"};
                for (std::size_t i = 0; i < 6; ++i) {
                    checks_[i].set_bounds({12, 42 + static_cast<int>(i) * 30, 296, 24});
                    checks_[i].set_text(labels[i]);
                    checks_[i].set_foreground(foreground);
                    checks_[i].set_checked(values[i]);
                    checks_[i].set_visible(true);
                    form_.add(checks_[i]);
                }
                buttons({"Apply", "Display", "Y=", "Lists", "Solver", "Matrices"});
                message = "Explicit i works in either result mode";
                break;
            }
            case Page::columns:
                title_ = "List Columns";
                for (std::size_t i = 0; i < 6; ++i) field(i, curve_names_[i], document.list(i));
                buttons({"Apply", "Back", "Stats", "Graph", "Y=", "Matrices"});
                message = "Choose any list name; missing lists start empty";
                break;
            case Page::display:
                title_ = "Number Display";
                combo(operation_, 0, "Notation", format_names_);
                operation_.set_selected(static_cast<std::size_t>(document.format));
                field(0, "Digits", document.precision, 1);
                buttons({"Apply", "Home", "Mode", "Y=", "Solver", "Matrices"});
                message = "1–14 significant digits; stored values unchanged";
                break;
            case Page::result: {
                title_ = "Answer Details";
                grid_.set_bounds({8, 40, 304, 205});
                if (state_->ans_set) {
                    const auto& value = state_->ans;
                    std::size_t rows = value.rows         ? value.rows
                                       : value.is_string  ? 3U
                                       : value.is_complex ? 2U
                                                          : value.count;
                    std::size_t columns = value.rows ? value.columns : 1U;
                    for (std::size_t i = 0; i < 5; ++i)
                        matrix_columns_[i] = {column_names_[i], value.is_string ? 300U : 110U};
                    grid_.set_data(rows, {matrix_columns_.data(), columns},
                                   {this, read_result, nullptr});
                    form_.add(grid_);
                }
                buttons({"Home", "Y=", "Table", "Mode", "Solver", "Matrices"});
                message = state_->ans_set ? "Arrows scroll • full stored precision"
                                          : "Evaluate an expression on Home first";
                break;
            }
            case Page::statistics:
                title_ = "Statistics";
                field(0, "X / 1-Var", document.list(0));
                field(1, "Y list", document.list(1));
                buttons({"1-Var", "LinReg", "Scatter", "Fit → Y1", "Columns", "Home"});
                message = "Select named lists, then choose a calculation";
                stats_valid_ = false;
                break;
            case Page::matrix_setup:
                title_ = "Matrix Editor";
                field(0, "Name", matrix_name_.data());
                field(1, "Rows", 3.0);
                field(2, "Columns", 3.0);
                buttons({"Open/Create", "Home", "Identity", "Y=", "Solver", "Mode"});
                message = "Existing matrix opens as saved • maximum 5×5";
                break;
            case Page::matrix: {
                title_ = "Matrix Editor";
                grid_.set_bounds({8, 55, 304, 190});
                grid_.set_focused(true);
                const Value* matrix = engine::find_variable(*state_, matrix_name_.data());
                const std::size_t count = matrix ? matrix->columns : 0U;
                for (std::size_t i = 0; i < 5; ++i)
                    matrix_columns_[i] = {column_names_[i], 80U, true, true};
                grid_.set_data(matrix ? matrix->rows : 0U, {matrix_columns_.data(), count},
                               {this, read_matrix, write_matrix});
                form_.add(grid_);
                buttons({"Matrices", "Home", "Y=", "Mode", "Solver", "Stats"});
                message = "Type replaces • Enter saves and advances";
                break;
            }
        }
    }

    // True means return to the calculator home; Escape always cancels a form.
    bool handle(const CalcInputEvent& event) {
        const bool key = event.type == CALC_INPUT_EVENT_KEY_DOWN;
        if (key && event.key == CALC_KEY_FUNCTION_9 && page_ != Page::plot &&
            page_ != Page::trace) {
            const auto focused = form_.focused_id();
            if (focused >= 1U && focused <= 6U) {
                fields_[focused - 1U].clear();
                message = "Field cleared • type a new value";
                return false;
            }
        }
        if (key && event.key == CALC_KEY_BACK) {
            if (curve_.expanded() || operation_.expanded()) {
                form_.handle(event);
                return false;
            }
            if (page_ == Page::matrix && grid_.editing()) {
                static_cast<void>(grid_.handle(event));
                return false;
            }
            if (page_ == Page::plot || page_ == Page::trace || page_ == Page::table ||
                page_ == Page::window || page_ == Page::analysis) {
                open(Page::functions);
                return false;
            }
            return true;
        }
        if (page_ == Page::plot || page_ == Page::trace) {
            if (key && event.key == CALC_KEY_FUNCTION_7) {
                open(Page::analysis);
                return false;
            }
            if (key && event.key == CALC_KEY_FUNCTION_9) {
                fit_y();
                return false;
            }
            if (key && (event.key == CALC_KEY_LEFT || event.key == CALC_KEY_RIGHT ||
                        event.key == CALC_KEY_UP || event.key == CALC_KEY_DOWN)) {
                auto& window = document.graph.window;
                const bool horizontal = event.key == CALC_KEY_LEFT || event.key == CALC_KEY_RIGHT;
                const double sign =
                    event.key == CALC_KEY_LEFT || event.key == CALC_KEY_DOWN ? -1.0 : 1.0;
                if (page_ == Page::trace) {
                    if (horizontal) {
                        const double step = (window.x_max - window.x_min) /
                                            static_cast<double>(graph_width - 1U);
                        if (step != trace_step_ || trace_steps_ == 1000000000 ||
                            trace_steps_ == -1000000000) reset_trace_steps();
                        trace_step_ = step;
                        trace_steps_ += event.key == CALC_KEY_LEFT ? -1 : 1;
                        // Recompute from an anchor instead of accumulating rounding
                        // error. Returning to step zero restores even a tiny typed X.
                        trace_x_ = trace_anchor_ + static_cast<double>(trace_steps_) * step;
                    }
                    else
                        trace_curve_ = (trace_curve_ + (event.key == CALC_KEY_UP ? 5U : 1U)) % 6U;
                    number(fields_[0], trace_x_);
                } else {
                    const auto previous = window;
                    if (horizontal) {
                        const double step = (window.x_max - window.x_min) * 0.1 * sign;
                        window.x_min += step;
                        window.x_max += step;
                    } else {
                        const double step = (window.y_max - window.y_min) * 0.1 * sign;
                        window.y_min += step;
                        window.y_max += step;
                    }
                    if (!window.valid()) {
                        window = previous;
                        message = "Window limit reached";
                    } else {
                        dirty_ = true;
                        save();
                    }
                }
                return false;
            }
        }
        std::size_t shortcut{};
        if (key && function_list_index(event.key, shortcut) &&
            !(page_ == Page::matrix && grid_.editing()))
            return activate(shortcut);
        const auto action = form_.handle(event);
        if ((page_ == Page::analysis || page_ == Page::solver) &&
            action.action == calc::ui::Action::changed) {
            answer_valid_ = false;
            answer_text_.fill('\0');
            answer_label_.fill('\0');
            if (page_ == Page::analysis) {
                analysis_operation_ = operation_.selected_index();
                analysis_controls();
            }
        }
        if (page_ == Page::functions && action.action == calc::ui::Action::activated &&
            action.control_id >= 1U && action.control_id <= 6U)
            form_.focus(action.control_id == 6U
                            ? 100U
                            : static_cast<std::uint16_t>(action.control_id + 1U));
        if (action.action == calc::ui::Action::activated && action.control_id >= 100U)
            return activate(action.control_id - 100U);
        if (page_ == Page::trace && action.action == calc::ui::Action::activated &&
            action.control_id == 1U) {
            double x{};
            if (real(fields_[0].text(), x)) {
                trace_x_ = x;
                reset_trace_steps();
                form_.focus(1U);
            }
            return false;
        }
        return false;
    }

    CalcResult draw(const calc::sdk::Canvas& canvas, bool full = false) {
        full = full || !painted_;
        result_ = full ? canvas.clear(background) : static_cast<CalcResult>(CALC_OK);
        // The shared Form owns all control and popup damage. This app tracks
        // only its custom graph and result annotations outside the controls.
        if (full) {
            emit(canvas.rectangle(0, 0, 320, 29, panel));
            emit(canvas.text(8, 6, title_, accent, 2));
            emit(canvas.text(287, 10, document.degrees ? "DEG" : "RAD", secondary));
            if (page_ == Page::matrix)
                emit(canvas.text(9, 38, matrix_name_.data(), secondary));
        }
        const bool graph = page_ == Page::plot || page_ == Page::trace;
        const bool plot_changed = graph && (full || dirty_ || trace_x_ != painted_trace_x_ ||
                                            trace_curve_ != painted_trace_curve_);
        if (plot_changed) {
            // The graph ends at y=227. Trace controls below it own their own
            // damage; clearing this strip used to flash labels and the X box.
            if (!full && page_ == Page::plot) erase(canvas, {0, 231, 320, 18});
            draw_plot(canvas);
        }
        for (std::size_t i = 0; i < labels_.size(); ++i) {
            const calc::ui::Rect area{10, 47 + static_cast<int>(i) * 30, 94, 8};
            if (full || labels_[i] != painted_labels_[i]) {
                if (!full) erase(canvas, area);
                if (!labels_[i].empty()) emit(canvas.text(area.x, area.y, labels_[i], secondary));
            }
            painted_labels_[i] = labels_[i];
        }
        if (page_ == Page::analysis || page_ == Page::solver) {
            const calc::ui::Rect area{8, 208, 304, 28};
            if (full || answer_label_ != painted_answer_label_ || answer_text_ != painted_answer_text_) {
                if (!full) erase(canvas, area);
                emit(canvas.text(12, 209, answer_label_.data(), secondary));
                emit(canvas.text(12, 227, answer_text_.data(), foreground));
            }
            painted_answer_label_ = answer_label_;
            painted_answer_text_ = answer_text_;
        }
        if (page_ == Page::statistics && (full || stats_changed_)) {
            if (!full) erase(canvas, {8, 104, 304, 140});
            if (stats_valid_) draw_stats(canvas);
            stats_changed_ = false;
        }
        emit(full ? form_.draw(canvas) : form_.draw_updates(canvas, background));
        const int status_y = page_ == Page::trace ? 255 : graph ? 252 : 250;
        const calc::ui::Rect status_area{8, status_y, 304, 8};
        if (full || std::string_view(painted_message_.data()) != message) {
            if (!full) erase(canvas, status_area);
            emit(canvas.text(8, status_y, message, muted));
            copy_text(painted_message_, message);
        }
        painted_trace_x_ = trace_x_;
        painted_trace_curve_ = trace_curve_;
        if (result_ == CALC_OK) result_ = canvas.present();
        painted_ = result_ == CALC_OK;
        return result_;
    }

   private:
    bool painted_{}, stats_changed_{};
    std::array<std::string_view, 6> painted_labels_{};
    std::array<char, 96> painted_answer_label_{}, painted_answer_text_{};
    std::array<char, 160> painted_message_{};
    std::size_t painted_trace_curve_{};
    double painted_trace_x_{};
    void erase(const calc::sdk::Canvas& canvas, calc::ui::Rect area) {
        if (!area.empty()) emit(canvas.rectangle(area.x, area.y, area.width, area.height, background));
    }
    const CalcApi* api_{};
    State* state_{};
    Page page_{Page::functions};
    calc::ui::Style style_{};
    calc::ui::Form<24U> form_{};
    std::array<calc::ui::TextBox<96U>, 6> fields_{
        {{1, {}}, {2, {}}, {3, {}}, {4, {}}, {5, {}}, {6, {}}}};
    std::array<calc::ui::CheckBox, 6> checks_{
        {{20, {}, ""}, {21, {}, ""}, {22, {}, ""}, {23, {}, ""}, {24, {}, ""}, {25, {}, ""}}};
    std::array<calc::ui::Button, 6> buttons_{
        {{100, {}, ""}, {101, {}, ""}, {102, {}, ""}, {103, {}, ""}, {104, {}, ""}, {105, {}, ""}}};
    calc::ui::ComboBox curve_{30, {}}, operation_{31, {}};
    calc::ui::Label trace_x_label_{50, {9, 239, 6, 8}, "X"};
    calc::ui::Label trace_curve_label_{51, {148, 239, 12, 8}, "Y1"};
    calc::ui::Label trace_value_label_{52, {172, 239, 0, 8}, ""};
    std::array<char, 48> trace_value_text_{};
    calc::ui::DataGrid<96U> grid_{40, {}};
    std::array<calc::ui::DataGridColumn, 7> table_columns_{};
    std::array<calc::ui::DataGridColumn, 5> matrix_columns_{};
    std::array<std::string_view, 6> labels_{};
    inline static constexpr std::array<std::string_view, 3> format_names_{
        {"Normal", "Scientific", "Engineering"}};
    inline static constexpr std::array<std::string_view, 6> curve_names_{
        {"Y1", "Y2", "Y3", "Y4", "Y5", "Y6"}};
    inline static constexpr std::array<std::string_view, 5> column_names_{
        {"1", "2", "3", "4", "5"}};
    inline static constexpr std::array<std::string_view, 7> analysis_names_{
        {"Value at X", "Zero", "Minimum", "Maximum", "Intersection", "Derivative", "Integral"}};
    std::string_view title_{};
    CalcResult result_{};
    std::array<char, 96> answer_label_{}, answer_text_{};
    std::array<char, 97> solver_expression_{{'X', '^', '2', '-', '2'}};
    std::array<char, 25> matrix_name_{{'M'}};
    std::array<char, 48> cell_text_{};
    double trace_x_{}, answer_{};
    double trace_anchor_{}, trace_step_{};
    std::int32_t trace_steps_{};
    void reset_trace_steps() {
        trace_anchor_ = trace_x_;
        trace_steps_ = 0;
        trace_step_ = (document.graph.window.x_max - document.graph.window.x_min) /
                      static_cast<double>(graph_width - 1U);
    }
    std::size_t trace_curve_{};
    std::size_t analysis_operation_{};
    void analysis_controls() {
        const auto operation = operation_.selected_index();
        const bool point = operation == 0U || operation == 5U;
        labels_[2] = point ? "X" : "Lower";
        labels_[3] = point ? "" : "Upper";
        labels_[4] = operation == 4U ? "Other Y #" : "";
        fields_[1].set_visible(!point);
        fields_[1].set_enabled(!point);
        fields_[2].set_visible(operation == 4U);
        fields_[2].set_enabled(operation == 4U);
    }
    bool dirty_{true}, answer_valid_{}, stats_valid_{}, regression_view_{};
    std::array<CalcInputEvent, 32U> pending_{};
    std::size_t pending_count_{};
    bool cancelled_{};
    CalcResult input_error_{CALC_OK};
    bool cooperate() {
        if (exit_requested || cancelled_) return false;
        if (api_->core->sleep_milliseconds) api_->core->sleep_milliseconds(api_->core->context, 0U);
        if (pending_count_ == pending_.size()) return true;
        CalcInputEvent event{sizeof(CalcInputEvent), CALC_INPUT_EVENT_NONE, 0, 0, 0, 0};
        const auto result = api_->input->poll_event(api_->input->context, &event);
        if (result == CALC_ERROR_EXIT_REQUESTED) {
            exit_requested = true;
            return false;
        }
        if (result == CALC_ERROR_WOULD_BLOCK) return true;
        if (result != CALC_OK) {
            input_error_ = result;
            return false;
        }
        if (event.type != CALC_INPUT_EVENT_NONE) {
            pending_[pending_count_++] = event;
            if (event.type == CALC_INPUT_EVENT_KEY_DOWN && event.key == CALC_KEY_BACK) {
                cancelled_ = true;
                return false;
            }
        }
        return true;
    }
    OneVarStats stats_{};
    LinearRegression regression_{};
    void emit(CalcResult result) {
        if (result_ == CALC_OK) result_ = result;
    }
    void apply_modes() {
        state_->angle_mode =
            document.degrees ? State::AngleMode::degrees : State::AngleMode::radians;
        state_->complex_mode = document.complex;
    }
    void reset_form() {
        for (auto& f : fields_) {
            f.set_focused(false);
            f.set_visible(false);
            f.set_enabled(true);
        }
        for (auto& c : checks_) {
            c.set_focused(false);
            c.set_visible(false);
        }
        for (auto& b : buttons_) {
            b.set_focused(false);
            b.set_visible(false);
        }
        curve_.set_visible(false);
        operation_.set_visible(false);
        curve_.set_focused(false);
        operation_.set_focused(false);
        labels_.fill({});
        form_ = {};
    }
    void buttons(std::array<std::string_view, 6> names) {
        for (std::size_t i = 0; i < 6; ++i) {
            auto& b = buttons_[i];
            b.set_text(names[i]);
            b.set_bounds(
                {8 + static_cast<int>(i % 3U) * 104, 264 + static_cast<int>(i / 3U) * 27, 96, 24});
            b.set_visible(true);
            form_.add(b);
        }
    }
    void field(std::size_t i, std::string_view label, std::string_view text,
               std::size_t row = 99U) {
        if (row == 99U) row = i;
        labels_[row] = label;
        fields_[i].set_bounds({105, 38 + static_cast<int>(row) * 30, 207, 26});
        static_cast<void>(fields_[i].assign(text));
        fields_[i].set_visible(true);
        form_.add(fields_[i]);
    }
    void field(std::size_t i, std::string_view label, double value, std::size_t row = 99U) {
        std::array<char, 48> text{};
        std::size_t length{};
        engine::format_number(value, text.data(), text.size(), length);
        field(i, label, {text.data(), length}, row);
    }
    void number(calc::ui::TextBox<96U>& field, double value) {
        std::array<char, 48> text{};
        std::size_t length{};
        engine::format_number(value, text.data(), text.size(), length,
                              engine::NumberFormat::normal, 8U);
        static_cast<void>(field.assign({text.data(), length}));
    }
    void combo(calc::ui::ComboBox& box, std::size_t row, std::string_view label,
               std::span<const std::string_view> items) {
        labels_[row] = label;
        box.set_bounds({105, 38 + static_cast<int>(row) * 30, 207, 26});
        box.set_items(items);
        box.set_visible(true);
        form_.add(box);
    }
    bool real(std::string_view text, double& number) {
        Value value;
        const auto error = engine::evaluate_expression(*state_, text, value);
        if (error != Error::none || !value.scalar_real()) {
            message =
                error == Error::none ? "A real number is required" : engine::error_text(error);
            return false;
        }
        number = value.items[0];
        return true;
    }
    bool commit_functions() {
        for (std::size_t i = 0; i < 6; ++i) {
            document.graph.functions[i].assign(fields_[i].text());
            document.graph.functions[i].enabled = checks_[i].checked();
        }
        dirty_ = true;
        save();
        return true;
    }
    bool commit_window() {
        double values[6]{};
        for (std::size_t i = 0; i < 6; ++i)
            if (!real(fields_[i].text(), values[i])) {
                form_.focus(static_cast<std::uint16_t>(i + 1U));
                return false;
            }
        const GraphWindow candidate{values[0], values[1], values[2], values[3]};
        if (!candidate.valid() || values[5] == 0) {
            message = "Min < max; table step must be nonzero";
            return false;
        }
        document.graph.window = candidate;
        document.graph.table_start = values[4];
        document.graph.table_step = values[5];
        dirty_ = true;
        save();
        return true;
    }
    bool commit_columns() {
        auto next = document;
        for (std::size_t i = 0; i < 6; ++i) {
            const auto name = fields_[i].text();
            if (!engine::valid_variable_name(name) || engine::variable_names_equal(name, "I") ||
                engine::variable_names_equal(name, "ANS") ||
                engine::variable_names_equal(name, "PI") ||
                engine::variable_names_equal(name, "EULER")) {
                message = "Use a nonreserved name, 1–24 characters";
                form_.focus(static_cast<std::uint16_t>(i + 1U));
                return false;
            }
            const Value* value = engine::find_variable(*state_, name);
            if (value && !value->vector()) {
                message = "That name belongs to a different type";
                return false;
            }
            copy_text(next.lists[i], name);
        }
        document = next;
        dirty_ = true;
        save();
        return true;
    }
    void zoom(double factor) {
        auto& w = document.graph.window;
        const auto before = w;
        const double cx = (w.x_min + w.x_max) * 0.5, cy = (w.y_min + w.y_max) * 0.5;
        const double dx = (w.x_max - w.x_min) * factor * 0.5,
                     dy = (w.y_max - w.y_min) * factor * 0.5;
        w = {cx - dx, cx + dx, cy - dy, cy + dy};
        if (!w.valid()) {
            w = before;
            message = "Window limit reached";
        } else {
            dirty_ = true;
            save();
        }
    }
    void fit_y() {
        cancelled_ = false;
        double low = 1e99, high = -1e99;
        auto& w = document.graph.window;
        for (const auto& fn : document.graph.functions)
            if (fn.enabled && !fn.text().empty()) {
                for (unsigned i = 0; i <= 96; ++i) {
                    if (i % 16U == 0U && !cooperate()) {
                        message = "Fit cancelled";
                        return;
                    }
                    double y{};
                    const double x = w.x_min + (w.x_max - w.x_min) * i / 96.0;
                    if (engine::graph_value(*state_, fn.text(), x, y) == Error::none &&
                        engine::detail::absolute(y) <= 1e12) {
                        low = std::min(low, y);
                        high = std::max(high, y);
                    }
                }
            }
        if (document.graph.scatter) {
            const auto* x = engine::find_variable(*state_, document.list(0));
            const auto* y = engine::find_variable(*state_, document.list(1));
            if (x && y && x->vector() && y->vector() && x->count == y->count)
                for (std::size_t i = 0; i < x->count; ++i)
                    if (x->items[i] >= w.x_min && x->items[i] <= w.x_max) {
                        low = std::min(low, y->items[i]);
                        high = std::max(high, y->items[i]);
                    }
        }
        if (low > high) {
            message = "No finite samples to fit";
            return;
        }
        const double pad =
            high > low ? (high - low) * 0.1 : std::max(1.0, engine::detail::absolute(low) * 0.1);
        auto next = w;
        next.y_min = low - pad;
        next.y_max = high + pad;
        if (!next.valid()) {
            message = "Fit exceeds window limits";
            return;
        }
        w = next;
        dirty_ = true;
        save();
    }
    void solve(bool custom) {
        cancelled_ = false;
        answer_valid_ = false;
        double lower{}, upper{};
        const std::size_t operation = custom ? 1U : operation_.selected_index();
        if (!real(fields_[custom ? 1U : 0U].text(), lower) ||
            ((operation != 0U && operation != 5U) &&
             !real(fields_[custom ? 2U : 1U].text(), upper)))
            return;
        trace_curve_ = curve_.selected_index();
        const auto expression =
            custom ? fields_[0].text() : document.graph.functions[trace_curve_].text();
        if (expression.empty()) {
            message = "Enter a function in Y= first";
            return;
        }
        engine::FunctionSampler sampler{*state_, expression};
        sampler.context = this;
        sampler.yield = [](void* context) { return static_cast<Workbench*>(context)->cooperate(); };
        if (custom) copy_text(solver_expression_, expression);
        if (operation == 4U) {
            double curve{};
            if (!real(fields_[2].text(), curve)) return;
            if (curve < 1 || curve > 6 || engine::math::floor(curve) != curve) {
                message = "Other Y # must be 1 through 6";
                return;
            }
            sampler.subtract =
                document.graph.functions[static_cast<std::size_t>(curve) - 1U].text();
            if (sampler.subtract.empty() || static_cast<std::size_t>(curve) == trace_curve_ + 1U) {
                message = "Choose a different, nonempty function";
                return;
            }
        }
        double y{};
        Error error{};
        if (operation == 0U)
            error = sampler(lower, answer_);
        else if (operation == 1U || operation == 4U)
            error = engine::numerical_root(sampler, lower, upper, answer_);
        else if (operation == 2U || operation == 3U)
            error = engine::numerical_extremum(sampler, lower, upper, operation == 3U, answer_, y);
        else if (operation == 5U)
            error = engine::numerical_derivative(sampler, lower, answer_);
        else
            error = engine::numerical_integral(sampler, lower, upper, answer_);
        if (error != Error::none) {
            copy_text(answer_label_, "No result");
            copy_text(answer_text_, engine::error_text(error));
            message = "Check domain and bounds; extrema: one turning point";
            return;
        }
        answer_valid_ = true;
        std::size_t length{};
        engine::format_number(answer_, answer_text_.data(), answer_text_.size(), length);
        copy_text(answer_label_,
                  operation == 1 || operation == 2 || operation == 3 || operation == 4
                      ? "X ="
                      : "Result =");
        if (operation == 1 || operation == 2 || operation == 3 || operation == 4)
            trace_x_ = answer_;
        message = "Numerical estimate • To Ans saves the result";
    }
    bool store_answer() {
        if (!answer_valid_) {
            message = "Calculate a result first";
            return false;
        }
        transaction_state = *state_;
        transaction_state.ans = Value::scalar(answer_);
        transaction_state.ans_set = true;
        if (save_state(calc::sdk::SharedFiles(api_->shared_files), transaction_state) != CALC_OK) {
            message = "SD save failed; answer unchanged";
            return false;
        }
        *state_ = transaction_state;
        message = "Result saved to ANS";
        return true;
    }
    bool paired_lists() {
        const auto* x = engine::find_variable(*state_, fields_[0].text());
        const auto* y = engine::find_variable(*state_, fields_[1].text());
        if (!x || !y || !x->vector() || !y->vector() || x->count == 0U || x->count != y->count) {
            message = "Select paired, nonempty lists of equal length";
            return false;
        }
        return true;
    }
    bool statistics(bool regression) {
        stats_changed_ = true;
        const auto* x = engine::find_variable(*state_, fields_[0].text());
        const auto* y = engine::find_variable(*state_, fields_[1].text());
        Error error = Error::unassigned;
        regression_view_ = regression;
        if (x && (!regression || y))
            error = regression ? engine::linear_regression(*x, *y, regression_)
                               : engine::one_var_stats(*x, stats_);
        stats_valid_ = error == Error::none;
        message = stats_valid_ ? (regression ? "y = aX + b" : "Sample Sx and population σx")
                               : engine::error_text(error);
        return stats_valid_;
    }
    bool matrix_create(bool identity) {
        const auto name = fields_[0].text();
        double rows{}, columns{};
        if (!engine::valid_variable_name(name)) {
            message = "Enter a valid matrix name";
            return false;
        }
        const auto* existing = engine::find_variable(*state_, name);
        if (existing && (!existing->rows || identity)) {
            message = "Name exists; use a new name for Identity";
            return false;
        }
        if (!existing) {
            if (!real(fields_[1].text(), rows) || !real(fields_[2].text(), columns)) return false;
            if (rows < 1 || rows > 5 || columns < 1 || columns > 5 ||
                engine::math::floor(rows) != rows || engine::math::floor(columns) != columns ||
                (identity && rows != columns)) {
                message = "Dimensions: integers 1–5; identity is square";
                return false;
            }
            Value value;
            value.is_list = true;
            value.rows = static_cast<std::uint8_t>(rows);
            value.columns = static_cast<std::uint8_t>(columns);
            value.count = static_cast<std::uint8_t>(rows * columns);
            if (identity)
                for (std::size_t i = 0; i < value.rows; ++i) value.items[i * value.columns + i] = 1;
            transaction_state = *state_;
            const auto error = engine::set_variable(transaction_state, name, value);
            if (error != Error::none) {
                message = engine::error_text(error);
                return false;
            }
            if (save_state(calc::sdk::SharedFiles(api_->shared_files), transaction_state) !=
                CALC_OK) {
                message = "SD save failed; matrix not created";
                return false;
            }
            *state_ = transaction_state;
        }
        copy_text(matrix_name_, name);
        open(Page::matrix);
        return true;
    }
    bool activate(std::size_t button) {
        if (page_ == Page::display) {
            if (button == 0) {
                double precision{};
                if (!real(fields_[0].text(), precision)) return false;
                if (precision < 1 || precision > 14 ||
                    engine::math::floor(precision) != precision) {
                    message = "Digits must be an integer from 1 through 14";
                    return false;
                }
                document.precision = static_cast<std::uint8_t>(precision);
                document.format = static_cast<engine::NumberFormat>(operation_.selected_index());
                save();
                return true;
            }
            if (button == 1) return true;
            constexpr Page pages[]{Page::display,   Page::display, Page::options,
                                   Page::functions, Page::solver,  Page::matrix_setup};
            open(pages[button]);
        } else if (page_ == Page::result) {
            if (button == 0) return true;
            constexpr Page pages[]{Page::result,  Page::functions, Page::table,
                                   Page::options, Page::solver,    Page::matrix_setup};
            open(pages[button]);
        } else if (page_ == Page::functions) {
            commit_functions();
            if (button == 5) return true;
            constexpr Page pages[]{Page::plot, Page::window, Page::table, Page::analysis,
                                   Page::solver};
            open(pages[button]);
        } else if (page_ == Page::window) {
            if (button == 0) {
                if (commit_window()) open(Page::plot);
            } else if (button == 5)
                open(Page::functions);
            else {
                if ((button == 3 || button == 4) && !commit_window()) return false;
                if (button == 1) document.graph.window = {};
                if (button == 2)
                    document.graph.window =
                        document.degrees ? GraphWindow{-360, 360, -1.5, 1.5}
                                         : GraphWindow{-6.28318530718, 6.28318530718, -1.5, 1.5};
                if (button == 3) {
                    auto& w = document.graph.window;
                    const double cy = (w.y_min + w.y_max) * 0.5;
                    const double span = (w.x_max - w.x_min) *
                                        static_cast<double>(graph_height - 1U) /
                                        static_cast<double>(graph_width - 1U);
                    w.y_min = cy - span * 0.5;
                    w.y_max = cy + span * 0.5;
                }
                if (button == 4) fit_y();
                dirty_ = true;
                save();
                open(Page::window);
            }
        } else if (page_ == Page::plot || page_ == Page::trace) {
            if (button == 0)
                open(Page::functions);
            else if (button == 1)
                open(Page::window);
            else if (button == 2 || button == 3)
                zoom(button == 2 ? 0.5 : 2.0);
            else if (button == 4)
                open(page_ == Page::trace ? Page::plot : Page::trace);
            else
                open(Page::table);
        } else if (page_ == Page::table) {
            if (button == 0)
                open(Page::functions);
            else if (button == 1)
                open(Page::window);
            else if (button == 2)
                open(Page::plot);
            else if (button == 5)
                return true;
            else {
                const double next = document.graph.table_start +
                                    (button == 3 ? -10 : 10) * document.graph.table_step;
                if (engine::detail::finite(next)) {
                    document.graph.table_start = next;
                    grid_.invalidate();
                    save();
                }
            }
        } else if (page_ == Page::analysis || page_ == Page::solver) {
            if (button == 0)
                solve(page_ == Page::solver);
            else if (button == 1)
                store_answer();
            else if (button == 5)
                return true;
            else if (button == 2)
                open(Page::plot);
            else if (button == 3)
                open(page_ == Page::solver ? Page::functions : Page::window);
            else
                open(page_ == Page::solver ? Page::window : Page::functions);
        } else if (page_ == Page::options) {
            if (button == 0) {
                document.degrees = checks_[0].checked();
                document.complex = checks_[1].checked();
                document.graph.grid = checks_[2].checked();
                document.graph.axes = checks_[3].checked();
                document.graph.connected = checks_[4].checked();
                document.graph.scatter = checks_[5].checked();
                apply_modes();
                dirty_ = true;
                save();
                return true;
            }
            if (button == 1)
                open(Page::display);
            else if (button == 2)
                open(Page::functions);
            else if (button == 3)
                open(Page::columns);
            else if (button == 4)
                open(Page::solver);
            else
                open(Page::matrix_setup);
        } else if (page_ == Page::columns) {
            if (button == 0) {
                if (commit_columns()) return true;
            } else if (button == 1)
                return true;
            else if (button == 2)
                open(Page::statistics);
            else if (button == 3)
                open(Page::plot);
            else if (button == 4)
                open(Page::functions);
            else
                open(Page::matrix_setup);
        } else if (page_ == Page::statistics) {
            if (button == 0 || button == 1)
                statistics(button == 1);
            else if (button == 4)
                open(Page::columns);
            else if (button == 5)
                return true;
            else if ((button == 3 && statistics(true)) || (button == 2 && paired_lists())) {
                copy_text(document.lists[0], fields_[0].text());
                copy_text(document.lists[1], fields_[1].text());
                document.graph.scatter = true;
                for (auto& fn : document.graph.functions) fn.enabled = false;
                if (button == 3) {
                    std::array<char, 97> expression{};
                    std::array<char, 40> slope{}, intercept{};
                    std::size_t a{}, b{};
                    engine::format_number(regression_.slope, slope.data(), slope.size(), a);
                    engine::format_number(regression_.intercept, intercept.data(), intercept.size(),
                                          b);
                    std::size_t n{};
                    for (char c : std::string_view(slope.data(), a)) expression[n++] = c;
                    for (char c : std::string_view("*X+(")) expression[n++] = c;
                    for (char c : std::string_view(intercept.data(), b)) expression[n++] = c;
                    expression[n++] = ')';
                    document.graph.functions[0].assign({expression.data(), n});
                    document.graph.functions[0].enabled = true;
                }
                const auto* x = engine::find_variable(*state_, document.list(0));
                double low = x->items[0], high = low;
                for (std::size_t i = 1; i < x->count; ++i) {
                    low = std::min(low, x->items[i]);
                    high = std::max(high, x->items[i]);
                }
                const double pad = std::max((high - low) * 0.1, 0.1);
                auto next = document.graph.window;
                next.x_min = low - pad;
                next.x_max = high + pad;
                if (next.valid()) document.graph.window = next;
                dirty_ = true;
                fit_y();
                save();
                open(Page::plot);
            }
        } else if (page_ == Page::matrix_setup) {
            if (button == 0 || button == 2)
                matrix_create(button == 2);
            else if (button == 1)
                return true;
            else if (button == 3)
                open(Page::functions);
            else if (button == 4)
                open(Page::solver);
            else
                open(Page::options);
        } else if (page_ == Page::matrix) {
            if (button == 1) return true;
            constexpr Page pages[]{Page::matrix_setup, Page::matrix_setup, Page::functions,
                                   Page::options,      Page::solver,       Page::statistics};
            open(pages[button]);
        }
        return false;
    }
    static std::string_view read_result(void* context, std::size_t row, std::size_t column) {
        auto& self = *static_cast<Workbench*>(context);
        const auto& value = self.state_->ans;
        if (value.is_string) {
            std::size_t start{}, end{};
            for (std::size_t r = 0; r <= row; ++r) {
                start = end;
                unsigned chars{};
                while (end < value.string_size && chars++ < 44U) {
                    const auto decoded = calc::font5x7::decode_utf8(value.string.data() + end,
                                                                    value.string_size - end);
                    end += decoded.bytes;
                }
            }
            return {value.string.data() + start, end - start};
        }
        const std::size_t index = value.rows ? row * value.columns + column : row;
        if (index >= value.count) return {};
        std::size_t size{};
        engine::format_number(value.items[index], self.cell_text_.data(), self.cell_text_.size(),
                              size, engine::NumberFormat::normal, 14U);
        return {self.cell_text_.data(), size};
    }
    static std::string_view read_table(void* context, std::size_t row, std::size_t column) {
        auto& self = *static_cast<Workbench*>(context);
        const double x = self.document.graph.table_start +
                         static_cast<double>(row) * self.document.graph.table_step;
        double value = x;
        Error error = Error::none;
        if (column != 0U) {
            const auto& fn = self.document.graph.functions[column - 1U];
            if (fn.text().empty() || !fn.enabled) return "—";
            error = engine::graph_value(*self.state_, fn.text(), x, value);
        }
        if (error != Error::none) return engine::error_text(error);
        std::size_t size{};
        if (!engine::format_number(value, self.cell_text_.data(), self.cell_text_.size(), size,
                                   self.document.format, self.document.precision))
            return "RANGE";
        return {self.cell_text_.data(), size};
    }
    static std::string_view read_matrix(void* context, std::size_t row, std::size_t column) {
        auto& self = *static_cast<Workbench*>(context);
        const auto* matrix = engine::find_variable(*self.state_, self.matrix_name_.data());
        if (!matrix || row >= matrix->rows || column >= matrix->columns) return {};
        std::size_t size{};
        engine::format_number(matrix->items[row * matrix->columns + column], self.cell_text_.data(),
                              self.cell_text_.size(), size);
        return {self.cell_text_.data(), size};
    }
    static bool write_matrix(void* context, std::size_t row, std::size_t column,
                             std::string_view text) {
        auto& self = *static_cast<Workbench*>(context);
        double value{};
        if (!self.real(text, value)) return false;
        transaction_state = *self.state_;
        auto* matrix = engine::find_variable(transaction_state, self.matrix_name_.data());
        if (!matrix || row >= matrix->rows || column >= matrix->columns) return false;
        matrix->items[row * matrix->columns + column] = value;
        if (save_state(calc::sdk::SharedFiles(self.api_->shared_files), transaction_state) !=
            CALC_OK) {
            self.message = "SD save failed; cell unchanged";
            return false;
        }
        *self.state_ = transaction_state;
        self.message = "Matrix cell saved";
        self.dirty_ = true;
        return true;
    }
    void draw_stats(const calc::sdk::Canvas& canvas) {
        auto line = [&](std::string_view label, double value, int y) {
            std::array<char, 48> text{};
            std::size_t size{};
            engine::format_number(value, text.data(), text.size(), size);
            emit(canvas.text(12, y, label, secondary));
            emit(canvas.text(110, y, {text.data(), size}, foreground));
        };
        if (regression_view_) {
            line("a", regression_.slope, 114);
            line("b", regression_.intercept, 138);
            line("r", regression_.correlation, 162);
            line("r²", regression_.r_squared, 186);
            line("n", regression_.count, 210);
        } else {
            line("n", stats_.count, 108);
            line("mean", stats_.mean, 124);
            line("Σx", stats_.sum, 140);
            line("Sx", stats_.sample_deviation, 156);
            line("σx", stats_.population_deviation, 172);
            line("min", stats_.minimum, 188);
            line("Q1", stats_.first_quartile, 204);
            line("median", stats_.median, 220);
            line("Q3 / max", stats_.third_quartile, 236);
            std::array<char, 48> text{};
            std::size_t size{};
            engine::format_number(stats_.maximum, text.data(), text.size(), size);
            emit(canvas.text(218, 236, {text.data(), size}, foreground));
        }
    }
    void render_plot() {
        cancelled_ = false;
        GraphRaster raster;
        raster.clear(0U);
        const auto& w = document.graph.window;
        if (document.graph.grid)
            for (int division = 1; division < 4; ++division) {
                raster.vertical(static_cast<int>(graph_width) * division / 4, 1);
                raster.horizontal(static_cast<int>(graph_height) * division / 4, 1);
            }
        if (document.graph.axes) {
            if (w.x_min <= 0 && w.x_max >= 0)
                raster.vertical(
                    static_cast<int>(-w.x_min / (w.x_max - w.x_min) * (graph_width - 1U)), 2);
            if (w.y_min <= 0 && w.y_max >= 0)
                raster.horizontal(
                    static_cast<int>(w.y_max / (w.y_max - w.y_min) * (graph_height - 1U)), 2);
        }
        std::size_t total{};
        Error structural = Error::none;
        for (std::size_t i = 0; i < 6; ++i) {
            const auto& fn = document.graph.functions[i];
            if (!fn.enabled || fn.text().empty()) continue;
            bool previous = false;
            int py{};
            for (std::uint32_t px = 0; px < graph_width; ++px) {
                double value{};
                const double x =
                    w.x_min + (w.x_max - w.x_min) * px / static_cast<double>(graph_width - 1U);
                const auto error = engine::graph_value(*state_, fn.text(), x, value);
                if (error != Error::none && error != Error::range && error != Error::divide_by_zero)
                    structural = error;
                const double mapped = (w.y_max - value) / (w.y_max - w.y_min) *
                                      static_cast<double>(graph_height - 1U);
                const bool valid = error == Error::none && mapped >= 0 && mapped < graph_height;
                if (valid) {
                    const int y = static_cast<int>(mapped);
                    const auto color = static_cast<std::uint8_t>(i + 3U);
                    if (previous && document.graph.connected &&
                        engine::detail::absolute(y - py) < graph_height / 2.0)
                        raster.line(static_cast<int>(px) - 1, py, static_cast<int>(px), y, color);
                    else
                        raster.pixel(static_cast<int>(px), y, color);
                    py = y;
                    ++total;
                }
                previous = valid;
                if (px % 24U == 0U && !cooperate()) {
                    message = "Plot cancelled";
                    dirty_ = false;
                    return;
                }
            }
        }
        if (document.graph.scatter) {
            const auto* x = engine::find_variable(*state_, document.list(0));
            const auto* y = engine::find_variable(*state_, document.list(1));
            if (x && y && x->vector() && y->vector() && x->count == y->count) {
                for (std::size_t i = 0; i < x->count; ++i) {
                    const double px = (x->items[i] - w.x_min) / (w.x_max - w.x_min) *
                                      (graph_width - 1U),
                                 py = (w.y_max - y->items[i]) / (w.y_max - w.y_min) *
                                      (graph_height - 1U);
                    if (px >= 0 && px < graph_width && py >= 0 && py < graph_height) {
                        const int a = static_cast<int>(px), b = static_cast<int>(py);
                        raster.line(a - 2, b, a + 2, b, 9);
                        raster.line(a, b - 2, a, b + 2, 9);
                        ++total;
                    }
                }
            } else
                message = "Scatter needs paired lists in columns 1 & 2";
        }
        if (structural != Error::none)
            message = engine::error_text(structural);
        else if (total == 0)
            message = "No visible points • use Window or Fit Y";
        dirty_ = false;
    }
    void draw_plot(const calc::sdk::Canvas& canvas) {
        if (dirty_) render_plot();
        emit(canvas.indexed4(16, 37, graph_width, graph_height, graph_palette, graph_pixels));
        if (page_ == Page::trace) {
            double y{};
            const auto error = engine::graph_value(
                *state_, document.graph.functions[trace_curve_].text(), trace_x_, y);
            if (trace_curve_label_.text() != curve_names_[trace_curve_])
                trace_curve_label_.set_text(curve_names_[trace_curve_]);
            std::array<char, 48> value_text{};
            if (error == Error::none) {
                std::size_t size{};
                if (!engine::format_number(y, value_text.data(), value_text.size(), size,
                                           engine::NumberFormat::normal, 8U))
                    copy_text(value_text, "RANGE");
            } else {
                copy_text(value_text, engine::error_text(error));
            }
            trace_value_label_.set_foreground(error == Error::none ? foreground : accent);
            if (value_text != trace_value_text_) {
                trace_value_text_ = value_text;
                const std::string_view text{trace_value_text_.data()};
                std::size_t glyphs{};
                for (std::size_t at = 0; at < text.size(); ++glyphs)
                    at += calc::font5x7::decode_utf8(text.data() + at, text.size() - at).bytes;
                trace_value_label_.set_size(static_cast<std::uint32_t>(
                    std::min<std::size_t>(140U, glyphs * 6U)), 8U);
                trace_value_label_.set_text(text);
            }
            if (error == Error::none) {
                const auto& w = document.graph.window;
                const double px = (trace_x_ - w.x_min) / (w.x_max - w.x_min) * (graph_width - 1U),
                             py = (w.y_max - y) / (w.y_max - w.y_min) * (graph_height - 1U);
                if (px >= 3 && px < graph_width - 3 && py >= 3 && py < graph_height - 3) {
                    emit(canvas.rectangle(13 + static_cast<int>(px), 37 + static_cast<int>(py), 7,
                                          1, foreground));
                    emit(canvas.rectangle(16 + static_cast<int>(px), 34 + static_cast<int>(py), 1,
                                          7, foreground));
                }
            }
        } else {
            for (std::size_t i = 0; i < 6; ++i)
                if (document.graph.functions[i].enabled &&
                    !document.graph.functions[i].text().empty())
                    emit(canvas.text(12 + static_cast<int>(i) * 49, 234, curve_names_[i],
                                     graph_palette[i + 3U]));
        }
    }
};
