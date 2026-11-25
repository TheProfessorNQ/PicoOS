#include <calc/api.h>

#include <array>
#include <cstddef>
#include <string_view>

namespace {

volatile unsigned initialized_marker = 0x46494c45U;

CalcResult label(const CalcDisplayApi& display, int y, std::string_view value, CalcColor color) {
    return display.draw_text(display.context, 24, y, value.data(), value.size(), color, 2U);
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    constexpr std::size_t api_v0_2_size =
        offsetof(CalcApi, files) + sizeof(((CalcApi*)nullptr)->files);
    if (api == nullptr || api->struct_size < api_v0_2_size ||
        !calc_abi_is_compatible((CALC_ABI_VERSION_MAJOR << 16U) | 4U, api->abi_version) ||
        api->files == nullptr ||
        api->files->struct_size < sizeof(CalcFilesApi) || api->display == nullptr ||
        launch == nullptr) return CALC_ERROR_INCOMPATIBLE_ABI;
    if (initialized_marker != 0x46494c45U) return CALC_ERROR_IO;
    initialized_marker = initialized_marker + 1U;
    constexpr std::string_view path = "conformance/save.bin";
    constexpr std::array<unsigned char, 8> expected{'P', 'I', 'C', 'O', 'F', 'I', 'L', 'E'};
    const CalcFilesApi& files = *api->files;
    CalcResult result = files.make_directory(files.context, "conformance", 11U);
    if (result != CALC_OK && result != CALC_ERROR_ALREADY_EXISTS) return result;
    result = files.replace(files.context, path.data(), path.size(), expected.data(), expected.size());
    if (result != CALC_OK) return result;
    CalcFileInfo info{sizeof(CalcFileInfo), 0U, 0U};
    if (files.stat(files.context, path.data(), path.size(), &info) != CALC_OK ||
        info.size != expected.size()) return CALC_ERROR_IO;
    CalcFileHandle handle{};
    if (files.open(files.context, path.data(), path.size(), CALC_FILE_OPEN_READ, &handle) !=
        CALC_OK) return CALC_ERROR_IO;
    std::array<unsigned char, 8> actual{};
    std::size_t count{};
    result = files.read(files.context, handle, actual.data(), actual.size(), &count);
    const CalcResult close_result = files.close(files.context, handle);
    if (result != CALC_OK || close_result != CALC_OK || count != actual.size() ||
        actual != expected) return CALC_ERROR_IO;

    const CalcDisplayApi& display = *api->display;
    if ((result = display.clear(display.context, CALC_COLOR_RGB(8, 12, 22))) != CALC_OK ||
        (result = label(display, 80, "FILES", CALC_COLOR_RGB(16, 108, 255))) != CALC_OK ||
        (result = label(display, 125, "WRITE + SYNC + READ", 0x00ffffffU)) != CALC_OK ||
        (result = label(display, 170, "PASS", CALC_COLOR_RGB(70, 210, 120))) != CALC_OK) {
        return result;
    }
    return display.present(display.context);
}
