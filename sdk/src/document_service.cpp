#include <calc/document_service.hpp>

#include <algorithm>
#include <string_view>

namespace calc::document {

Service::Service(const CalcFilesApi* files) : files_(files) {
    api_ = {static_cast<std::uint32_t>(sizeof(CalcDocumentApi)), this,
            begin_file, begin_page, fill_rectangle, stroke_rectangle,
            draw_line, draw_text, end_page, finish, cancel};
}

bool Service::available() const {
    return files_ != nullptr && files_->struct_size >= sizeof(CalcFilesApi) &&
           files_->open != nullptr && files_->close != nullptr &&
           files_->write != nullptr && files_->flush != nullptr &&
           files_->remove != nullptr;
}

void Service::restore_after_application() {
    if (handle_ != CALC_INVALID_DOCUMENT_HANDLE) static_cast<void>(discard());
    reset();
}

Service& Service::self(void* context) { return *static_cast<Service*>(context); }

CalcResult Service::write_sink(void* context, const std::uint8_t* data,
                               const std::size_t size) {
    Service& service = self(context);
    if (!service.available() || service.file_ == CALC_INVALID_FILE_HANDLE ||
        (data == nullptr && size != 0U)) return CALC_ERROR_INVALID_STATE;
    std::size_t offset{};
    while (offset < size) {
        std::size_t written{};
        const CalcResult result = service.files_->write(service.files_->context,
                                                        service.file_, data + offset,
                                                        size - offset, &written);
        if (result != CALC_OK) return result;
        if (written == 0U || written > size - offset) return CALC_ERROR_IO;
        offset += written;
    }
    return CALC_OK;
}

CalcResult Service::begin_file(void* context, const char* path,
                               const std::size_t path_length, const std::uint32_t format,
                               CalcDocumentHandle* handle) {
    Service& service = self(context);
    if (handle == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    *handle = CALC_INVALID_DOCUMENT_HANDLE;
    if (!service.available()) return CALC_ERROR_UNSUPPORTED;
    if (service.handle_ != CALC_INVALID_DOCUMENT_HANDLE) return CALC_ERROR_RESOURCE_BUSY;
    if (path == nullptr || path_length == 0U ||
        path_length > files::maximum_relative_path ||
        std::string_view(path, path_length).find('\0') != std::string_view::npos ||
        format != CALC_DOCUMENT_FORMAT_PDF) return CALC_ERROR_INVALID_ARGUMENT;

    CalcFileHandle file{};
    const CalcResult open_result = service.files_->open(
        service.files_->context, path, path_length,
        CALC_FILE_OPEN_WRITE | CALC_FILE_OPEN_CREATE | CALC_FILE_OPEN_TRUNCATE, &file);
    if (open_result != CALC_OK) return open_result;
    service.file_ = file;
    std::copy_n(path, path_length, service.path_.begin());
    service.path_[path_length] = '\0';
    service.path_length_ = path_length;
    service.writer_ = {};
    const CalcResult writer_result = service.writer_.begin({&service, write_sink});
    if (writer_result != CALC_OK) {
        static_cast<void>(service.discard());
        service.reset();
        return writer_result;
    }
    ++service.next_handle_;
    if (service.next_handle_ == CALC_INVALID_DOCUMENT_HANDLE) ++service.next_handle_;
    service.handle_ = service.next_handle_;
    *handle = service.handle_;
    return CALC_OK;
}

CalcResult Service::begin_page(void* context, const CalcDocumentHandle handle,
                               const CalcDocumentPage* page) {
    Service& service = self(context);
    if (!service.valid_handle(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    if (page == nullptr || page->struct_size < sizeof(CalcDocumentPage) ||
        page->reserved != 0U) return CALC_ERROR_INVALID_ARGUMENT;
    return service.writer_.begin_page({page->width_points, page->height_points});
}

CalcResult Service::fill_rectangle(void* context, const CalcDocumentHandle handle,
                                   const std::int32_t x, const std::int32_t y,
                                   const std::uint32_t width, const std::uint32_t height,
                                   const CalcColor color) {
    Service& service = self(context);
    return service.valid_handle(handle)
        ? service.writer_.fill_rectangle(x, y, width, height, color)
        : static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
}

CalcResult Service::stroke_rectangle(void* context, const CalcDocumentHandle handle,
                                     const std::int32_t x, const std::int32_t y,
                                     const std::uint32_t width, const std::uint32_t height,
                                     const std::uint32_t line_width,
                                     const CalcColor color) {
    Service& service = self(context);
    return service.valid_handle(handle)
        ? service.writer_.stroke_rectangle(x, y, width, height, line_width, color)
        : static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
}

CalcResult Service::draw_line(void* context, const CalcDocumentHandle handle,
                              const std::int32_t x1, const std::int32_t y1,
                              const std::int32_t x2, const std::int32_t y2,
                              const std::uint32_t line_width, const CalcColor color) {
    Service& service = self(context);
    return service.valid_handle(handle)
        ? service.writer_.line(x1, y1, x2, y2, line_width, color)
        : static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
}

CalcResult Service::draw_text(void* context, const CalcDocumentHandle handle,
                              const std::int32_t x, const std::int32_t y,
                              const char* utf8, const std::size_t utf8_length,
                              const std::uint32_t scale, const CalcColor color) {
    Service& service = self(context);
    if (!service.valid_handle(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    if (utf8 == nullptr && utf8_length != 0U) return CALC_ERROR_INVALID_ARGUMENT;
    return service.writer_.text(x, y, {utf8 == nullptr ? "" : utf8, utf8_length}, scale, color);
}

CalcResult Service::end_page(void* context, const CalcDocumentHandle handle) {
    Service& service = self(context);
    return service.valid_handle(handle) ? service.writer_.end_page()
                                        : static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
}

CalcResult Service::finish(void* context, const CalcDocumentHandle handle) {
    Service& service = self(context);
    if (!service.valid_handle(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult result = service.writer_.finish();
    if (result == CALC_OK)
        result = service.files_->flush(service.files_->context, service.file_);
    const CalcResult close_result = service.files_->close(service.files_->context, service.file_);
    service.file_ = CALC_INVALID_FILE_HANDLE;
    if (result == CALC_OK && close_result != CALC_OK) result = close_result;
    if (result != CALC_OK && service.path_length_ != 0U)
        static_cast<void>(service.files_->remove(service.files_->context,
                                                 service.path_.data(), service.path_length_));
    service.reset();
    return result;
}

CalcResult Service::cancel(void* context, const CalcDocumentHandle handle) {
    Service& service = self(context);
    if (!service.valid_handle(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    const CalcResult result = service.discard();
    service.reset();
    return result;
}

bool Service::valid_handle(const CalcDocumentHandle handle) const {
    return handle != CALC_INVALID_DOCUMENT_HANDLE && handle == handle_;
}

CalcResult Service::discard() {
    CalcResult result = CALC_OK;
    if (file_ != CALC_INVALID_FILE_HANDLE) {
        result = files_->close(files_->context, file_);
        file_ = CALC_INVALID_FILE_HANDLE;
    }
    if (path_length_ != 0U) {
        const CalcResult remove_result = files_->remove(files_->context,
                                                        path_.data(), path_length_);
        if (result == CALC_OK && remove_result != CALC_OK &&
            remove_result != CALC_ERROR_NOT_FOUND) result = remove_result;
    }
    return result;
}

void Service::reset() {
    writer_ = {};
    path_ = {};
    path_length_ = 0U;
    file_ = CALC_INVALID_FILE_HANDLE;
    handle_ = CALC_INVALID_DOCUMENT_HANDLE;
}

}  // namespace calc::document
