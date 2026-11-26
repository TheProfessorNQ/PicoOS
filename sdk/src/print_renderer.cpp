#include <calc/print_renderer.hpp>

namespace calc::print {

CalcResult Renderer::begin(const Profile& profile, const pdf::Sink sink) {
    if (!valid(profile) || sink.write == nullptr ||
        !std::holds_alternative<std::monostate>(writer_))
        return CALC_ERROR_INVALID_ARGUMENT;
    language_ = effective_language(profile);
    switch (language_) {
        case Language::pdf:
            return writer_.emplace<pdf::Writer>().begin(sink);
        case Language::postscript:
            return writer_.emplace<postscript::Writer>().begin(sink);
        case Language::pwg_raster:
            return writer_.emplace<pwg::Writer>().begin(sink, profile.pwg_dpi, profile.pwg_gray);
        case Language::pcl5e:
            return writer_.emplace<pcl5::Writer>().begin(sink);
        case Language::plain_text:
            return writer_.emplace<plain_text::Writer>().begin(sink);
        case Language::automatic:
            return CALC_ERROR_UNSUPPORTED;
    }
    return CALC_ERROR_UNSUPPORTED;
}

CalcResult Renderer::begin_page(const pdf::PageSize size) {
    switch (language_) {
        case Language::pdf: return std::get<pdf::Writer>(writer_).begin_page(size);
        case Language::postscript:
            return std::get<postscript::Writer>(writer_).begin_page(size);
        case Language::pwg_raster: return std::get<pwg::Writer>(writer_).begin_page(size);
        case Language::pcl5e: return std::get<pcl5::Writer>(writer_).begin_page(size);
        case Language::plain_text:
            return std::get<plain_text::Writer>(writer_).begin_page(size);
        case Language::automatic: return CALC_ERROR_INVALID_STATE;
    }
    return CALC_ERROR_INVALID_STATE;
}

CalcResult Renderer::fill_rectangle(const std::int32_t x, const std::int32_t y,
                                    const std::uint32_t width,
                                    const std::uint32_t height,
                                    const CalcColor color) {
    switch (language_) {
        case Language::pdf:
            return std::get<pdf::Writer>(writer_).fill_rectangle(x, y, width, height, color);
        case Language::postscript:
            return std::get<postscript::Writer>(writer_).fill_rectangle(x, y, width, height,
                                                                         color);
        case Language::pwg_raster:
            return std::get<pwg::Writer>(writer_).fill_rectangle(x, y, width, height, color);
        case Language::pcl5e:
            return std::get<pcl5::Writer>(writer_).fill_rectangle(x, y, width, height, color);
        case Language::plain_text:
            return std::get<plain_text::Writer>(writer_).fill_rectangle(x, y, width, height,
                                                                         color);
        case Language::automatic: return CALC_ERROR_INVALID_STATE;
    }
    return CALC_ERROR_INVALID_STATE;
}

CalcResult Renderer::stroke_rectangle(const std::int32_t x, const std::int32_t y,
                                      const std::uint32_t width,
                                      const std::uint32_t height,
                                      const std::uint32_t line_width,
                                      const CalcColor color) {
    switch (language_) {
        case Language::pdf:
            return std::get<pdf::Writer>(writer_).stroke_rectangle(
                x, y, width, height, line_width, color);
        case Language::postscript:
            return std::get<postscript::Writer>(writer_).stroke_rectangle(
                x, y, width, height, line_width, color);
        case Language::pwg_raster:
            return std::get<pwg::Writer>(writer_).stroke_rectangle(
                x, y, width, height, line_width, color);
        case Language::pcl5e:
            return std::get<pcl5::Writer>(writer_).stroke_rectangle(
                x, y, width, height, line_width, color);
        case Language::plain_text:
            return std::get<plain_text::Writer>(writer_).stroke_rectangle(
                x, y, width, height, line_width, color);
        case Language::automatic: return CALC_ERROR_INVALID_STATE;
    }
    return CALC_ERROR_INVALID_STATE;
}

CalcResult Renderer::line(const std::int32_t x1, const std::int32_t y1,
                          const std::int32_t x2, const std::int32_t y2,
                          const std::uint32_t line_width, const CalcColor color) {
    switch (language_) {
        case Language::pdf:
            return std::get<pdf::Writer>(writer_).line(x1, y1, x2, y2, line_width, color);
        case Language::postscript:
            return std::get<postscript::Writer>(writer_).line(x1, y1, x2, y2, line_width,
                                                               color);
        case Language::pwg_raster:
            return std::get<pwg::Writer>(writer_).line(x1, y1, x2, y2, line_width, color);
        case Language::pcl5e:
            return std::get<pcl5::Writer>(writer_).line(x1, y1, x2, y2, line_width, color);
        case Language::plain_text:
            return std::get<plain_text::Writer>(writer_).line(x1, y1, x2, y2, line_width,
                                                               color);
        case Language::automatic: return CALC_ERROR_INVALID_STATE;
    }
    return CALC_ERROR_INVALID_STATE;
}

CalcResult Renderer::text(const std::int32_t x, const std::int32_t y,
                          const std::string_view utf8, const std::uint32_t scale,
                          const CalcColor color) {
    switch (language_) {
        case Language::pdf:
            return std::get<pdf::Writer>(writer_).text(x, y, utf8, scale, color);
        case Language::postscript:
            return std::get<postscript::Writer>(writer_).text(x, y, utf8, scale, color);
        case Language::pwg_raster:
            return std::get<pwg::Writer>(writer_).text(x, y, utf8, scale, color);
        case Language::pcl5e:
            return std::get<pcl5::Writer>(writer_).text(x, y, utf8, scale, color);
        case Language::plain_text:
            return std::get<plain_text::Writer>(writer_).text(x, y, utf8, scale, color);
        case Language::automatic: return CALC_ERROR_INVALID_STATE;
    }
    return CALC_ERROR_INVALID_STATE;
}

CalcResult Renderer::end_page() {
    switch (language_) {
        case Language::pdf: return std::get<pdf::Writer>(writer_).end_page();
        case Language::postscript: return std::get<postscript::Writer>(writer_).end_page();
        case Language::pwg_raster: return std::get<pwg::Writer>(writer_).end_page();
        case Language::pcl5e: return std::get<pcl5::Writer>(writer_).end_page();
        case Language::plain_text: return std::get<plain_text::Writer>(writer_).end_page();
        case Language::automatic: return CALC_ERROR_INVALID_STATE;
    }
    return CALC_ERROR_INVALID_STATE;
}

CalcResult Renderer::finish() {
    CalcResult result = CALC_ERROR_INVALID_STATE;
    switch (language_) {
        case Language::pdf: result = std::get<pdf::Writer>(writer_).finish(); break;
        case Language::postscript:
            result = std::get<postscript::Writer>(writer_).finish(); break;
        case Language::pwg_raster: result = std::get<pwg::Writer>(writer_).finish(); break;
        case Language::pcl5e: result = std::get<pcl5::Writer>(writer_).finish(); break;
        case Language::plain_text:
            result = std::get<plain_text::Writer>(writer_).finish(); break;
        case Language::automatic: return result;
    }
    if (result == CALC_OK) {
        writer_.emplace<std::monostate>();
        language_ = Language::automatic;
    }
    return result;
}

}  // namespace calc::print
