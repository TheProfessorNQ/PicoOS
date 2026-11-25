#include <calc/serial_psram.hpp>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <string>
#include <vector>
namespace {
using namespace calc::memory::serial;
void require(bool value, const char* message) {
    if (!value) { std::cerr << message << '\n'; std::exit(1); }
}
struct Instruction { std::string op; unsigned side{}, delay{}; };
struct Program { std::vector<Instruction> code; std::map<std::string, unsigned> labels; };
Program load() {
    std::ifstream source(PSRAM_PIO_SOURCE);
    require(source.good(), "real PIO source must be readable");
    Program program;
    std::string line;
    bool version{}, side_set{};
    const std::regex instruction(R"(^\s*(.*?)\s+side\s+([01])(?:\s+\[([0-9]+)\])?\s*$)");
    while (std::getline(source, line)) {
        line = line.substr(0, line.find(';'));
        const auto first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos) continue;
        line = line.substr(first, line.find_last_not_of(" \t\r") - first + 1U);
        if (line == ".pio_version 0") { version = true; continue; }
        if (line == ".side_set 1") { side_set = true; continue; }
        if (line == ".program picoos_serial_psram") continue;
        if (line.back() == ':') {
            program.labels[line.substr(0, line.size() - 1U)] = static_cast<unsigned>(program.code.size());
            continue;
        }
        std::smatch match;
        require(std::regex_match(line, match, instruction), "unrecognized PIO syntax needs model review");
        program.code.push_back({match[1].str(), static_cast<unsigned>(std::stoul(match[2].str())),
            match[3].matched ? static_cast<unsigned>(std::stoul(match[3].str())) : 0U});
    }
    require(version && side_set, "PIO instruction version and side-set width match model");
    return program;
}
struct Run { std::vector<std::uint32_t> rx; std::vector<unsigned> wire; unsigned selected_cycles{}; };
Run emulate(const Program& p, const Frame& frame, const bool eager) {
    require(valid_frame(frame), "every generated frame passes HAL admission");
    // Interpret the actual source. All TX is present at t=0; CPU neither
    // replenishes TX nor drains RX, including after the terminal jump.
    Run r;
    unsigned pc{}, tx{}, osr_count{32}, isr_count{}, in_bits{}, cycles{}, began{}, ended{}, clock{}, rises{};
    std::uint32_t osr{}, isr{}, x{};
    bool ce = true;
    const auto pull = [&] {
        require(tx < frame.tx.size(), "TX starvation could hold CE low");
        osr = frame.tx[tx++]; osr_count = 0;
    };
    const auto push = [&] {
        require(r.rx.size() < 4U, "RX backpressure could hold CE low");
        r.rx.push_back(isr); isr = 0; isr_count = 0;
    };
    unsigned last_rise{}, last_fall{};
    for (unsigned step = 0; step < 1000U; ++step) {
        require(pc < p.code.size(), "PIO PC range");
        const auto& op = p.code[pc++];
        if (clock != op.side) {
            if (op.side == 1U) {
                require(!ce, "clock must not run while deselected");
                if (rises != 0U) require(cycles - last_fall == 3U, "equal low half period");
                last_rise = cycles; ++rises;
            } else { require(cycles - last_rise == 3U, "equal high half period"); last_fall = cycles; }
            clock = op.side;
        }
        if (op.op == "pull block") { if (osr_count >= 32U) pull(); }
        else if (op.op == "out x, 32") {
            if (osr_count >= 32U) pull();
            x = osr; osr = 0; osr_count = 32;
            if (eager) pull();
        } else if (op.op == "set pins, 0") {
            require(ce && began == 0U, "one CE assertion only"); ce = false; began = cycles;
        } else if (op.op == "set pins, 1") {
            require(!ce && clock == 0U, "CE deasserts with clock low");
            require(cycles - last_rise >= 11U, "last read bit has extended hold");
            ce = true; ended = cycles;
        } else if (op.op == "out pins, 1") {
            require(!ce, "MOSI bit inside selected interval");
            if (osr_count >= 32U) pull();
            r.wire.push_back(osr >> 31U); osr <<= 1U; ++osr_count;
            if (eager && osr_count == 32U) pull();
        } else if (op.op == "in pins, 1") {
            require(!ce, "sample inside selected interval");
            const auto sample = static_cast<std::uint8_t>(0xa5U ^ ((in_bits / 8U) * 37U));
            isr = (isr << 1U) | ((sample >> (7U - in_bits % 8U)) & 1U);
            ++in_bits;
            if (++isr_count == 32U) push();
        } else if (op.op == "jmp x-- bitloop") { if (x-- != 0U) pc = p.labels.at("bitloop"); }
        else if (op.op == "nop") {}
        else if (op.op == "push block") { require(ce, "terminal completion follows CE high"); push(); }
        else if (op.op == "jmp finished") { require(ce, "park deselected"); pc = p.labels.at("finished"); }
        else require(false, "new PIO instruction requires model support");
        cycles += 1U + op.delay;
    }
    r.selected_cycles = ended - began;
    require(ce && ended != 0U && in_bits == frame.bits && rises == frame.bits, "exact clocks and autonomous stop");
    require(r.rx.size() == frame.rx_words, "terminal RX count");
    require(r.selected_cycles == selected_overhead_cycles + cycles_per_bit * frame.bits, "selected-time arithmetic matches source");
    for (unsigned i = 0; i < frame.bits; ++i)
        require(r.wire[i] == ((frame.tx[1U + i / 32U] >> (31U - i % 32U)) & 1U), "exact MSB-first wire output");
    return r;
}
struct Chip {
    std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(capacity);
    unsigned calls{}, fail_at{}, stage{};
    std::uint32_t waited{};
    bool good_id{true};
    bool good_manufacturer{true};
    Transport transport() { return {this, exchange, delay}; }
    static void delay(void* context, std::uint32_t us) { static_cast<Chip*>(context)->waited += us; }
    static CalcResult exchange(void* context, const Frame& f, std::array<std::uint32_t, 3>& rx) {
        auto& c = *static_cast<Chip*>(context);
        ++c.calls;
        if (c.calls == c.fail_at) return CALC_ERROR_IO;
        const auto cmd = f.tx[1] >> 24U;
        rx = {};
        if (cmd == 0x66U) { require(c.waited >= 150U, "power stabilization"); c.stage = 1; }
        else if (cmd == 0x99U) { require(c.stage == 1U, "reset follows enable"); c.stage = 2; }
        else if (cmd == 0x9fU) {
            require(c.stage == 2U && c.waited >= 302U, "reset stabilization");
            rx[1] = c.good_id ? (c.good_manufacturer ? 0x0d5d0000U : 0xaa5d0000U) : 0xffffffffU;
        }
        else {
            require(c.stage == 2U, "no access before initialization");
            const auto address = f.tx[1] & 0x00ffffffU;
            const auto count = f.bits / 8U - 4U;
            require(count >= 1U && count <= 4U && address + count <= capacity &&
                    address / 1024U == (address + count - 1U) / 1024U, "wire address/page bounds");
            for (unsigned i = 0; i < count; ++i) {
                if (cmd == 0x02U) c.bytes[address + i] = static_cast<std::uint8_t>(f.tx[2] >> (24U - i * 8U));
                else { require(cmd == 0x03U, "serial commands only"); rx[1] = (rx[1] << 8U) | c.bytes[address + i]; }
            }
        }
        return CALC_OK;
    }
};
}
int main() {
    const auto p = load();
    for (const bool eager : {false, true}) {
        emulate(p, reset_enable_frame(), eager); emulate(p, reset_frame(), eager); emulate(p, identity_frame(), eager);
        for (std::size_t n = 1; n <= burst_bytes; ++n) {
            Frame frame{};
            require(read_frame(0x123456, n, frame) == CALC_OK, "read frame");
            const auto result = emulate(p, frame, eager);
            std::array<std::uint8_t, 4> data{};
            require(unpack(frame, result.rx.data(), result.rx.size(), data.data(), n) == CALC_OK, "read unpack");
            for (std::size_t i = 0; i < n; ++i)
                require(data[i] == static_cast<std::uint8_t>(0xa5U ^ ((i + 4U) * 37U)), "sample packing");
            require(write_frame(0x123456, data.data(), n, frame) == CALC_OK, "write frame");
            emulate(p, frame, eager);
        }
    }
    Timing t{};
    for (std::uint32_t hz = 60'000'000U; hz <= 300'000'000U; hz += 100'000U) {
        require(timing(hz, t) == CALC_OK && t.spi_hz <= 20'000'000U && t.maximum_selected_ns <= 7000U,
                "all admitted clocks meet conservative refresh/read bounds");
    }
    require(timing(48'000'000U, t) == CALC_ERROR_UNSUPPORTED && t.divider == 0U, "slow clock rejected");
    require(timing(UINT32_MAX, t) == CALC_ERROR_UNSUPPORTED, "clock overflow rejected");
    Frame f{};
    require(read_frame(1023, 2, f) == CALC_ERROR_INVALID_ARGUMENT, "raw burst cannot cross page");
    require(read_frame(capacity - 1U, 2, f) == CALC_ERROR_INVALID_ARGUMENT, "raw burst end bound");
    Chip chip;
    Device device(chip.transport());
    std::array<std::uint8_t, 4> id{};
    require(device.initialize(id) == CALC_OK && id[1] == 0x5dU, "reset/identity sequence");
    std::array<std::uint8_t, 4096> input{}, output{};
    for (std::size_t i = 0; i < input.size(); ++i) input[i] = static_cast<std::uint8_t>(i * 53U);
    for (const std::uint32_t start : {0U, 1023U, capacity - 4096U}) {
        require(device.write(start, input.data(), input.size()) == CALC_OK, "split write including unaligned page");
        require(device.read(start, output.data(), output.size()) == CALC_OK && input == output, "split read exact");
    }
    const auto calls = chip.calls;
    require(device.read(UINT32_MAX, output.data(), 1) == CALC_ERROR_INVALID_ARGUMENT &&
            device.write(0, input.data(), SIZE_MAX) == CALC_ERROR_INVALID_ARGUMENT && chip.calls == calls,
            "invalid spans cause no wire access");
    chip.fail_at = chip.calls + 2U;
    require(device.write(0, input.data(), 12) == CALC_ERROR_IO && !device.healthy(), "mid-request failure poisons device");
    const auto failed_calls = chip.calls;
    require(device.read(0, output.data(), 1) == CALC_ERROR_INVALID_STATE && chip.calls == failed_calls, "quarantined device no IO");
    chip.fail_at = 0; chip.good_id = false;
    require(device.initialize(id) == CALC_ERROR_IO && !device.healthy(), "stuck bus rejected");
    chip.good_id = true;
    chip.good_manufacturer = false;
    require(device.initialize(id) == CALC_ERROR_IO && !device.healthy(), "wrong manufacturer rejected");
    chip.good_manufacturer = true;
    require(device.initialize(id) == CALC_OK, "explicit recovery");
    for (unsigned failure = 1; failure <= 3U; ++failure) {
        chip.fail_at = chip.calls + failure;
        require(device.initialize(id) == CALC_ERROR_IO && !device.healthy(), "each initialization transfer can fail closed");
    }
    chip.fail_at = 0;
    require(device.initialize(id) == CALC_OK, "recover before read failure");
    chip.fail_at = chip.calls + 2U;
    require(device.read(0, output.data(), 12) == CALC_ERROR_IO && !device.healthy(), "mid-read failure quarantines partial destination");
    std::cout << "Serial PSRAM protocol, source-interpreted PIO timing/FIFOs and failure checks passed\n";
}
