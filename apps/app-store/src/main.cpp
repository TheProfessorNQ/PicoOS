#include "../../common/releases/github.hpp"
#include "catalog.hpp"
namespace {
using namespace app_store;
using picoos::releases::Session;
using State = Catalog::State;
constexpr auto orange = CALC_COLOR_RGB(255, 136, 36), white = CALC_COLOR_RGB(240, 244, 255);
constexpr auto muted = CALC_COLOR_RGB(158, 177, 195), blue = CALC_COLOR_RGB(21, 67, 111);
constexpr unsigned rows = 8;
constexpr char temp[] = "store.tmp";
Catalog catalog;
volatile unsigned store_anchor = 0x53544f52;
struct Store {
    const CalcApi &api;
    const CalcStoreFiles &service;
    calc::sdk::Canvas screen;
    std::array<unsigned char, maximum_apps> visible{};
    unsigned total{}, focus{}, filter{};
    bool detail{}, quit{};
    void status(const char *message) {
        screen.rectangle(0, 250, 320, 33, 0);
        screen.text(8, 257, message, orange);
        screen.present();
    }
    static const char *label(State state) {
        switch (state) {
        case State::available:
            return "New";
        case State::update:
            return "Update";
        case State::current:
            return "Installed";
        case State::newer:
            return "Newer local";
        default:
            return "Local version?";
        }
    }
    void select_filter() {
        total = focus = 0;
        for (unsigned i = 0; i < catalog.count; ++i) {
            auto s = catalog.state(i);
            if (!filter || (filter == 1 && s == State::update) || (filter == 2 && s == State::available))
                visible[total++] = static_cast<unsigned char>(i);
        }
    }
    void row(unsigned slot) {
        const auto index = focus / rows * rows + slot;
        const unsigned y = 52 + slot * 23;
        auto bg = index < total && index == focus ? blue : 0u;
        screen.rectangle(4, y, 312, 22, bg);
        if (index >= total)
            return;
        const auto i = visible[index];
        screen.text(8, y + 6, catalog.get(i).name(), white);
        screen.text(222, y + 6, label(catalog.state(i)), muted);
    }
    void list() {
        detail = false;
        screen.clear(0);
        screen.text(8, 7, "App Store", orange, 2);
        char line[48];
        std::snprintf(line, sizeof(line), "%s   %u apps",
                      filter == 1   ? "Updates"
                      : filter == 2 ? "New"
                                    : "All apps",
                      total);
        screen.text(8, 34, line, muted);
        for (unsigned i = 0; i < rows; ++i)
            row(i);
        screen.text(8, 297, "F1 Refresh   F2 Filter   Enter Details", muted);
        screen.present();
    }
    void show() {
        const auto i = visible[focus];
        auto r = catalog.get(i);
        detail = true;
        screen.clear(0);
        screen.text(8, 9, r.name(), orange, strlen(r.name()) <= 24 ? 2 : 1);
        char text[64];
        std::snprintf(text, sizeof(text), "Available   %s", r.version());
        screen.text(8, 63, text, white);
        std::snprintf(text, sizeof(text), "Installed   %s",
                      catalog.installed[i].installed[0] ? catalog.installed[i].installed : "None");
        screen.text(8, 88, text, white);
        std::snprintf(text, sizeof(text), "%lu KiB   %s", (unsigned long)((r.size() + 1023) / 1024),
                      r.diagnostic() ? "Diagnostic" : "Application");
        screen.text(8, 114, text, muted);
        auto state = catalog.state(i);
        screen.text(8, 296,
                    state == State::available ? "Enter Install    Esc Back"
                    : state == State::update  ? "Enter Update    Esc Back"
                                              : "Esc Back",
                    white);
        screen.present();
    }
    const char *refresh() {
        std::array<uint8_t, 44> ref{};
        size_t n = 0;
        {
            Session s(api);
            const auto error = s.get("store/catalog.ref", ref.size(), [&](auto data) {
                memcpy(ref.data() + n, data.data(), data.size());
                n += data.size();
                return true;
            });
            quit = s.exit_requested;
            if (error)
                return s.cancelled ? "Cancelled" : error;
        }
        const auto size = picoos::ota::le32(ref.data() + 8);
        if (memcmp(ref.data(), "PCASREF1", 8) || size < 12 || size > catalog.bytes.size())
            return "Unsupported catalog";
        char hash[65], path[100];
        hex(Bytes(ref).subspan(12), hash);
        std::snprintf(path, sizeof(path), "store/catalogs/%s.bin", hash);
        n = 0;
        Session s(api);
        const auto error = s.get(path, size, [&](auto data) {
            memcpy(catalog.bytes.data() + n, data.data(), data.size());
            n += data.size();
            return true;
        });
        quit = s.exit_requested;
        if (error)
            return s.cancelled ? "Cancelled" : error;
        if (memcmp(calc::capp::sha256(Bytes(catalog.bytes).first(n)).data(), ref.data() + 12, 32) ||
            !catalog.decode(n))
            return "Catalog verification failed";
        status("Checking installed apps...");
        if (service.inventory(api.files->context, catalog.installed.data(), catalog.count) != CALC_OK)
            return "Cannot read installed apps";
        return nullptr;
    }
    void reload() {
        status("Loading app catalog...");
        const auto error = refresh();
        if (error)
            catalog.count = 0;
        select_filter();
        list();
        if (error)
            status(error);
    }
    const char *install(unsigned i) {
        auto r = catalog.get(i);
        if (!catalog.authentic(i))
            return "Publisher signature invalid";
        const auto &files = *api.files;
        CalcFileHandle file{};
        if (files.open(files.context, temp, sizeof(temp) - 1,
                       CALC_FILE_OPEN_WRITE | CALC_FILE_OPEN_CREATE | CALC_FILE_OPEN_TRUNCATE,
                       &file) != CALC_OK)
            return "Cannot stage download";
        char hash[65], path[100];
        hex(r.digest(), hash);
        std::snprintf(path, sizeof(path), "store/packages/%s.capp", hash);
        calc::capp::Sha256 digest;
        uint32_t done = 0;
        unsigned last = 101;
        bool cancelled = false;
        const char *error{};
        {
            Session s(api);
            error = s.get(path, r.size(), [&](auto data) {
                size_t wrote{};
                if (files.write(files.context, file, data.data(), data.size(), &wrote) != CALC_OK ||
                    wrote != data.size())
                    return false;
                digest.update(data);
                done += wrote;
                unsigned pct = 100ull * done / r.size();
                if (pct != last) {
                    char value[40];
                    std::snprintf(value, sizeof(value), "Downloading  %u%%", pct);
                    status(value);
                    last = pct;
                }
                return true;
            });
            quit = s.exit_requested;
            cancelled = s.cancelled;
        }
        bool ok = !error && !memcmp(digest.finish().data(), r.digest().data(), 32) &&
                  files.flush(files.context, file) == CALC_OK;
        if (files.close(files.context, file) != CALC_OK)
            ok = false;
        if (!ok) {
            files.remove(files.context, temp, sizeof(temp) - 1);
            return cancelled ? "Cancelled" : error ? error : "Package verification failed";
        }
        status("Checking and installing...");
        auto rc = service.install(files.context, r.id(), r.version(), r.size(), r.digest().data(),
                                  r.diagnostic());
        files.remove(files.context, temp, sizeof(temp) - 1);
        if (rc != CALC_OK)
            return rc == CALC_ERROR_INCOMPATIBLE_ABI ? "Package incompatible with this OS"
                   : rc == CALC_ERROR_ALREADY_EXISTS ? "Installed version or path changed"
                                                     : "Install failed; check SD and app IDs";
        strcpy(catalog.installed[i].installed, r.version());
        show();
        return "Installed";
    }
    void run() {
        list();
        reload();
        while (!quit) {
            CalcInputEvent e{};
            e.struct_size = sizeof(e);
            auto rc = api.input->poll_event(api.input->context, &e);
            if (rc == CALC_ERROR_EXIT_REQUESTED)
                break;
            if (rc != CALC_OK || e.type != CALC_INPUT_EVENT_KEY_DOWN) {
                api.core->sleep_milliseconds(api.core->context, 15);
                continue;
            }
            if (e.key == CALC_KEY_BACK) {
                if (!detail)
                    break;
                auto previous = focus;
                select_filter();
                if (total)
                    focus = std::min(previous, total - 1);
                list();
                continue;
            }
            if (detail) {
                auto i = visible[focus];
                auto state = catalog.state(i);
                if (e.key == CALC_KEY_CONFIRM && (state == State::available || state == State::update))
                    status(install(i));
            } else if (e.key == CALC_KEY_MENU)
                reload();
            else if (e.key == CALC_KEY_FUNCTION_2) {
                filter = (filter + 1) % 3;
                select_filter();
                list();
            } else if (e.key == CALC_KEY_CONFIRM && total)
                show();
            else if (total && (e.key == CALC_KEY_DOWN || e.key == CALC_KEY_UP)) {
                auto old = focus;
                if (e.key == CALC_KEY_DOWN && focus + 1 < total)
                    ++focus;
                if (e.key == CALC_KEY_UP && focus)
                    --focus;
                if (old == focus)
                    continue;
                if (old / rows != focus / rows)
                    for (unsigned j = 0; j < rows; ++j)
                        row(j);
                else {
                    row(old % rows);
                    row(focus % rows);
                }
                screen.present();
            }
        }
    }
};
} // namespace
extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi *api, const CalcLaunchInfo *) {
    if (!calc::sdk::compatible(api,
                               CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY | CALC_CAPABILITY_INPUT |
                                   CALC_CAPABILITY_FILES | CALC_CAPABILITY_TCP_STREAM |
                                   CALC_CAPABILITY_SECURE_RANDOM,
                               28) ||
        !store_anchor)
        return CALC_ERROR_INCOMPATIBLE_ABI;
    calc::sdk::Canvas screen(api->display);
    if (!api->files || api->files->struct_size < sizeof(CalcStoreFiles)) {
        screen.clear(0);
        screen.text(8, 10, "App Store", orange, 2);
        screen.text(8, 65, "Update PicoOS for App Store support.", white);
        screen.text(8, 298, "Esc Back", muted);
        screen.present();
        for (;;) {
            CalcInputEvent e{};
            e.struct_size = sizeof(e);
            auto rc = api->input->poll_event(api->input->context, &e);
            if (rc == CALC_ERROR_EXIT_REQUESTED ||
                (rc == CALC_OK && e.type == CALC_INPUT_EVENT_KEY_DOWN && e.key == CALC_KEY_BACK))
                return CALC_OK;
            api->core->sleep_milliseconds(api->core->context, 20);
        }
    }
    auto &files = *reinterpret_cast<const CalcStoreFiles *>(api->files);
    if (!files.inventory || !files.install)
        return CALC_ERROR_UNSUPPORTED;
    Store store{*api, files, screen};
    store.run();
    return CALC_OK;
}
