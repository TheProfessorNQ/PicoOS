#include <picoos/stm32/stock_extension.hpp>
#include <Arduino.h>
#include "conf_app.h"
#include "fifo.ino"

#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>

namespace {
using namespace picoos::stm32;
void require(bool value, const char* message) {
    if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
PicoOsStm32Frame request(StockExtension& stock, std::uint8_t command,
                        std::uint16_t transaction, std::uint8_t argument = 0U,
                        bool with_argument = false) {
    PicoOsStm32Frame frame{};
    frame.command = command; frame.transaction = transaction;
    frame.payload_size = with_argument ? 1U : 0U; frame.payload[0] = argument;
    std::array<std::uint8_t, 32> bytes{}; std::size_t size{};
    require(picoos_stm32_frame_encode(&frame, bytes.data(), bytes.size(), &size) == PICOOS_STM32_CODEC_OK, "encode");
    stock.receive(bytes.data(), size, 1000U);
    PicoOsStm32Frame result{};
    require(picoos_stm32_frame_decode(stock.response_data(), stock.response_size(), &result) == PICOOS_STM32_CODEC_OK, "valid response");
    return result;
}
}

int main() {
    using namespace picoos::stm32;
    battery::Gauge gauge;
    require(gauge.sample(false, true, 0, 0) == battery::absent, "USB with battery removed");
    require(gauge.sample(true, true, 1, 4100) == battery::unavailable, "near-full pack reporting 1%");
    require(gauge.sample(true, true, 1, 4100) == battery::unavailable, "persistent contradictory gauge");
    require(gauge.sample(true, true, 95, 0) == battery::settling, "first plausible estimate");
    require(gauge.sample(true, true, 95, 0) == (95 | 0x80), "confirmed estimate and charging");
    require(gauge.sample(true, false, 96, 0) == 96, "charge completion without charging flag");
    require(gauge.sample(true, false, 0, 3400) == battery::settling, "abrupt change needs confirmation");
    require(gauge.sample(true, false, 0, 3400) == 0, "confirmed empty is distinct from absent");
    require(gauge.sample(true, false, 0, 0) == battery::unavailable, "failed corroborating ADC read");
    require(gauge.sample(true, true, 255, 0) == battery::unavailable, "invalid gauge register");
    require(gauge.sample(true, false, 1, 3400) == battery::settling, "recovery after invalid gauge");
    require(gauge.sample(true, false, 1, 3400) == 1, "real low battery is reportable");
    const std::array<std::uint8_t, 3> off{0x8e, 6, 0};
    require(classify_stock_request(off.data(), 1, false) == StockRequestKind::invalid, "missing write value rejected");
    require(classify_stock_request(off.data(), 2, false) == StockRequestKind::legacy, "well-formed stock command retained");
    require(classify_stock_request(off.data(), 3, false) == StockRequestKind::invalid, "oversized stock command cannot wrap to power command");
    require(classify_stock_request(off.data(), 2, true) == StockRequestKind::invalid, "overflow rejected");
    require(classify_stock_request(nullptr, 0, false) == StockRequestKind::invalid, "empty rejected");
    const std::array<std::uint8_t, 2> identity{0x0f, 0};
    require(classify_stock_request(identity.data(), 1, false) == StockRequestKind::identity, "non-consuming identity");
    require(classify_stock_request(identity.data(), 2, false) == StockRequestKind::invalid, "overlong identity rejected");
    for (std::uint8_t reg = 1; reg <= 14; ++reg)
        require(classify_stock_request(&reg, 1, false) == StockRequestKind::legacy, "all stock reads retained");
    const std::uint8_t magic = 0x50;
    require(classify_stock_request(&magic, 1, false) == StockRequestKind::extended, "truncated extension never dispatches as stock");

    StockExtension stock;
    {
        StockExtension board;
        require(!board.host_handles_battery_key(),"legacy battery key at startup");
        PicoOsStm32Frame sync{};
        sync.command=PICOOS_STM32_COMMAND_SESSION_SYNC;
        sync.payload_size=4; sync.payload[0]=1;
        std::array<std::uint8_t,32> bytes{}; std::size_t size{};
        require(picoos_stm32_frame_encode(&sync,bytes.data(),bytes.size(),&size)==PICOOS_STM32_CODEC_OK,"encode input session");
        board.receive(bytes.data(),size,1000);
        require(board.host_handles_battery_key(),"extended session owns battery shortcut");
        board.note_legacy_fifo_read();
        require(!board.host_handles_battery_key(),"legacy FIFO consumer gets stock indicator back");
    }
    stock.sample_key(0, true); stock.finish_scan(0);
    stock.sample_key(0, false); stock.finish_scan(10);
    stock.finish_scan(35); require(stock.keyboard().size() == 0, "bounce suppressed");
    stock.sample_key(0, true); stock.sample_key(58, true); stock.finish_scan(40);
    stock.finish_scan(59); require(stock.keyboard().size() == 0, "debounce interval enforced");
    stock.finish_scan(60); require(stock.keyboard().size() == 2, "simultaneous debounced keys");
    auto event = request(stock, PICOOS_STM32_COMMAND_KEY_NEXT, 1);
    require(event.payload[10] == 0 && event.payload[11] == 1 && event.payload[12] == 4, "physical ID and coherent shift modifier");
    const auto replay = request(stock, PICOOS_STM32_COMMAND_KEY_NEXT, 1);
    require(std::memcmp(replay.payload, event.payload, event.payload_size) == 0 && stock.keyboard().size() == 1, "retry does not consume another key");
    stock.finish_scan(900); require(stock.keyboard().size() == 1, "extension does not generate repeats");
    stock.sample_key(0, false); stock.finish_scan(910); stock.finish_scan(930);
    require(!stock.keyboard().held(0) && stock.keyboard().held(58), "independent release with modifier held");
    stock.sample_key(55, true); stock.sample_key(255, true); stock.finish_scan(940); stock.finish_scan(980);
    require(!stock.keyboard().held(55), "unpopulated matrix cell excluded");
    for (std::uint8_t id = 1; id < 40; ++id) stock.sample_key(id, true);
    stock.finish_scan(1000); stock.finish_scan(1020);
    require(stock.keyboard().size() == key_queue_capacity && stock.keyboard().snapshot().overflow_count != 0, "queue overflow bounded and observable");
    for (std::uint8_t id = 1; id < 40; ++id) require(stock.keyboard().held(id), "held snapshot survives queue loss");
    stock.bus_recovered(); require(stock.keyboard().held(58), "bus recovery preserves physical state");
    for (const auto command : {PICOOS_STM32_COMMAND_RTC_SET, PICOOS_STM32_COMMAND_POWER_PREPARE,
             PICOOS_STM32_COMMAND_POWER_COMMIT, PICOOS_STM32_COMMAND_BACKLIGHT_SET,
             PICOOS_STM32_COMMAND_GPIO_WRITE}) {
        const auto response = request(stock, static_cast<std::uint8_t>(command), static_cast<std::uint16_t>(command));
        require(response.payload[0] == PICOOS_STM32_STATUS_UNSUPPORTED, "physical-changing extension commands disabled");
    }
    std::array<std::uint8_t, 12> id{};
    require(StockExtension::identify(id.data(), 11) == 0 && StockExtension::identify(id.data(), 12) == 12, "bounded identity");
    require(id[0] == 'P' && id[1] == 'S' && picoos_stm32_read_u32_le(id.data() + 4) == StockExtension::build_identity, "stock-derived build identity");
    const auto framed_id = request(stock, PICOOS_STM32_COMMAND_IDENTIFY, 100);
    require(picoos_stm32_read_u32_le(framed_id.payload + 10) == StockExtension::build_identity, "same framed identity");
    stock.observe_backlights(32, 128);
    const auto status = request(stock, PICOOS_STM32_COMMAND_STATUS, 101);
    require(status.payload[6] == 32 && status.payload[7] == 128, "reported lights follow stock values");
    StockExtension wrap;
    wrap.sample_key(67, true); wrap.finish_scan(std::numeric_limits<std::uint32_t>::max() - 10U);
    wrap.finish_scan(8); require(!wrap.keyboard().held(67), "wrap debounce not early");
    wrap.finish_scan(9); require(wrap.keyboard().held(67), "millis wrap safe");

    // Execute the derivative's actual stock FIFO, including nested guards.
    fifo_flush();
    for (unsigned i = 0; i < FIFO_SIZE; ++i)
        require(fifo_enqueue({static_cast<char>(i), KEY_STATE_PRESSED}), "stock FIFO capacity");
    require(!fifo_enqueue({'x', KEY_STATE_PRESSED}), "stock FIFO rejects full");
    fifo_enqueue_force({'z', KEY_STATE_RELEASED});
    require(fifo_count() == FIFO_SIZE && fifo_dequeue().key == 1, "forced enqueue evicts oldest once");
    while (fifo_count() > 1) static_cast<void>(fifo_dequeue());
    require(fifo_dequeue().key == 'z' && fifo_dequeue().state == KEY_STATE_IDLE, "FIFO order and empty");
    require(fake_irq_mask == 0 && fake_disable_count > 0, "guards restored enabled caller");
    fake_irq_mask = 1;
    fifo_enqueue_force({'q', KEY_STATE_PRESSED});
    require(fifo_dequeue().key == 'q' && fake_irq_mask == 1, "nested guards never enable IRQ in ISR");
    std::array<std::uint8_t, 32> wire_request{}, wire_response{};
    PicoOsStm32Frame wire_frame{};
    wire_frame.command = PICOOS_STM32_COMMAND_IDENTIFY; wire_frame.transaction = 1;
    std::size_t wire_size{};
    require(picoos_stm32_frame_encode(&wire_frame, wire_request.data(), wire_request.size(), &wire_size) == PICOOS_STM32_CODEC_OK, "wire request encode");
    wire_response.fill(0xff);
    require(picoos_extension_request(wire_request.data(), static_cast<std::uint8_t>(wire_size), wire_response.data()) == 32, "board glue returns fixed wire length");
    require(picoos_stm32_frame_decode(wire_response.data(), wire_response.size(), &wire_frame) == PICOOS_STM32_CODEC_OK, "board glue zero padding passes strict decoder");
    wire_request[0] = 0x50; wire_response.fill(0xff);
    require(picoos_extension_request(wire_request.data(), 1, wire_response.data()) == 32 &&
        picoos_stm32_frame_decode(wire_response.data(), wire_response.size(), &wire_frame) == PICOOS_STM32_CODEC_OK &&
        wire_frame.payload[0] == PICOOS_STM32_STATUS_INTEGRITY, "truncated framed request has padded error response");
    std::cout << "Stock controller extension and FIFO checks passed\n";
}
