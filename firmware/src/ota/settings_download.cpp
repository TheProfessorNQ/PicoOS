#include "ota/github.hpp"
#include <ota/controller_release.hpp>
#include "ota/settings_download.hpp"
namespace {
using namespace picoos::ota;
using picoos::releases::Session;
constexpr char part[] = "update.tmp", ready[] = "ready.pup";

struct DownloadProgress {
    const CalcApi& api;
    unsigned previous{101};
    void update(size_t saved, size_t total) {
        const unsigned percent = static_cast<unsigned>(100ull * saved / total);
        if (previous == percent) return;
        previous = percent;
        char label[24];
        std::snprintf(label, sizeof(label), "%u%%", percent);
        calc::sdk::Canvas screen(api.display);
        screen.rectangle(10, 104, 200, 12, 0);
        screen.text(10, 104, percent == 100 ? "Verifying download..." : label, 0xffffff);
        screen.present();
    }
};
const char *fetch(const CalcApi &api, Header &candidate, Image &image, bool download, bool preview,
                  bool &exit_requested) {
    Session connection(api);
    if (!download) {
        size_t pos = 0;
        const auto error =
            connection.get(preview ? "firmware/preview.info" : "firmware/stable.info", candidate.size(), [&](auto bytes) {
                std::copy(bytes.begin(), bytes.end(), candidate.begin() + pos);
                pos += bytes.size();
                return true;
            });
        exit_requested = connection.cancelled;
        if (error)
            return error;
        return authenticate(candidate, image) ? nullptr : "RELEASE SIGNATURE INVALID";
    }
    char path[48];
    std::snprintf(path, sizeof(path), "images/%lu.pup", (unsigned long)image.sequence);
    const auto *files = api.files;
    CalcFileHandle file{};
    if (files->open(files->context, part, sizeof(part) - 1,
                    CALC_FILE_OPEN_CREATE | CALC_FILE_OPEN_WRITE | CALC_FILE_OPEN_TRUNCATE,
                    &file) != CALC_OK)
        return "CANNOT CREATE SD FILE";
    calc::capp::Sha256 hash, app_hash;
    size_t pos = 0;
    DownloadProgress progress{api};
    const auto error =
        connection.get(path, candidate.size() + image.bytes + image.app_bytes, [&](auto bytes) {
            const size_t prefix =
                pos < candidate.size() ? std::min(candidate.size() - pos, bytes.size()) : 0;
            if (prefix && std::memcmp(bytes.data(), candidate.data() + pos, prefix))
                return false;
            const auto payload = bytes.subspan(prefix);
            const size_t os_end = candidate.size() + image.bytes;
            const size_t fw =
                pos + prefix < os_end ? std::min(os_end - pos - prefix, payload.size()) : 0;
            hash.update(payload.first(fw));
            app_hash.update(payload.subspan(fw));
            pos += bytes.size();
            size_t done = 0;
            if (files->write(files->context, file, bytes.data(), bytes.size(), &done) != CALC_OK ||
                done != bytes.size()) return false;
            progress.update(pos, candidate.size() + image.bytes + image.app_bytes);
            return true;
        });
    exit_requested = connection.cancelled;
    bool complete = !error && hash.finish() == image.digest && app_hash.finish() == image.app_digest &&
                    files->flush(files->context, file) == CALC_OK;
    if (files->close(files->context, file) != CALC_OK)
        complete = false;
    if (!complete) {
        files->remove(files->context, part, sizeof(part) - 1);
        return error ? error : "IMAGE VERIFICATION FAILED";
    }
    auto removed = files->remove(files->context, ready, sizeof(ready) - 1);
    if (removed != CALC_OK && removed != CALC_ERROR_NOT_FOUND)
        return "SD REPLACE FAILED";
    return files->rename(files->context, part, sizeof(part) - 1, ready, sizeof(ready) - 1) == CALC_OK
               ? nullptr
               : "SD RENAME FAILED";
}
const char* fetch_controller(const CalcApi& api,controller::Descriptor& descriptor,bool download,
                             bool preview,bool& exit_requested){
    Session connection(api);
    if(!download){
        size_t at=0;
        auto error=connection.get(preview?"controllers/preview.info":"controllers/stable.info",descriptor.size(),[&](auto bytes){
            std::memcpy(descriptor.data()+at,bytes.data(),bytes.size());
            at+=bytes.size();return true;
        });
        exit_requested=connection.cancelled;
        return error?error:controller::valid(descriptor)?nullptr:"CONTROLLER SIGNATURE INVALID";
    }
    if(!controller::valid(descriptor))return "CONTROLLER SIGNATURE INVALID";
    char path[64]{};
    std::snprintf(path,sizeof(path),"controllers/%08lX/controller-update.pcu",
                  static_cast<unsigned long>(le32(descriptor.data()+8)));
    constexpr char tmp[]="controller.tmp", done[]="ready.ctl";
    const auto& files=*api.files;CalcFileHandle file{};
    if(files.open(files.context,tmp,sizeof(tmp)-1,CALC_FILE_OPEN_CREATE|CALC_FILE_OPEN_WRITE|CALC_FILE_OPEN_TRUNCATE,&file)!=CALC_OK)return "CANNOT CREATE SD FILE";
    auto write=[&](auto bytes){size_t n{};return files.write(files.context,file,bytes.data(),bytes.size(),&n)==CALC_OK && n==bytes.size();};
    calc::capp::Sha256 hash;std::array<uint8_t,40> pcu{};
    size_t pos=0;
    DownloadProgress progress{api};
    const char* error="SD WRITE FAILED";
    if(write(std::span(descriptor)))error=connection.get(path,le32(descriptor.data()+12),[&](auto bytes){
        if(pos<pcu.size())std::memcpy(pcu.data()+pos,bytes.data(),std::min(bytes.size(),pcu.size()-pos));
        if (!write(bytes)) return false;
        pos+=bytes.size();hash.update(bytes);
        progress.update(pos,le32(descriptor.data()+12));
        return true;
    });
    exit_requested=connection.cancelled;
    bool ok=!error && controller::matches_package(descriptor,pcu.data()) &&
        !std::memcmp(hash.finish().data(),descriptor.data()+16,32) && files.flush(files.context,file)==CALC_OK;
    if(files.close(files.context,file)!=CALC_OK)ok=false;
    if(!ok){files.remove(files.context,tmp,sizeof(tmp)-1);return error?error:"CONTROLLER PACKAGE INVALID";}
    const auto removed=files.remove(files.context,done,sizeof(done)-1);
    if(removed!=CALC_OK && removed!=CALC_ERROR_NOT_FOUND)return "SD REPLACE FAILED";
    return files.rename(files.context,tmp,sizeof(tmp)-1,done,sizeof(done)-1)==CALC_OK?nullptr:"SD RENAME FAILED";
}
} // namespace

