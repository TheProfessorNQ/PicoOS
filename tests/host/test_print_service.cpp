#include <calc/print_service.hpp>
#include "app/printing_validation.hpp"
#include <hardware/watchdog.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

template <std::size_t Size>
void assign(std::array<char, Size>& destination, const std::string_view value) {
    std::copy(value.begin(), value.end(), destination.begin());
    destination[value.size()] = '\0';
}

struct Store {
    std::array<std::uint8_t, calc::print::encoded_catalog_size> bytes{};
    bool exists{};

    static CalcResult load(void* context, void* destination, const std::size_t capacity,
                           std::size_t& read) {
        auto& self = *static_cast<Store*>(context);
        if (!self.exists) return CALC_ERROR_NOT_FOUND;
        if (capacity < self.bytes.size()) return CALC_ERROR_NO_SPACE;
        std::memcpy(destination, self.bytes.data(), self.bytes.size());
        read = self.bytes.size();
        return CALC_OK;
    }

    static CalcResult replace(void* context, const void* data, const std::size_t size) {
        auto& self = *static_cast<Store*>(context);
        if (data == nullptr || size != self.bytes.size()) return CALC_ERROR_INVALID_ARGUMENT;
        std::memcpy(self.bytes.data(), data, size);
        self.exists = true;
        return CALC_OK;
    }
};

struct Backend {
    std::vector<std::uint8_t> staged;
    std::vector<std::uint8_t> sent;
    bool staging{};
    bool transport{};
    bool hold_connect{};
    unsigned connect_polls{};
    unsigned finish_polls{};
    unsigned discards{};

    static CalcResult stage_begin(void* context) {
        auto& self = *static_cast<Backend*>(context);
        self.staged.clear();
        self.staging = true;
        return CALC_OK;
    }
    static CalcResult stage_write(void* context, const std::uint8_t* data,
                                  const std::size_t size) {
        auto& self = *static_cast<Backend*>(context);
        if (!self.staging || (data == nullptr && size != 0U)) return CALC_ERROR_INVALID_STATE;
        self.staged.insert(self.staged.end(), data, data + size);
        return CALC_OK;
    }
    static CalcResult stage_finish(void* context, std::uint64_t& size) {
        auto& self = *static_cast<Backend*>(context);
        if (!self.staging) return CALC_ERROR_INVALID_STATE;
        size = self.staged.size();
        return CALC_OK;
    }
    static CalcResult stage_read(void* context, const std::uint64_t offset, void* destination,
                                 const std::size_t capacity, std::size_t& read) {
        auto& self = *static_cast<Backend*>(context);
        if (destination == nullptr || offset > self.staged.size())
            return CALC_ERROR_INVALID_ARGUMENT;
        read = std::min<std::size_t>(capacity, self.staged.size() -
            static_cast<std::size_t>(offset));
        std::memcpy(destination, self.staged.data() + offset, read);
        return CALC_OK;
    }
    static CalcResult stage_discard(void* context) {
        auto& self = *static_cast<Backend*>(context);
        self.staging = false;
        ++self.discards;
        return CALC_OK;
    }
    static CalcResult transport_open(void* context, const calc::print::Profile&) {
        auto& self = *static_cast<Backend*>(context);
        self.sent.clear();
        self.transport = true;
        self.connect_polls = 0U;
        self.finish_polls = 0U;
        return CALC_OK;
    }
    static CalcResult transport_status(void* context) {
        auto& self = *static_cast<Backend*>(context);
        if (!self.transport) return CALC_ERROR_INVALID_STATE;
        if (self.hold_connect) return CALC_ERROR_WOULD_BLOCK;
        return self.connect_polls++ == 0U ? CALC_ERROR_WOULD_BLOCK : CALC_OK;
    }
    static CalcResult transport_write(void* context, const void* data, const std::size_t size,
                                      std::size_t& written) {
        auto& self = *static_cast<Backend*>(context);
        if (!self.transport || data == nullptr) return CALC_ERROR_INVALID_STATE;
        written = std::min<std::size_t>(size, 137U);
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        self.sent.insert(self.sent.end(), bytes, bytes + written);
        return CALC_OK;
    }
    static CalcResult transport_finish(void* context) {
        auto& self = *static_cast<Backend*>(context);
        if (!self.transport) return CALC_ERROR_INVALID_STATE;
        return self.finish_polls++ == 0U ? CALC_ERROR_WOULD_BLOCK : CALC_OK;
    }
    static CalcResult transport_close(void* context) {
        static_cast<Backend*>(context)->transport = false;
        return CALC_OK;
    }

    calc::print::ServiceBackend callbacks() {
        return {this, stage_begin, stage_write, stage_finish, stage_read, stage_discard,
                transport_open, transport_status, transport_write, transport_finish,
                transport_close};
    }
};

calc::print::Profile profile() {
    calc::print::Profile value{};
    assign(value.id, "printer.test");
    assign(value.display_name, "Test PDF printer");
    assign(value.host, "192.0.2.10");
    value.evidence = calc::print::evidence_raw_port;
    value.languages = calc::print::language_bit(calc::print::Language::pdf);
    value.paper_sizes = calc::print::paper_letter;
    value.default_paper = calc::print::paper_letter;
    return value;
}

}  // namespace

