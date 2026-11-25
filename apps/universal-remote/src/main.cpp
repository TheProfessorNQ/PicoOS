#include "remote_model.hpp"

#include <calc/cpp.hpp>
#include <calc/files.hpp>
#include <calc/ui.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace {

using picoos::remote::Device;
using picoos::remote::Signal;
using picoos::remote::Store;

constexpr std::string_view store_path = "devices.irem";
constexpr CalcColor background = CALC_COLOR_RGB(8, 12, 22);
constexpr CalcColor white = 0x00ffffffU;
constexpr CalcColor orange = CALC_COLOR_RGB(255, 112, 8);
constexpr CalcColor green = CALC_COLOR_RGB(70, 210, 120);
constexpr CalcColor red = CALC_COLOR_RGB(235, 80, 80);
volatile std::uint32_t initialized_marker = 0x4952524dU;

bool terminal(const std::uint32_t state) {
    return state == CALC_INFRARED_JOB_COMPLETED || state == CALC_INFRARED_JOB_FAILED ||
           state == CALC_INFRARED_JOB_CANCELLED || state == CALC_INFRARED_JOB_TIMED_OUT;
}

CalcResult wait_for_job(const CalcApi* api, const calc::sdk::Infrared& infrared,
                        const CalcInfraredHandle handle, CalcInfraredStatus& status) {
    for (std::size_t poll = 0U; poll < 2'048U; ++poll) {
        const CalcResult result = infrared.status(handle, status);
        if (result != CALC_OK) return result;
        if (terminal(status.state)) return status.result;
        api->core->sleep_milliseconds(api->core->context, 1U);
    }
    static_cast<void>(infrared.cancel(handle));
    return CALC_ERROR_TIMEOUT;
}

CalcResult capture_once(const CalcApi* api, const calc::sdk::Infrared& infrared,
                        Signal& signal) {
    const CalcInfraredCaptureRequest request{
        sizeof(CalcInfraredCaptureRequest), 0U, 2'000U, 20'000U,
        static_cast<std::uint32_t>(signal.durations.size()), 0U};
    CalcInfraredHandle handle{};
    CalcResult result = infrared.capture(request, handle);
    if (result != CALC_OK) return result;
    CalcInfraredStatus status{};
    result = wait_for_job(api, infrared, handle, status);
    if (result == CALC_OK) {
        std::size_t count{};
        result = infrared.read_capture(handle, signal.durations, count);
        signal.protocol = picoos::remote::Protocol::raw;
        signal.carrier_hz = status.carrier_hz;
        signal.duty_per_mille = 333U;
        signal.duration_count = count;
        if ((status.flags & (CALC_INFRARED_STATUS_OVERFLOW |
                             CALC_INFRARED_STATUS_TRUNCATED |
                             CALC_INFRARED_STATUS_UNSTABLE |
                             CALC_INFRARED_STATUS_CARRIER_UNKNOWN)) != 0U ||
            !picoos::remote::valid_signal(signal)) {
            result = CALC_ERROR_IO;
        }
    }
    const CalcResult release_result = infrared.release(handle);
    return result == CALC_OK ? release_result : result;
}

CalcResult learn_power(const CalcApi* api, const calc::sdk::Infrared& infrared,
                       Signal& signal) {
    if (!infrared.valid()) return CALC_ERROR_UNSUPPORTED;
    Signal first{};
    Signal second{};
    CalcResult result = capture_once(api, infrared, first);
    if (result != CALC_OK) return result;
    result = capture_once(api, infrared, second);
    if (result != CALC_OK) return result;
    return picoos::remote::normalize_pair(first, second, signal)
               ? static_cast<CalcResult>(CALC_OK)
               : static_cast<CalcResult>(CALC_ERROR_IO);
}

CalcResult transmit(const CalcApi* api, const calc::sdk::Infrared& infrared,
                    const Signal& signal) {
    if (!infrared.valid()) return CALC_ERROR_UNSUPPORTED;
    if (!picoos::remote::valid_signal(signal)) return CALC_ERROR_INVALID_ARGUMENT;
    const CalcInfraredTransmitRequest request{
        sizeof(CalcInfraredTransmitRequest), 0U, signal.carrier_hz,
        signal.duty_per_mille, signal.durations.data(), signal.duration_count,
        nullptr, 0U, 0U, 0U};
    CalcInfraredHandle handle{};
    CalcResult result = infrared.transmit(request, handle);
    if (result != CALC_OK) return result;
    CalcInfraredStatus status{};
    result = wait_for_job(api, infrared, handle, status);
    const CalcResult release_result = infrared.release(handle);
    return result == CALC_OK ? release_result : result;
}

