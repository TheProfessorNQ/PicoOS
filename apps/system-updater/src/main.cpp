#include "../../common/releases/github.hpp"
#include <ota/controller_release.hpp>
namespace {
using namespace picoos::ota;
using picoos::releases::Session;
constexpr char part[] = "update.tmp", ready[] = "ready.pup";
volatile unsigned initialized_anchor = 0x50555031;
const char *fetch(const CalcApi &api, Header &candidate, Image &image, bool download, bool preview,
                  bool &exit_requested) {
    Session connection(api);
    if (!download) {
        size_t pos = 0;
        const auto error =
            connection.get(preview ? "preview.info" : "stable.info", candidate.size(), [&](auto bytes) {
                std::copy(bytes.begin(), bytes.end(), candidate.begin() + pos);
                pos += bytes.size();
                return true;
            });
        exit_requested = connection.exit_requested;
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
    unsigned last_percent = 101;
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
            unsigned percent = 100ull * pos / (candidate.size() + image.bytes + image.app_bytes);
            if (percent != last_percent) {
                char label[8];
                std::snprintf(label, sizeof(label), "%u%%", percent);
                calc::sdk::Canvas screen(api.display);
                screen.rectangle(10, 104, 42, 10, 0);
                screen.text(10, 104, label, 0xffffff);
                screen.present();
                last_percent = percent;
            }
            return files->write(files->context, file, bytes.data(), bytes.size(), &done) == CALC_OK &&
                   done == bytes.size();
        });
    exit_requested = connection.exit_requested;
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
        exit_requested=connection.exit_requested;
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
    const char* error="SD WRITE FAILED";
    if(write(std::span(descriptor)))error=connection.get(path,le32(descriptor.data()+12),[&](auto bytes){
        if(pos<pcu.size())std::memcpy(pcu.data()+pos,bytes.data(),std::min(bytes.size(),pcu.size()-pos));
        pos+=bytes.size();hash.update(bytes);return write(bytes);
    });
    exit_requested=connection.exit_requested;
    bool ok=!error && controller::matches_package(descriptor,pcu.data()) &&
        !std::memcmp(hash.finish().data(),descriptor.data()+16,32) && files.flush(files.context,file)==CALC_OK;
    if(files.close(files.context,file)!=CALC_OK)ok=false;
    if(!ok){files.remove(files.context,tmp,sizeof(tmp)-1);return error?error:"CONTROLLER PACKAGE INVALID";}
    const auto removed=files.remove(files.context,done,sizeof(done)-1);
    if(removed!=CALC_OK && removed!=CALC_ERROR_NOT_FOUND)return "SD REPLACE FAILED";
    return files.rename(files.context,tmp,sizeof(tmp)-1,done,sizeof(done)-1)==CALC_OK?nullptr:"SD RENAME FAILED";
}
} // namespace
extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi *api, const CalcLaunchInfo *) {
    if (!calc::sdk::compatible(api,
                               CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY | CALC_CAPABILITY_INPUT |
                                   CALC_CAPABILITY_TCP_STREAM | CALC_CAPABILITY_FILES |
                                   CALC_CAPABILITY_SECURE_RANDOM,
                               28) ||
        !api->tcp_stream || !api->tcp_stream->open_hostname || !api->input || !api->display ||
        !initialized_anchor)
        return CALC_ERROR_INCOMPATIBLE_ABI;
    calc::sdk::Canvas screen(api->display);
    screen.clear(0);
    screen.text(10, 10, "System Updater", CALC_COLOR_RGB(243, 150, 44), 2);
    const auto status = [&](const char *text) {
        screen.rectangle(8, 65, 304, 24, 0);
        screen.text(10, 70, text, 0xffffff);
        screen.present();
    };
    screen.text(10, 240, "F3: switch PicoOS / controller", 0xaaaaaa);
    screen.text(10, 260, "F2: change channel", 0xaaaaaa);
    screen.text(10, 280, "Enter: continue    Esc: back", 0xaaaaaa);
    status("Stable channel. Enter to check.");
    Header header{};
    Image image{};
    controller::Descriptor descriptor{};
    bool controller_mode=false;
    bool checked = false, preview = false, exit_requested = false;
    for (;;) {
        CalcInputEvent e{};
        e.struct_size = sizeof(e);
        const auto result = api->input->poll_event(api->input->context, &e);
        if (result == CALC_ERROR_EXIT_REQUESTED)
            return CALC_OK;
        if (result == CALC_OK && e.type == CALC_INPUT_EVENT_KEY_DOWN) {
            if (e.key == CALC_KEY_BACK)
                return CALC_OK;
            if (e.key == CALC_KEY_FUNCTION_3 || e.key == CALC_KEY_FUNCTION_2) {
                if(e.key==CALC_KEY_FUNCTION_3)controller_mode=!controller_mode;
                else
                    preview = !preview;
                checked = false;
                screen.rectangle(10, 104, 42, 10, 0);
                status(controller_mode ? (preview ? "Controller preview. Enter to check." : "Controller stable. Enter to check.") :
                       (preview ? "PicoOS preview. Enter to check." : "PicoOS stable. Enter to check."));
            }
            if (e.key == CALC_KEY_CONFIRM) {
                status(checked ? "Downloading and verifying..." : "Checking GitHub...");
                const auto error = controller_mode ? fetch_controller(*api,descriptor,checked,preview,exit_requested) : fetch(*api, header, image, checked, preview, exit_requested);
                if (exit_requested)
                    return CALC_OK;
                if (error) {
                    status(error);
                    checked = false;
                } else if (!checked) {
                    char text[48];
                    if(controller_mode)std::snprintf(text,sizeof(text),"Controller %08lX. Enter to download.",static_cast<unsigned long>(le32(descriptor.data()+8)));
                    else std::snprintf(text, sizeof(text), "Release %lu. Enter to download.",
                                  (unsigned long)image.sequence);
                    status(text);
                    checked = true;
                } else {
                    status(controller_mode ? "Select Controller in Update Status." : "Ready. Open Settings > Update Status.");
                    checked = false;
                }
            }
        }
        api->core->sleep_milliseconds(api->core->context, 15);
    }
}