int main() {
    Store store;
    calc::print::Manager manager;
    require(manager.begin({&store, Store::load, Store::replace}) == CALC_OK,
            "empty printer manager starts");
    Backend backend;
    calc::print::Service service;
    require(service.begin(manager, backend.callbacks()) == CALC_OK && service.api() != nullptr,
            "resident print service starts with bounded staging and transport backend");

    CalcPrintRequest request{sizeof(CalcPrintRequest), 0U, {0U, 0U}};
    CalcPrintHandle document{};
    require(service.api()->begin_default(service.api()->context, &request, &document) ==
                CALC_ERROR_NOT_FOUND,
            "printing without a saved default fails explicitly");
    std::size_t index{};
    require(manager.merge(profile(), index) == CALC_OK && manager.make_default(index) == CALC_OK,
            "test printer becomes the durable default");
    require(service.api()->begin_default(service.api()->context, &request, &document) == CALC_OK &&
                document != CALC_INVALID_PRINT_HANDLE,
            "application begins a format-neutral document for the default printer");
    CalcDocumentPage page{sizeof(CalcDocumentPage), 612U, 792U, 0U};
    require(service.api()->begin_page(service.api()->context, document, &page) == CALC_OK &&
                service.api()->draw_text(service.api()->context, document, 36, 36,
                                          "PicoOS report", 13U, 2U,
                                          CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                service.api()->end_page(service.api()->context, document) == CALC_OK,
            "semantic page commands render without printer-language decisions in the app");
    CalcPrintJobHandle job{};
    require(service.api()->submit(service.api()->context, document, &job) == CALC_OK &&
                job != CALC_INVALID_PRINT_JOB_HANDLE,
            "finished document becomes an asynchronous print job");
    require(backend.staged.size() > 5U && backend.staged[0] == '%' && backend.staged[1] == 'P' &&
                backend.staged[2] == 'D' && backend.staged[3] == 'F',
            "saved capabilities select PDF before bytes are staged");

    CalcPrintJobStatus status{sizeof(CalcPrintJobStatus)};
    require(service.api()->status(service.api()->context, job, &status) == CALC_OK &&
                status.state == CALC_PRINT_JOB_CONNECTING,
            "job exposes nonblocking connection progress");
    for (std::size_t attempt = 0U; attempt < 10'000U &&
         status.state != CALC_PRINT_JOB_COMPLETED; ++attempt) {
        require(service.api()->status(service.api()->context, job, &status) == CALC_OK,
                "status polling advances one bounded spool operation");
    }
    require(status.state == CALC_PRINT_JOB_COMPLETED && status.result == CALC_OK &&
                status.bytes_sent == status.bytes_total && backend.sent == backend.staged &&
                backend.finish_polls == 2U && !backend.transport && !backend.staging,
            "resident service drains acknowledged bytes before cleaning transport/staging");
    require(service.api()->release_job(service.api()->context, job) == CALC_OK,
            "terminal job is explicitly released");

    require(service.api()->begin_default(service.api()->context, &request, &document) == CALC_OK,
            "service accepts another document after release");
    require(service.api()->cancel_document(service.api()->context, document) == CALC_OK &&
                !backend.staging,
            "abandoned document staging is reclaimed");

    service.set_background_pump(true);
    require(service.api()->begin_default(service.api()->context, &request, &document) == CALC_OK &&
                service.api()->begin_page(service.api()->context, document, &page) == CALC_OK &&
                service.api()->end_page(service.api()->context, document) == CALC_OK &&
                service.api()->submit(service.api()->context, document, &job) == CALC_OK,
            "background mode accepts a complete document");
    require(service.api()->status(service.api()->context, job, &status) == CALC_OK &&
                status.state == CALC_PRINT_JOB_CONNECTING && backend.connect_polls == 0U,
            "background status observes progress without advancing I/O");
    for (std::size_t attempt = 0U; service.needs_pump() && attempt < 10'000U; ++attempt)
        static_cast<void>(service.pump());
    require(service.api()->status(service.api()->context, job, &status) == CALC_OK &&
                status.state == CALC_PRINT_JOB_COMPLETED && backend.sent == backend.staged &&
                service.api()->release_job(service.api()->context, job) == CALC_OK,
            "worker pumping independently publishes a releasable completed job");

    service.set_background_pump(false);
    std::uint64_t microseconds{};
    CalcCoreApi core{};
    core.struct_size=sizeof(core); core.context=&microseconds;
    core.monotonic_microseconds=[](void* p) { return *static_cast<std::uint64_t*>(p); };
    core.sleep_milliseconds=[](void* p,std::uint32_t ms) { *static_cast<std::uint64_t*>(p)+=ms*1000ULL; };
    CalcApi api{}; api.struct_size=sizeof(api); api.abi_version=CALC_ABI_VERSION;
    api.capabilities=CALC_CAPABILITY_PRINT; api.core=&core; api.print=service.api();
    require(calc::app::run_print_validation(&api,false)==CALC_OK && backend.sent==backend.staged &&
                !backend.transport && !backend.staging,"device diagnostic completes exact service bytes and cleanup");
    require(calc::app::run_print_validation(&api,true)==CALC_OK && backend.sent.empty() &&
                !backend.transport && !backend.staging,"device diagnostic cancels before transfer and releases job");
    backend.hold_connect=true;
    const auto before_timeout_refreshes=diagnostic_watchdog_updates;
    require(calc::app::run_print_validation(&api,false)==CALC_ERROR_TIMEOUT &&
                !backend.transport && !backend.staging &&
                diagnostic_watchdog_updates>before_timeout_refreshes,
                "diagnostic bounds stalled connection, refreshes watchdog and cleans up");
    backend.hold_connect=false;
    require(calc::app::run_print_validation(&api,false)==CALC_OK,"diagnostic recovers after cancellation/timeout");
    std::cout << "print service tests passed\n";
    return 0;
}
