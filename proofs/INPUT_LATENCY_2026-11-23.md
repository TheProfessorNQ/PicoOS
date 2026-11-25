# Foreground input versus controller-bus contention — 2026-11-23

User reports roughly half-second text appearance delay throughout TCP Terminal,
possibly system-wide. Requested short comparison with launcher search before
installation; no physical latency measurement yet.

Inspection finds Services::poll_event calls Keyboard::handle_power_button,
then Keyboard::poll calls it again for a raw key. Each empty power-request
check previously took bus_mutex_ with portMAX_DELAY. Controller sampling holds
that mutex over framed input/status/power exchanges at the accepted10kHz rate.
Thus the foreground could wait on unrelated serial work even for queued keys,
and again before delivering the synthetic TEXT event. TCP Terminal's own idle
loop sleeps10ms and its controls redraw incrementally. This establishes a
blocking mechanism, not an exact physical half-second timing attribution.

Pico-only correction: the existing read_sample owner consumes the controller's
short-Power latch under its bus lock, publishing to an atomic bool. Foreground
take_power_request consumes that cached event without acquiring the bus.
Deferred handling still retains the event; callbacks remain foreground-only.
The worker continues while suspended, so waking does not require foreground
controller polling. No controller protocol/firmware, bus speed, response delay,
debounce, brightness or shutdown transaction changes.

Focused tests exercise queued key delivery while the fake worker owns the bus,
empty checks without bus acquisition, exactly-once cached wake consumption,
deferred power handling, held-key releases and sleep-time input discard.
calc_keyboard_controller_hal_tests and calc_controller_keys_tests PASS2/2.
Evidence: build/input-latency-host-build.log and input-latency-host-tests.log.
User comparison confirms the delay also exists in launcher search, so this is
system-wide. Standard Pico build/stack/flash guards PASS:1,305,100-byte BIN.
Flash/readback verification PASS; normal startup has display/keyboard/radio/SD
ready, controller5354010F unchanged, no boot fault or safe mode. Evidence:
build/input-latency-firmware-build.log, input-latency-flash.log and
input-latency-startup.log. Post-fix grouped physical recheck PASS (user: good):
typing in launcher search and TCP Send is improved; unsent text survives short-
Power sleep/wake and editing resumes; F10 returns normally. Actual
build/input-latency-recheck.log records paused/resumed lights=ready, app return0,
settings save and5240 controller exchanges with zero read/write errors.
The max_key_dispatch counter includes the entire foreground app/suspend call;
its27sec value is not per-keystroke latency. No numerical end-to-end latency
measurement is claimed. No controller update or disassembly was required.