CalcResult picoos::ota::download_from_settings(const CalcApi& api, bool controller_target, bool preview, uint32_t installed) {
    calc::sdk::Canvas screen(api.display);
    screen.clear(0);
    screen.text(10, 10, controller_target ? "Controller Update" : "PicoOS Update", CALC_COLOR_RGB(243,150,44), 2);
    screen.text(10, 42, preview ? "Preview channel" : "Stable channel", 0xaaaaaa);
    screen.text(10, 280, "Enter: continue    Esc: back", 0xaaaaaa);
    const auto status = [&](const char* label) {
        screen.rectangle(8, 65, 304, 24, 0);
        screen.text(10, 70, label, 0xffffff);
        screen.present();
    };
    Header header{};
    Image image{};
    controller::Descriptor descriptor{};
    bool download = false;
    for (;;) {
        status(download ? "Downloading and verifying..." : "Checking GitHub...");
        bool exit_requested = false;
        const char* error = controller_target
            ? fetch_controller(api, descriptor, download, preview, exit_requested)
            : fetch(api, header, image, download, preview, exit_requested);
        if (exit_requested) return CALC_ERROR_CANCELLED;
        if (!error && download) return CALC_OK;
        char offer[56];
        if (error) {
            screen.rectangle(10, 104, 200, 12, 0);
            status(error);
            download = false;
        } else {
            const auto available = controller_target ? le32(descriptor.data()+8) : image.sequence;
            if (available <= installed) return CALC_ERROR_ALREADY_EXISTS;
            if (controller_target)
                std::snprintf(offer, sizeof(offer), "Controller %08lX. Enter to download.", (unsigned long)le32(descriptor.data()+8));
            else
                std::snprintf(offer, sizeof(offer), "Release %lu. Enter to download.", (unsigned long)image.sequence);
            status(offer);
            download = true;
        }
        for (;;) {
            CalcInputEvent event{};
            event.struct_size = sizeof(event);
            const auto r = api.input->poll_event(api.input->context, &event);
            if (r == CALC_ERROR_EXIT_REQUESTED) return CALC_ERROR_CANCELLED;
            if (r == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN) {
                if (event.key == CALC_KEY_BACK) return CALC_ERROR_CANCELLED;
                if (event.key == CALC_KEY_CONFIRM) break;
            }
            api.core->sleep_milliseconds(api.core->context, 15);
        }
    }
}
