#ifndef CALC_PRINT_SERVICE_HPP
#define CALC_PRINT_SERVICE_HPP

#include <calc/api.h>
#include <calc/print_job.hpp>
#include <calc/print_renderer.hpp>
#include <calc/printer_manager.hpp>

#include <cstddef>
#include <cstdint>

namespace calc::print {

// Platform operations owned by PicoOS. Staging must be persistent storage, not
// a whole-document RAM buffer. Transport operations represent Wi-Fi raw TCP in
// production; diagnostic/accessory transports are intentionally separate.
struct ServiceBackend {
    void* context{};
    CalcResult (*stage_begin)(void* context){};
    CalcResult (*stage_write)(void* context, const std::uint8_t* data, std::size_t size){};
    CalcResult (*stage_finish)(void* context, std::uint64_t& size){};
    CalcResult (*stage_read)(void* context, std::uint64_t offset, void* destination,
                             std::size_t capacity, std::size_t& bytes_read){};
    CalcResult (*stage_discard)(void* context){};
    CalcResult (*transport_open)(void* context, const Profile& profile){};
    CalcResult (*transport_status)(void* context){};
    CalcResult (*transport_write)(void* context, const void* data, std::size_t size,
                                  std::size_t& bytes_written){};
    // Returns WOULD_BLOCK until all bytes accepted by transport_write are
    // durably acknowledged by the peer. This keeps a slow printer from losing
    // the tail of a job when the service closes its socket.
    CalcResult (*transport_finish)(void* context){};
    CalcResult (*transport_close)(void* context){};
};

class Service final {
public:
    Service();

    [[nodiscard]] CalcResult begin(Manager& manager, ServiceBackend backend);
    [[nodiscard]] bool available() const;
    [[nodiscard]] const CalcPrintApi* api() const { return available() ? &api_ : nullptr; }

    // Advances at most one connection poll or one 2 KiB spool operation.
    [[nodiscard]] CalcResult pump();
    void set_background_pump(bool enabled) { background_pump_ = enabled; }
    [[nodiscard]] bool needs_pump() const {
        return phase_ == Phase::connecting || phase_ == Phase::sending || phase_ == Phase::draining;
    }
    [[nodiscard]] bool job_matches(CalcPrintJobHandle handle) const { return valid_job(handle); }
    void restore_after_application();

private:
    enum class Phase : std::uint8_t {
        idle,
        document,
        connecting,
        sending,
        draining,
        terminal,
    };

    static Service& self(void* context);
    static CalcResult render_sink(void* context, const std::uint8_t* data, std::size_t size);
    static CalcResult source_read(void* context, std::uint64_t offset, void* destination,
                                  std::size_t capacity, std::size_t* bytes_read);
    static CalcResult transport_write(void* context, const void* data, std::size_t size,
                                      std::size_t* bytes_written);

    static CalcResult begin_default(void*, const CalcPrintRequest*, CalcPrintHandle*);
    static CalcResult begin_page(void*, CalcPrintHandle, const CalcDocumentPage*);
    static CalcResult fill_rectangle(void*, CalcPrintHandle, std::int32_t, std::int32_t,
                                     std::uint32_t, std::uint32_t, CalcColor);
    static CalcResult stroke_rectangle(void*, CalcPrintHandle, std::int32_t, std::int32_t,
                                       std::uint32_t, std::uint32_t, std::uint32_t,
                                       CalcColor);
    static CalcResult draw_line(void*, CalcPrintHandle, std::int32_t, std::int32_t,
                                std::int32_t, std::int32_t, std::uint32_t, CalcColor);
    static CalcResult draw_text(void*, CalcPrintHandle, std::int32_t, std::int32_t,
                                const char*, std::size_t, std::uint32_t, CalcColor);
    static CalcResult end_page(void*, CalcPrintHandle);
    static CalcResult submit(void*, CalcPrintHandle, CalcPrintJobHandle*);
    static CalcResult cancel_document(void*, CalcPrintHandle);
    static CalcResult status(void*, CalcPrintJobHandle, CalcPrintJobStatus*);
    static CalcResult cancel_job(void*, CalcPrintJobHandle);
    static CalcResult release_job(void*, CalcPrintJobHandle);

    [[nodiscard]] bool valid_document(CalcPrintHandle handle) const;
    [[nodiscard]] bool valid_job(CalcPrintJobHandle handle) const;
    CalcResult fail_job(CalcResult result);
    void close_and_discard();
    void reset();

    Manager* manager_{};
    ServiceBackend backend_{};
    CalcPrintApi api_{};
    Renderer renderer_{};
    Job job_{};
    Profile selected_profile_{};
    JobStatus final_status_{};
    Phase phase_{Phase::idle};
    CalcPrintHandle document_handle_{CALC_INVALID_PRINT_HANDLE};
    CalcPrintJobHandle job_handle_{CALC_INVALID_PRINT_JOB_HANDLE};
    std::uint32_t next_handle_{};
    std::uint64_t staged_size_{};
    bool background_pump_{};
};

}  // namespace calc::print

#endif
