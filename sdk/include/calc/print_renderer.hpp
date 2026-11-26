#ifndef CALC_PRINT_RENDERER_HPP
#define CALC_PRINT_RENDERER_HPP

#include <calc/pcl5.hpp>
#include <calc/ipp_job.hpp>
#include <calc/pwg_raster.hpp>
#include <calc/plain_text.hpp>
#include <calc/postscript.hpp>
#include <calc/printer.hpp>

#include <cstdint>
#include <string_view>
#include <variant>

namespace calc::print {

// Common semantic document renderer. The printer profile chooses the concrete
// wire format before any bytes are emitted; callers draw one document without
// needing PDF, PostScript, PCL, or plain-text conditionals.
class Renderer final {
public:
    [[nodiscard]] CalcResult begin(const Profile& profile, pdf::Sink sink);
    [[nodiscard]] CalcResult begin_page(pdf::PageSize size);
    [[nodiscard]] CalcResult fill_rectangle(std::int32_t x, std::int32_t y,
                                            std::uint32_t width, std::uint32_t height,
                                            CalcColor color);
    [[nodiscard]] CalcResult stroke_rectangle(std::int32_t x, std::int32_t y,
                                              std::uint32_t width, std::uint32_t height,
                                              std::uint32_t line_width, CalcColor color);
    [[nodiscard]] CalcResult line(std::int32_t x1, std::int32_t y1,
                                  std::int32_t x2, std::int32_t y2,
                                  std::uint32_t line_width, CalcColor color);
    [[nodiscard]] CalcResult text(std::int32_t x, std::int32_t y,
                                  std::string_view utf8, std::uint32_t scale,
                                  CalcColor color);
    [[nodiscard]] CalcResult end_page();
    [[nodiscard]] CalcResult finish();

    CalcResult prepare_ipp_prefix(const Profile& profile, uint64_t document_size) {
        return writer_.emplace<ipp::JobRequest>().build(profile, document_size);
    }
    std::span<const uint8_t> prefix() const {
        const auto* request = std::get_if<ipp::JobRequest>(&writer_);
        return request ? std::span<const uint8_t>(request->bytes.data(), request->size) : std::span<const uint8_t>{};
    }
    [[nodiscard]] Language language() const { return language_; }

private:
    using Writer = std::variant<std::monostate, pdf::Writer, postscript::Writer,
                                pcl5::Writer, pwg::Writer, ipp::JobRequest, plain_text::Writer>;

    Writer writer_{};
    Language language_{Language::automatic};
};

}  // namespace calc::print

#endif
