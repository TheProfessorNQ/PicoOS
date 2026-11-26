#include "host_print_backend.hpp"
#include "host_printer_store.hpp"

#include <calc/print_service.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string_view>
#include <thread>
#include <vector>

#include <windows.h>
#include <ws2tcpip.h>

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

}  // namespace

int main() {
    const std::filesystem::path root = std::filesystem::temp_directory_path() /
        ("picoos-host-print-service-" + std::to_string(GetCurrentProcessId()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    error.clear();
    std::filesystem::create_directories(root, error);
    require(!error, "temporary system-data directory is created");

    picoos::sim::HostPrinterStore store;
    require(store.begin(root) == CALC_OK, "OS-owned host printer store starts");
    calc::print::Manager manager;
    require(manager.begin(store.backend()) == CALC_OK, "persistent printer manager starts");
    picoos::sim::HostPrintBackend backend;

    const SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    require(listener != INVALID_SOCKET, "loopback printer socket opens");
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0U;
    require(bind(listener, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0 &&
                listen(listener, 1) == 0,
            "loopback printer listens");
    int address_size = sizeof(address);
    require(getsockname(listener, reinterpret_cast<sockaddr*>(&address), &address_size) == 0,
            "loopback printer reports its ephemeral test port");
    require(backend.begin(root, ntohs(address.sin_port)) == CALC_OK,
            "host staging and raw-TCP backend starts with isolated test transport");

    calc::print::Profile profile{};
    assign(profile.id, "printer.integrated-loopback");
    assign(profile.display_name, "Integrated loopback printer");
    assign(profile.host, "127.0.0.1");
    profile.port = calc::print::raw_tcp_port;
    profile.evidence = calc::print::evidence_raw_port;
    profile.languages = calc::print::language_bit(calc::print::Language::pdf);
    profile.paper_sizes = calc::print::paper_letter;
    profile.default_paper = calc::print::paper_letter;
    std::size_t index{};
    require(manager.merge(profile, index) == CALC_OK && manager.make_default(index) == CALC_OK,
            "loopback printer is saved as the OS default");

    for (int mode : {0, 1, 2}) {
        const bool raster = mode != 0;
        const bool reject = mode == 2;
        if (raster) {
            profile.languages=calc::print::language_bit(calc::print::Language::pwg_raster);
            require(profile.set_ipp_endpoint(ntohs(address.sin_port),"/printers/test"),"set alternate IPP queue");
            profile.pwg_dpi=300;
            require(manager.merge(profile,index)==CALC_OK,"refresh default to raster");
        }
        std::vector<std::uint8_t> received;
        std::thread server([&]() {
            const SOCKET peer = accept(listener, nullptr, nullptr);
            std::array<std::uint8_t, 2048U> buffer{};
            size_t expected_size{};
            while (peer != INVALID_SOCKET) {
                const int count = recv(peer, reinterpret_cast<char*>(buffer.data()),
                                       static_cast<int>(buffer.size()), 0);
                if (count <= 0) break;
                received.insert(received.end(), buffer.begin(),
                                buffer.begin() + static_cast<std::ptrdiff_t>(count));
                if (raster) {
                    const std::string_view wire(reinterpret_cast<const char*>(received.data()),received.size());
                    if (!expected_size) {
                        const auto body=wire.find("\r\n\r\n");
                        if (body==wire.npos) continue;
                        require(wire.starts_with("POST /printers/test HTTP/1.1\r\n"),"actual advertised queue used");
                        const auto length=wire.find("Content-Length: ");
                        require(length!=wire.npos,"job declares HTTP length");
                        expected_size=body+4+std::stoul(std::string(wire.substr(length+16)));
                    }
                    if (received.size()>=expected_size) {
                        require(received.size()==expected_size && wire.find("image/pwg-raster")!=wire.npos &&
                                wire.find("RaS2PwgRaster")!=wire.npos,"exact framed IPP and raster body");
                        const char headers[]="HTTP/1.1 200 OK\r\nContent-Type: application/ipp\r\nTransfer-Encoding: chunked\r\n\r\na\r\n";
                        send(peer,headers,sizeof(headers)-1,0);
                        const char ack[]{2,0,static_cast<char>(reject ? 4 : 0),0,0,0,0,1,1,3,'\r','\n','0','\r','\n','\r','\n'};
                        send(peer,ack,sizeof(ack),0);
                        break;
                    }
                }
            }
            if (peer != INVALID_SOCKET) closesocket(peer);
        });

        calc::print::Service service;
        require(service.begin(manager, backend.callbacks()) == CALC_OK,
                "resident print service binds the actual simulator backend");
        const CalcPrintRequest request{sizeof(CalcPrintRequest), 0U, {0U, 0U}};
        CalcPrintHandle document{};
        require(service.api()->begin_default(service.api()->context, &request, &document) == CALC_OK,
                "app begins a document without selecting a language or opening a socket");
        const CalcDocumentPage page{sizeof(CalcDocumentPage), 612U, 792U, 0U};
        require(service.api()->begin_page(service.api()->context, document, &page) == CALC_OK &&
                    service.api()->draw_text(service.api()->context, document, 36, 36,
                                              "PicoOS integrated print", 23U, 2U,
                                              CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                    service.api()->end_page(service.api()->context, document) == CALC_OK,
                "semantic page is rendered through the resident service");
        CalcPrintJobHandle job{};
        require(service.api()->submit(service.api()->context, document, &job) == CALC_OK,
                "resident service stages and submits the job");
        CalcPrintJobStatus status{sizeof(CalcPrintJobStatus)};
        for (std::size_t attempt = 0U; attempt < 10'000U; ++attempt) {
            require(service.api()->status(service.api()->context, job, &status) == CALC_OK,
                    "resident job status remains queryable");
            if (status.state == CALC_PRINT_JOB_COMPLETED ||
                status.state == CALC_PRINT_JOB_FAILED) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (reject) {
            require(status.state == CALC_PRINT_JOB_FAILED && status.result != CALC_OK,
                    "printer rejection reaches the app after the HTTP upload");
        } else {
            require(status.state == CALC_PRINT_JOB_COMPLETED && status.result == CALC_OK &&
                    status.bytes_sent == status.bytes_total, "job completes with exact progress");
        }
        require(service.api()->release_job(service.api()->context, job) == CALC_OK,
                "integrated terminal job releases");
        server.join();
        if (!raster) require(received.size() == status.bytes_total && received.size() > 5U &&
                    received[0] == '%' && received[1] == 'P' && received[2] == 'D' &&
                    received[3] == 'F',
                "actual loopback endpoint receives the complete auto-selected PDF");
        require(!std::filesystem::exists(root / "active-print-job.tmp"),
                "OS staging file is removed after completion");

    }
    closesocket(listener);
    backend.reset();
    std::filesystem::remove_all(root, error);
    std::cout << "host resident print service tests passed\n";
    return 0;
}