CalcResult save_store(const calc::sdk::Files& files, const Store& store) {
    std::array<std::uint8_t, picoos::remote::encoded_capacity> bytes{};
    std::size_t size{};
    if (!picoos::remote::encode_store(store, bytes, size)) return CALC_ERROR_INVALID_ARGUMENT;
    return files.replace(store_path, std::span<const std::uint8_t>(bytes.data(), size));
}

CalcResult load_store(const calc::sdk::Files& files, Store& store) {
    std::array<std::uint8_t, picoos::remote::encoded_capacity> bytes{};
    std::size_t size{};
    const CalcResult result = files.read_all(store_path, bytes, size);
    if (result != CALC_OK) return result;
    return picoos::remote::decode_store(
               std::span<const std::uint8_t>(bytes.data(), size), store)
               ? static_cast<CalcResult>(CALC_OK)
               : static_cast<CalcResult>(CALC_ERROR_IO);
}

CalcResult automated_test(const CalcApi* api, const calc::sdk::Files& files,
                          const calc::sdk::Infrared& infrared) {
    if (!infrared.valid()) return CALC_ERROR_UNSUPPORTED;
    Store store{};
    Device* device = store.add("Living Room TV");
    if (device == nullptr) return CALC_ERROR_OUT_OF_MEMORY;
    CalcResult result = learn_power(api, infrared, device->power);
    if (result != CALC_OK) return result;
    result = save_store(files, store);
    if (result != CALC_OK) return result;
    Store reloaded{};
    result = load_store(files, reloaded);
    if (result != CALC_OK || reloaded.count != 1U) return CALC_ERROR_IO;
    result = transmit(api, infrared, reloaded.devices[0].power);
    if (result != CALC_OK) return result;
    calc::sdk::Canvas canvas(api->display);
    if ((result = canvas.clear(background)) != CALC_OK ||
        (result = canvas.text(22, 58, "UNIVERSAL REMOTE", orange, 2U)) != CALC_OK ||
        (result = canvas.text(22, 118, "LEARN + REPLAY", white, 2U)) != CALC_OK ||
        (result = canvas.text(22, 178, "SAVE VERIFIED", white, 2U)) != CALC_OK ||
        (result = canvas.text(22, 238, "PASS", green, 2U)) != CALC_OK) return result;
    return canvas.present();
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    constexpr CalcCapability required = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                        CALC_CAPABILITY_INPUT | CALC_CAPABILITY_FILES;
    if (!calc::sdk::compatible(api, required, 16U) || launch == nullptr ||
        api->core == nullptr || api->display == nullptr || api->input == nullptr ||
        api->files == nullptr) {
        return CALC_ERROR_INCOMPATIBLE_ABI;
    }
    if (initialized_marker != 0x4952524dU) return CALC_ERROR_IO;
    initialized_marker = initialized_marker + 1U;
    calc::sdk::Files files(api->files);
    calc::sdk::Infrared infrared(api);
    if ((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) {
        return automated_test(api, files, infrared);
    }

    Store store{};
    CalcResult result = load_store(files, store);
    if (result == CALC_ERROR_NOT_FOUND) {
        Device* device = store.add("Living Room TV");
        if (device == nullptr || !picoos::remote::encode_nec(0x00U, 0x10U, device->power)) {
            return CALC_ERROR_IO;
        }
        result = save_store(files, store);
    }
    if (result != CALC_OK || store.count == 0U) return result;

    std::size_t selected{};
    calc::sdk::Canvas canvas(api->display);
    calc::ui::Label title(100U, {12, 8, 296U, 20U}, "UNIVERSAL REMOTE");
    calc::ui::TextBox<picoos::remote::maximum_name_bytes> name(
        1U, {12, 36, 296U, 28U}, "DEVICE NAME");
    calc::ui::Button learn(2U, {12, 76, 142U, 28U}, "LEARN POWER");
    calc::ui::Button test(3U, {166, 76, 142U, 28U}, "TEST POWER");
    calc::ui::Button add(4U, {12, 116, 142U, 28U}, "NEW DEVICE");
    calc::ui::Button save(5U, {166, 116, 142U, 28U}, "SAVE");
    calc::ui::Button previous(6U, {12, 156, 142U, 28U}, "PREVIOUS");
    calc::ui::Button next(7U, {166, 156, 142U, 28U}, "NEXT");
    calc::ui::Button exit(8U, {89, 196, 142U, 28U}, "EXIT");
    calc::ui::Form<9U> form;
    form.add(title); form.add(name); form.add(learn); form.add(test); form.add(add);
    form.add(save); form.add(previous); form.add(next); form.add(exit);
    static_cast<void>(name.assign(store.devices[selected].name_view()));
    std::string_view status = infrared.valid() ? "IR ACCESSORY READY"
                                               : "IR ACCESSORY UNAVAILABLE";
    CalcColor status_color = infrared.valid() ? green : red;

    const auto redraw = [&]() -> CalcResult {
        CalcResult draw_result = canvas.clear(background);
        if (draw_result == CALC_OK) draw_result = form.draw(canvas);
        if (draw_result == CALC_OK) draw_result = canvas.text(12, 242, status, status_color);
        if (draw_result == CALC_OK) {
            draw_result = canvas.text(12, 266, "Enter edits/activates  F10 exits", white);
        }
        if (draw_result == CALC_OK) draw_result = canvas.present();
        return draw_result;
    };
    if ((result = redraw()) != CALC_OK) return result;

    for (;;) {
        CalcInputEvent event{};
        event.struct_size = sizeof(event);
        result = api->input->poll_event(api->input->context, &event);
        if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
        if (result == CALC_ERROR_WOULD_BLOCK) {
            api->core->sleep_milliseconds(api->core->context, 5U);
            continue;
        }
        if (result != CALC_OK) return result;
        if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
            event.key == CALC_KEY_FUNCTION_10) return CALC_OK;
        const calc::ui::EventResult action = form.handle(event);
        if (action.action == calc::ui::Action::cancelled) return CALC_OK;
        if (action.action == calc::ui::Action::activated) {
            Device& device = store.devices[selected];
            if (action.control_id == 1U) {
                const bool renamed = device.set_name(name.text());
                status = renamed ? "NAME UPDATED" : "NAME REQUIRED";
                status_color = renamed ? green : red;
            } else if (action.control_id == 2U) {
                result = learn_power(api, infrared, device.power);
                status = result == CALC_OK ? "POWER LEARNED TWICE" :
                    result == CALC_ERROR_UNSUPPORTED ? "IR ACCESSORY UNAVAILABLE" :
                    "LEARN FAILED - RETRY";
                status_color = result == CALC_OK ? green : red;
            } else if (action.control_id == 3U) {
                result = transmit(api, infrared, device.power);
                status = result == CALC_OK ? "POWER SENT" :
                    result == CALC_ERROR_UNSUPPORTED ? "IR ACCESSORY UNAVAILABLE" :
                    "TRANSMIT FAILED";
                status_color = result == CALC_OK ? green : red;
            } else if (action.control_id == 4U) {
                Device* created = store.add("New Device");
                if (created != nullptr) {
                    static_cast<void>(picoos::remote::encode_nec(0x00U, 0x10U,
                                                                 created->power));
                    selected = store.count - 1U;
                    static_cast<void>(name.assign(created->name_view()));
                    status = "NEW DEVICE ADDED";
                    status_color = green;
                } else {
                    status = "DEVICE LIMIT REACHED";
                    status_color = red;
                }
            } else if (action.control_id == 5U) {
                static_cast<void>(device.set_name(name.text()));
                result = save_store(files, store);
                status = result == CALC_OK ? "DEVICES SAVED" : "SAVE FAILED";
                status_color = result == CALC_OK ? green : red;
            } else if (action.control_id == 6U || action.control_id == 7U) {
                selected = action.control_id == 6U
                    ? (selected == 0U ? store.count - 1U : selected - 1U)
                    : (selected + 1U) % store.count;
                static_cast<void>(name.assign(store.devices[selected].name_view()));
                status = store.devices[selected].name_view();
                status_color = white;
            } else if (action.control_id == 8U) {
                return CALC_OK;
            }
        }
        if (action.action != calc::ui::Action::ignored &&
            (result = redraw()) != CALC_OK) return result;
    }
}
