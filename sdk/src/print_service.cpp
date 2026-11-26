#include <calc/print_service.hpp>
#include <algorithm>

#include <string_view>

namespace calc::print {

Service::Service() {
    api_ = {sizeof(CalcPrintApi), this, begin_default, begin_page, fill_rectangle,
            stroke_rectangle, draw_line, draw_text, end_page, submit,
            cancel_document, status, cancel_job, release_job};
}

CalcResult Service::begin(Manager& manager, const ServiceBackend backend) {
    restore_after_application();
    manager_ = &manager;
    backend_ = backend;
    return available() ? static_cast<CalcResult>(CALC_OK)
                       : static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
}

bool Service::available() const {
    return manager_ != nullptr &&
           (manager_->state() == ManagerState::empty || manager_->state() == ManagerState::loaded) &&
           backend_.stage_begin != nullptr && backend_.stage_write != nullptr &&
           backend_.stage_finish != nullptr && backend_.stage_read != nullptr &&
           backend_.stage_discard != nullptr && backend_.transport_open != nullptr &&
           backend_.transport_status != nullptr && backend_.transport_write != nullptr &&
           backend_.transport_finish != nullptr &&
           backend_.transport_close != nullptr;
}

Service& Service::self(void* context) { return *static_cast<Service*>(context); }

CalcResult Service::render_sink(void* context, const std::uint8_t* data,
                                const std::size_t size) {
    Service& service = self(context);
    return service.backend_.stage_write(service.backend_.context, data, size);
}

CalcResult Service::source_read(void* context, const std::uint64_t offset, void* destination,
                                const std::size_t capacity, std::size_t* bytes_read) {
    if (bytes_read == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto& service = self(context);
    const auto prefix = service.renderer_.prefix();
    if (offset < prefix.size()) {
        const auto part = prefix.subspan(static_cast<size_t>(offset));
        *bytes_read = std::min(capacity, part.size());
        std::copy_n(part.data(), *bytes_read, static_cast<uint8_t*>(destination));
        return CALC_OK;
    }
    return service.backend_.stage_read(service.backend_.context, offset - prefix.size(),
                                              destination, capacity, *bytes_read);
}

CalcResult Service::transport_write(void* context, const void* data, const std::size_t size,
                                    std::size_t* bytes_written) {
    if (bytes_written == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    return self(context).backend_.transport_write(self(context).backend_.context, data, size,
                                                   *bytes_written);
}

CalcResult Service::begin_default(void* context, const CalcPrintRequest* request,
                                  CalcPrintHandle* handle) {
    Service& service = self(context);
    if (handle == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    *handle = CALC_INVALID_PRINT_HANDLE;
    if (!service.available()) return CALC_ERROR_UNSUPPORTED;
    if (request == nullptr || request->struct_size < sizeof(CalcPrintRequest) ||
        request->flags != 0U || request->reserved[0] != 0U || request->reserved[1] != 0U)
        return CALC_ERROR_INVALID_ARGUMENT;
    if (service.phase_ != Phase::idle) return CALC_ERROR_RESOURCE_BUSY;
    const Catalog& catalog = service.manager_->catalog();
    if (!catalog.has_default || catalog.default_index >= catalog.count)
        return CALC_ERROR_NOT_FOUND;
    service.selected_profile_ = catalog.profiles[catalog.default_index];
    if (!valid(service.selected_profile_)) return CALC_ERROR_INVALID_STATE;
    CalcResult result = service.backend_.stage_begin(service.backend_.context);
    if (result != CALC_OK) return result;
    result = service.renderer_.begin(service.selected_profile_, {&service, render_sink});
    if (result != CALC_OK) {
        static_cast<void>(service.backend_.stage_discard(service.backend_.context));
        service.reset();
        return result;
    }
    ++service.next_handle_;
    if (service.next_handle_ == CALC_INVALID_PRINT_HANDLE) ++service.next_handle_;
    service.document_handle_ = service.next_handle_;
    service.phase_ = Phase::document;
    *handle = service.document_handle_;
    return CALC_OK;
}

CalcResult Service::begin_page(void* context, const CalcPrintHandle handle,
                               const CalcDocumentPage* page) {
    Service& service = self(context);
    if (!service.valid_document(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    if (page == nullptr || page->struct_size < sizeof(CalcDocumentPage) ||
        page->reserved != 0U || page->width_points == 0U || page->height_points == 0U)
        return CALC_ERROR_INVALID_ARGUMENT;
    return service.renderer_.begin_page({page->width_points, page->height_points});
}

CalcResult Service::fill_rectangle(void* context, const CalcPrintHandle handle,
                                   const std::int32_t x, const std::int32_t y,
                                   const std::uint32_t width, const std::uint32_t height,
                                   const CalcColor color) {
    Service& service = self(context);
    return service.valid_document(handle)
        ? service.renderer_.fill_rectangle(x, y, width, height, color)
        : static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
}

CalcResult Service::stroke_rectangle(void* context, const CalcPrintHandle handle,
                                     const std::int32_t x, const std::int32_t y,
                                     const std::uint32_t width, const std::uint32_t height,
                                     const std::uint32_t line_width, const CalcColor color) {
    Service& service = self(context);
    return service.valid_document(handle)
        ? service.renderer_.stroke_rectangle(x, y, width, height, line_width, color)
        : static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
}

CalcResult Service::draw_line(void* context, const CalcPrintHandle handle,
                              const std::int32_t x1, const std::int32_t y1,
                              const std::int32_t x2, const std::int32_t y2,
                              const std::uint32_t line_width, const CalcColor color) {
    Service& service = self(context);
    return service.valid_document(handle)
        ? service.renderer_.line(x1, y1, x2, y2, line_width, color)
        : static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
}

CalcResult Service::draw_text(void* context, const CalcPrintHandle handle,
                              const std::int32_t x, const std::int32_t y, const char* utf8,
                              const std::size_t utf8_length, const std::uint32_t scale,
                              const CalcColor color) {
    Service& service = self(context);
    if (!service.valid_document(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    if (utf8 == nullptr && utf8_length != 0U) return CALC_ERROR_INVALID_ARGUMENT;
    return service.renderer_.text(x, y, {utf8 == nullptr ? "" : utf8, utf8_length},
                                  scale, color);
}

CalcResult Service::end_page(void* context, const CalcPrintHandle handle) {
    Service& service = self(context);
    return service.valid_document(handle) ? service.renderer_.end_page()
                                          : static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
}

CalcResult Service::submit(void* context, const CalcPrintHandle handle,
                           CalcPrintJobHandle* job) {
    Service& service = self(context);
    if (job == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    *job = CALC_INVALID_PRINT_JOB_HANDLE;
    if (!service.valid_document(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult result = service.renderer_.finish();
    if (result == CALC_OK)
        result = service.backend_.stage_finish(service.backend_.context, service.staged_size_);
    if (result == CALC_OK && service.staged_size_ == 0U) result = CALC_ERROR_IO;
    if (result == CALC_OK && effective_language(service.selected_profile_) == Language::pwg_raster) {
        result = service.renderer_.prepare_ipp_prefix(service.selected_profile_, service.staged_size_);
        service.staged_size_ += service.renderer_.prefix().size();
    }
    if (result == CALC_OK)
        result = service.backend_.transport_open(service.backend_.context,
                                                  service.selected_profile_);
    if (result != CALC_OK) {
        service.close_and_discard();
        service.reset();
        return result;
    }
    service.document_handle_ = CALC_INVALID_PRINT_HANDLE;
    ++service.next_handle_;
    if (service.next_handle_ == CALC_INVALID_PRINT_JOB_HANDLE) ++service.next_handle_;
    service.job_handle_ = service.next_handle_;
    service.final_status_ = {JobState::sending, CALC_ERROR_WOULD_BLOCK, 0U,
                             service.staged_size_};
    service.phase_ = Phase::connecting;
    *job = service.job_handle_;
    return CALC_OK;
}

CalcResult Service::cancel_document(void* context, const CalcPrintHandle handle) {
    Service& service = self(context);
    if (!service.valid_document(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    const CalcResult result = service.backend_.stage_discard(service.backend_.context);
    service.reset();
    return result;
}

CalcResult Service::pump() {
    if (phase_ == Phase::connecting) {
        const CalcResult connection = backend_.transport_status(backend_.context);
        if (connection == CALC_ERROR_WOULD_BLOCK) return connection;
        if (connection != CALC_OK) return fail_job(connection);
        const CalcResult started = job_.begin(staged_size_, {this, source_read},
                                              {this, transport_write});
        if (started != CALC_OK) return fail_job(started);
        phase_ = Phase::sending;
        final_status_ = job_.status();
        return CALC_OK;
    }
    if (phase_ == Phase::sending) {
        const CalcResult result = job_.pump();
        final_status_ = job_.status();
        if (!job_.terminal()) return result;
        if (final_status_.state != JobState::completed) {
            phase_ = Phase::terminal;
            close_and_discard();
            return result;
        }
        phase_ = Phase::draining;
    }
    if (phase_ != Phase::draining) return CALC_ERROR_INVALID_STATE;
    const CalcResult finish = backend_.transport_finish(backend_.context);
    if (finish == CALC_ERROR_WOULD_BLOCK) return finish;
    if (finish != CALC_OK) return fail_job(finish);
    phase_ = Phase::terminal;
    close_and_discard();
    return CALC_OK;
}

CalcResult Service::status(void* context, const CalcPrintJobHandle handle,
                           CalcPrintJobStatus* status) {
    Service& service = self(context);
    if (!service.valid_job(handle) || status == nullptr ||
        status->struct_size < sizeof(CalcPrintJobStatus)) return CALC_ERROR_INVALID_ARGUMENT;
    if (!service.background_pump_ && service.needs_pump()) {
        const CalcResult pump_result = service.pump();
        if (pump_result != CALC_OK && pump_result != CALC_ERROR_WOULD_BLOCK &&
            service.phase_ != Phase::terminal) return pump_result;
    }
    std::uint32_t state = CALC_PRINT_JOB_FAILED;
    if (service.phase_ == Phase::connecting) state = CALC_PRINT_JOB_CONNECTING;
    else if (service.phase_ == Phase::sending || service.phase_ == Phase::draining)
        state = CALC_PRINT_JOB_SENDING;
    else if (service.final_status_.state == JobState::completed) state = CALC_PRINT_JOB_COMPLETED;
    else if (service.final_status_.state == JobState::cancelled) state = CALC_PRINT_JOB_CANCELLED;
    *status = {sizeof(CalcPrintJobStatus), state, service.final_status_.result, 0U,
               service.final_status_.bytes_sent, service.final_status_.bytes_total};
    return CALC_OK;
}

CalcResult Service::cancel_job(void* context, const CalcPrintJobHandle handle) {
    Service& service = self(context);
    if (!service.valid_job(handle) ||
        (service.phase_ != Phase::connecting && service.phase_ != Phase::sending &&
         service.phase_ != Phase::draining))
        return CALC_ERROR_INVALID_ARGUMENT;
    if (service.phase_ == Phase::sending) static_cast<void>(service.job_.cancel());
    service.final_status_ = {JobState::cancelled, CALC_ERROR_CANCELLED,
                             service.final_status_.bytes_sent, service.staged_size_};
    service.phase_ = Phase::terminal;
    service.close_and_discard();
    return CALC_OK;
}

CalcResult Service::release_job(void* context, const CalcPrintJobHandle handle) {
    Service& service = self(context);
    if (!service.valid_job(handle) || service.phase_ != Phase::terminal)
        return CALC_ERROR_INVALID_STATE;
    service.reset();
    return CALC_OK;
}

bool Service::valid_document(const CalcPrintHandle handle) const {
    return phase_ == Phase::document && handle != CALC_INVALID_PRINT_HANDLE &&
           handle == document_handle_;
}

bool Service::valid_job(const CalcPrintJobHandle handle) const {
    return (phase_ == Phase::connecting || phase_ == Phase::sending ||
            phase_ == Phase::draining ||
            phase_ == Phase::terminal) && handle != CALC_INVALID_PRINT_JOB_HANDLE &&
           handle == job_handle_;
}

CalcResult Service::fail_job(const CalcResult result) {
    final_status_ = {JobState::failed,
                     result < CALC_OK ? result : static_cast<CalcResult>(CALC_ERROR_IO),
                     final_status_.bytes_sent, staged_size_};
    phase_ = Phase::terminal;
    close_and_discard();
    return final_status_.result;
}

void Service::close_and_discard() {
    if (backend_.transport_close != nullptr)
        static_cast<void>(backend_.transport_close(backend_.context));
    if (backend_.stage_discard != nullptr)
        static_cast<void>(backend_.stage_discard(backend_.context));
}

void Service::restore_after_application() {
    if (phase_ != Phase::idle) close_and_discard();
    reset();
}

void Service::reset() {
    renderer_ = {};
    job_.reclaim();
    selected_profile_ = {};
    final_status_ = {};
    phase_ = Phase::idle;
    document_handle_ = CALC_INVALID_PRINT_HANDLE;
    job_handle_ = CALC_INVALID_PRINT_JOB_HANDLE;
    staged_size_ = 0U;
}

}  // namespace calc::print
