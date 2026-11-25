#ifndef CALC_DOCUMENT_SERVICE_HPP
#define CALC_DOCUMENT_SERVICE_HPP

#include <calc/api.h>
#include <calc/pdf.hpp>
#include <calc/scoped_path.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::document {

class Service final {
public:
    explicit Service(const CalcFilesApi* files);

    [[nodiscard]] bool available() const;
    [[nodiscard]] const CalcDocumentApi* api() const { return available() ? &api_ : nullptr; }
    void restore_after_application();

private:
    static Service& self(void* context);
    static CalcResult write_sink(void* context, const std::uint8_t* data, std::size_t size);
    static CalcResult begin_file(void* context, const char* path, std::size_t path_length,
                                 std::uint32_t format, CalcDocumentHandle* handle);
    static CalcResult begin_page(void* context, CalcDocumentHandle handle,
                                 const CalcDocumentPage* page);
    static CalcResult fill_rectangle(void* context, CalcDocumentHandle handle,
                                     std::int32_t x, std::int32_t y,
                                     std::uint32_t width, std::uint32_t height,
                                     CalcColor color);
    static CalcResult stroke_rectangle(void* context, CalcDocumentHandle handle,
                                       std::int32_t x, std::int32_t y,
                                       std::uint32_t width, std::uint32_t height,
                                       std::uint32_t line_width, CalcColor color);
    static CalcResult draw_line(void* context, CalcDocumentHandle handle,
                                std::int32_t x1, std::int32_t y1,
                                std::int32_t x2, std::int32_t y2,
                                std::uint32_t line_width, CalcColor color);
    static CalcResult draw_text(void* context, CalcDocumentHandle handle,
                                std::int32_t x, std::int32_t y, const char* utf8,
                                std::size_t utf8_length, std::uint32_t scale,
                                CalcColor color);
    static CalcResult end_page(void* context, CalcDocumentHandle handle);
    static CalcResult finish(void* context, CalcDocumentHandle handle);
    static CalcResult cancel(void* context, CalcDocumentHandle handle);

    [[nodiscard]] bool valid_handle(CalcDocumentHandle handle) const;
    CalcResult discard();
    void reset();

    const CalcFilesApi* files_{};
    CalcDocumentApi api_{};
    pdf::Writer writer_{};
    std::array<char, files::maximum_relative_path + 1U> path_{};
    std::size_t path_length_{};
    CalcFileHandle file_{CALC_INVALID_FILE_HANDLE};
    CalcDocumentHandle handle_{CALC_INVALID_DOCUMENT_HANDLE};
    CalcDocumentHandle next_handle_{};
};

}  // namespace calc::document

#endif
