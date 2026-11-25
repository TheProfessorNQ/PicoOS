#include <calc/document_service.hpp>

#include "host_files.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::filesystem::path root = std::filesystem::temp_directory_path() /
        ("picoos-document-test-" + std::to_string(nonce));
    std::error_code error;
    std::filesystem::create_directories(root, error);
    require(!error, "temporary app directory created");

    picoos::sim::HostFiles files;
    require(files.begin(root) == CALC_OK, "host private files begin");
    calc::document::Service service(files.api());
    require(service.available(), "resident document service available");
    const CalcDocumentApi* api = service.api();
    require(api != nullptr && api->struct_size == sizeof(CalcDocumentApi),
            "complete ABI 0.13 table");

    CalcDocumentHandle handle{};
    constexpr std::string_view path = "reports/inspection.pdf";
    require(files.api()->make_directory(files.api()->context, "reports", 7U) == CALC_OK,
            "report directory created");
    require(api->begin_file(api->context, path.data(), path.size(),
                            CALC_DOCUMENT_FORMAT_PDF, &handle) == CALC_OK &&
                handle != CALC_INVALID_DOCUMENT_HANDLE,
            "PDF file document begins");
    CalcDocumentHandle second{};
    require(api->begin_file(api->context, "other.pdf", 9U,
                            CALC_DOCUMENT_FORMAT_PDF, &second) == CALC_ERROR_RESOURCE_BUSY,
            "one foreground document at a time");
    const CalcDocumentPage page{sizeof(CalcDocumentPage), 612U, 792U, 0U};
    require(api->begin_page(api->context, handle, &page) == CALC_OK,
            "document page begins");
    require(api->fill_rectangle(api->context, handle, 24, 24, 200U, 36U,
                                CALC_COLOR_RGB(12, 36, 72)) == CALC_OK &&
                api->stroke_rectangle(api->context, handle, 24, 72, 200U, 48U, 2U,
                                      CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                api->draw_line(api->context, handle, 24, 132, 300, 132, 1U,
                               CALC_COLOR_RGB(220, 80, 20)) == CALC_OK,
            "document shapes draw through ABI");
    constexpr std::string_view report = "Position \xE2\x8C\x96  0.25 \xC2\xB1 0.02 mm";
    require(api->draw_text(api->context, handle, 24, 150, report.data(), report.size(), 3U,
                           CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                api->end_page(api->context, handle) == CALC_OK &&
                api->finish(api->context, handle) == CALC_OK,
            "document is streamed and finalized");

    std::ifstream input(root / "reports" / "inspection.pdf", std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(input)),
                            std::istreambuf_iterator<char>());
    require(bytes.starts_with("%PDF-1.4\n%PicoOS\n") && bytes.ends_with("%%EOF\n") &&
                bytes.find("/MediaBox [0 0 612 792]") != std::string::npos,
            "finished private file is a complete PDF");
    input.close();

    constexpr std::string_view cancelled_path = "reports/cancelled.pdf";
    require(api->begin_file(api->context, cancelled_path.data(), cancelled_path.size(),
                            CALC_DOCUMENT_FORMAT_PDF, &handle) == CALC_OK &&
                api->cancel(api->context, handle) == CALC_OK &&
                !std::filesystem::exists(root / "reports" / "cancelled.pdf"),
            "cancel removes partial output");
    constexpr std::string_view abandoned_path = "reports/abandoned.pdf";
    require(api->begin_file(api->context, abandoned_path.data(), abandoned_path.size(),
                            CALC_DOCUMENT_FORMAT_PDF, &handle) == CALC_OK,
            "abandoned document begins");
    service.restore_after_application();
    require(!std::filesystem::exists(root / "reports" / "abandoned.pdf"),
            "app cleanup removes abandoned output");

    files.end();
    std::filesystem::remove_all(root, error);
    require(!error, "temporary app directory removed");
    std::cout << "document service tests passed\n";
    return 0;
}
