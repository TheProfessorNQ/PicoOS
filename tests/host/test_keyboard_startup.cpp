#include "hal/keyboard_startup.hpp"
#include <cstdlib>
#include <iostream>

namespace {
void require(bool ok, const char* message) {
    if (!ok) { std::cerr << message << '\n'; std::exit(1); }
}
struct Keyboard {
    unsigned probes{}, workers{}, probe_failures{2}, worker_failures{1};
    bool probe() { return ++probes > probe_failures; }
    bool start_polling() { return ++workers > worker_failures; }
};
}
int main() {
    Keyboard keyboard;
    calc::hal::KeyboardStartup startup(false, false, 100U);
    require(!startup.poll(1099U, keyboard) && keyboard.probes == 0, "bounded first retry");
    require(!startup.poll(1100U, keyboard) && !startup.ready(), "first delayed probe fails");
    for (unsigned i = 0; i < 100; ++i) startup.poll(1500U, keyboard);
    require(keyboard.probes == 1 && keyboard.workers == 0, "failure neither spins nor starts worker");
    require(!startup.poll(2100U, keyboard), "second delayed probe fails");
    require(startup.poll(3100U, keyboard) && startup.ready() && !startup.worker_started(),
            "device recovery remains usable even if worker allocation fails");
    require(startup.poll(4100U, keyboard) && startup.worker_started() && keyboard.probes == 3,
            "worker allocation retries without another device probe");
    startup.poll(999999U, keyboard);
    require(keyboard.workers == 2 && keyboard.probes == 3, "successful worker never duplicated");
    Keyboard healthy;
    calc::hal::KeyboardStartup ready(true, true, 0);
    require(!ready.poll(5000U, healthy) && healthy.probes == 0 && healthy.workers == 0,
            "normal successful startup adds no polling or allocation");
    std::cout << "keyboard startup recovery tests passed\n";
}
