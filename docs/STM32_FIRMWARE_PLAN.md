# PicoOS STM32 Controller Firmware Plan

Status: **Stock-derived first-contact candidate built; factory recovery and
physical validation pending. RTC/soft-off integration remains unfinished.**

**2026-11-20 direction change:** the user requested a modified stock image for
Wednesday2026-11-25, aiming for the full useful feature set but deferring anything
not proven safe. `STM32_STOCK_ROADMAP.md` is the active execution plan and
supersedes the all-at-once/protocol-replacement sequencing below. Preserve the
factory register interface, reuse tested models through additive commands, and
ship only accepted capabilities. `controller/stock/` is the active board source.
Software builds are authorized now; factory backup/restore still gates flashing.

This document is the canonical implementation plan for replacing the stock
ClockworkPi PicoCalc keyboard/power-controller firmware with a PicoOS-specific
image for the STM32F103R8T6. The intended development model is one coordinated
firmware project followed by hardware testing and troubleshooting, rather than
successive feature patches.

The first implementation must therefore cover the complete agreed controller
scope below. **Scheduled or alarm-driven wake is deliberately excluded.** The
RTC retains wall time during normal PicoOS soft-off, but it does not turn the
Calc on at a future time.

## Goals

The controller firmware will:

1. report the physical keyboard reliably enough for ordinary GUI work and
   frame-driven games;
2. coordinate safe PicoOS soft-off, wake, forced shutdown, and low-battery
   protection;
3. retain wall time while soft-off using the fitted 32.768 kHz crystal and the
   STM32 RTC;
4. expose bounded power, battery, backlight, headphone, wake/reset, and
   diagnostic state to PicoOS;
5. optionally expose only physically verified spare STM32 signals as low-rate,
   allowlisted logical GPIO channels through the OS-owned accessory broker;
6. remain recoverable to a known-good factory controller image; and
7. use one versioned, resynchronizable I2C protocol that can be implemented and
   tested as a whole before it is enabled in normal PicoOS firmware.

The STM32 is a board-management controller, not a second application processor.
PicoOS remains the policy owner.

## Hardware facts and constraints

- The controller is an STM32F103R8T6 connected to the RP2350 over I2C1 at the
  stock address `0x1F`.
- The controller scans the keyboard matrix, controls both backlight paths,
  receives headphone-detect state, and communicates with the AXP2101 PMIC.
- `PICO_EN` lets the controller remove power from the Pico compute module.
- A fitted 32.768 kHz crystal is connected to STM32 `OSC32_IN`/`OSC32_OUT`.
- STM32 `VBAT` is tied to `MCU_3V3`, which is supplied by AXP2101 DCDC1. The
  AXP2101 VRTC/VBACKUP facilities are not connected to the STM32.
- Stock `PMU.shutdown()` turns off the ordinary PMIC rails, so true shutdown,
  battery removal, and low-battery safety shutdown cannot retain STM32 time.
- LCD backlight PWM is on PA8 (`LCD_BL`, U201 pin 41); keyboard backlight PWM
  is on PC8 (`KEY_BL`, U201 pin 39). The pinned stock `backlight.ino` drives
  both at 10 kHz with `analogWrite`; its normal adjustment paths cap at 240.
  Independent protocol targets must be explicitly mapped to the validated PWM
  range, including true off, rather than assuming the logical byte is a measured
  brightness or allowing an undocumented full-duty endpoint.
- The PMU interrupt reaches STM32 PC9/EXTI9 (`PMU_IRQ`, U201 pin 40). PC8 is
  the keyboard backlight, not the PMU interrupt. This corrects the earlier
  planning error: the V2.0 schematic and pinned stock `CONFIG_PMU_IRQ PC9`
  agree. The first soft-off design therefore
  uses STM32 Stop mode, which can wake from that interrupt, rather than Standby,
  whose dedicated wake input is not wired to the PMU interrupt.
- The controller has tight flash and SRAM limits. Runtime structures must be
  fixed-size, bounds checked, and free of post-initialization heap allocation.

These are schematic/source conclusions. Rail behavior, interrupt behavior,
oscillator startup, current consumption, and every pin assumption still require
measurement on the user's PicoCalc before the custom image is accepted.

## Scope frozen for the first PicoOS controller image

### 1. Recovery and reproducible build

Recovery is the first implementation task, not the last:

The prepared first-contact worksheet and abort conditions are in
`docs/STM32_RECOVERY.md`. It remains unverified until the user's development
Calc arrives.

- record the factory firmware version and controller identity;
- preserve a byte-for-byte factory image where the official workflow permits
  reading it, plus hashes and provenance;
- pin the exact upstream ClockworkPi controller source used as the safety
  reference;
- reproduce an unmodified upstream build with pinned STM32 and XPowers
  dependencies before making functional changes;
- prove the official DIP-switch/USB flash and factory-restore procedure on the
  user's development Calc;
- produce a separately versioned PicoOS controller image, recovery image,
  checksums, flash instructions, and a non-Codex handoff suitable for the user's
  brother; and
- preserve the factory ROM recovery path. The user's2026-11-21 request permits
  developing an additional resident updater in application flash to avoid
  repeated disassembly; see `STM32_STOCK_ROADMAP.md`. This does not authorize
  option-byte changes or removal of factory recovery safeguards.

The dependency choice is now the minimal pinned derivative of the official
STM32duino/XPowers route: Arduino CLI 1.5.1, STM32duino 2.10.0, ClockworkPi's
`stm32f103r8t6` XPowers fork, and the exact ClockworkPi source commit recorded in
`dependencies.lock.json`. `scripts/stm32-firmware.ps1 baseline` reproducibly
builds the untouched upstream controller. This proves the source/toolchain
baseline, not factory backup, flashing, restore, or hardware behavior.

### 2. Versioned I2C management protocol

The stock two-byte register interface will be replaced by a clean private
PicoOS protocol. It must provide:

- a fixed identification header, protocol major/minor, firmware semantic
  version, build ID, structure sizes, and capability flags;
- explicit little-endian encoding with no direct C/C++ structure casts;
- bounded request and response lengths, deterministic status codes, and a
  defined unsupported-command result;
- coherent multi-byte snapshots using a generation counter and integrity check
  so PicoOS cannot combine fields from different updates;
- an event-available indication plus polling fallback;
- idempotent read/acknowledge behavior and recovery after RP2350 or STM32 reset;
- timeouts that abandon partial commands and restore safe state;
- counters for malformed requests, rejected commands, queue overflow, and I2C
  recovery; and
- capability discovery before PicoOS uses any optional service.

Power-changing operations require a protected two-step transaction. A prepare
command returns a short-lived token; a matching commit is accepted only after
PicoOS has completed its shutdown work. An invalid, stale, duplicated, or
partial token must not remove power. Read-only status and keyboard polling can
never accidentally alias a power command.

The protocol will reserve namespaces and lengths for compatible extension, but
will not carry unused speculative features. Pre-final compatibility with the
stock controller protocol is not a design requirement.

### 3. Keyboard scanning and event transport

The STM32 owns physical keyboard truth:

- matrix drive and scan;
- per-key debounce;
- stable physical key IDs;
- explicit press and release transitions;
- modifier state as physically observed;
- a monotonically increasing event sequence;
- a bounded FIFO with a visible overflow flag;
- a complete held-key bitmap/snapshot for resynchronization;
- matrix, rollover, ghosting, stuck-key, and queue diagnostics; and
- an optional controller timestamp used for ordering and diagnostics, not for
  application-visible typematic behavior.

After a sequence gap, overflow, controller reset, or I2C interruption, PicoOS
reads the held-key snapshot, repairs its state, clears stale repeat/sticky state,
and resumes. No key or modifier may remain logically stuck merely because one
event was lost.

The STM32 will **not** implement typematic repeat, acceleration, sticky Shift or
Alt, text/layout translation, Backspace/Escape semantics, F10 behavior,
application shortcuts, or game movement policy. Those remain in PicoOS so the
hardware and Windows simulator share one input model.

### 4. Power-button and shutdown state machine

The controller state machine must distinguish at least:

- normal PicoOS running;
- graceful-shutdown requested but not yet committed;
- committed soft-off transition;
- RTC-retaining soft-off;
- wake and Pico-power restoration;
- forced user shutdown;
- PMU safety/low-battery shutdown; and
- controller reset or fault recovery.

Normal shutdown proceeds as follows:

1. A power-button action is reported to PicoOS rather than immediately removing
   power.
2. PicoOS closes the foreground app, completes recoverable writes, flushes and
   unmounts the SD card, shuts down network/audio/accessories, and requests a
   protected soft-off transaction.
3. The STM32 validates and commits the request, turns both backlights off,
   places allowlisted GPIO in sleep-safe state, lowers `PICO_EN`, disables only
   rails proven safe to disable, and keeps DCDC1/MCU_3V3 alive.
4. The STM32 enters Stop mode with the LSE and RTC running and PC9/EXTI9 armed
   for the PMU interrupt.
5. A physical power-button wake restores required rails in measured order,
   raises `PICO_EN`, records the wake reason, and lets PicoOS boot and retrieve
   retained time.

There must also be a deliberate forced-off path for a crashed or unresponsive
PicoOS. The final button timing will be selected through physical usability and
PMU testing, but it must be difficult to trigger accidentally and must end in a
true `PMU.shutdown()`. Safety events—especially low battery, PMU fault, and any
condition required to protect the cells—may bypass graceful shutdown and always
take priority over time retention.

Loss of an RP2350 heartbeat may turn off backlights and record a fault, but it
must not silently power-cycle the Pico or repeatedly reboot it. A user action or
an explicit safety rule is required for destructive power changes.

### 5. RTC time retention

The STM32 RTC service provides:

- raw UTC epoch seconds or another explicitly defined monotonic wall-time
  representation;
- a validity flag that survives STM32 core reset while the backup domain remains
  powered;
- read, set, invalidate, and status operations;
- oscillator-ready/failure status;
- a retained last-set source/reason where space permits; and
- measured drift information and calibration support if physical testing shows
  it is useful.

Timezone, daylight-saving rules, calendar presentation, and user settings remain
in PicoOS. Manual time entry or NTP seeds and optionally resynchronizes the RTC.
True PMU shutdown or battery removal invalidates the retained time and PicoOS
returns to its honest unknown-time behavior.

There is no alarm-setting or scheduled-wake operation in this firmware scope.

### 6. Battery and PMU telemetry

PicoOS will receive one coherent, bounded snapshot containing every field the
installed AXP2101 and board can truthfully supply and validate, including where
available:

- battery percentage and validity;
- charging/discharging/full state;
- battery-present and VBUS-present state;
- charger and external-power state;
- battery/rail voltage or current values supported by the actual PMIC route;
- low-battery thresholds and warning state;
- thermal, charger, gauge-watchdog, over/undervoltage, and other PMU fault flags;
- last PMU interrupt/event cause; and
- a snapshot generation and age.

Applications do not receive PMU register access. PicoOS converts these fields
into UI, policy, and future app-facing semantic information. Unsupported or
unreliable measurements are reported unavailable rather than fabricated.

### 7. Backlight management and fail-safe behavior

The controller exposes independent bounded targets for the keyboard and LCD
backlights. Current protocol status reports targets, not measured light output;
driver acceptance and actual optical behavior must not be conflated. PicoOS owns user brightness, idle
timeout, waking-key suppression, and visual policy.

The V2.0 backlight board adapter is implemented in
`controller/boards/picocalc/backlights.cpp`. It exclusively owns TIM1/channel 1
(PA8) and TIM3/channel 3/full remap (PC8). Logical 0..255 maps to rounded
0..240 raw duty at 10 kHz; zero disconnects PWM, drives static low, and stops
that timer. This preserves the stock normal-adjustment ceiling without its
minimum-brightness/cycling UI rules. Both targets are attempted even if one
fails, so a failed LCD update cannot suppress keyboard-off. Timer conflicts
fail closed; unsuccessful writes remain retryable. The board object and outer
hardware policy both default to disabled outputs. No dynamic allocation is
introduced by this adapter, and updates run in the main loop.

Host tests exercise the actual board driver with fake peripherals, including
default-deny, variant mismatch, timer ownership, independent duties, off/on,
register failure and retry, and server-to-driver heartbeat expiry. The separate
`stm32-firmware.ps1 backlight-proof` links against pinned STM32duino 2.10.0:
14,868 reported program bytes, 1,496 reported global bytes, 15,168 BIN bytes.
It retains the real adapter functions but never invokes them and must not be
flashed. The full custom image still needs other board adapters and integration;
factory backup/restore and optical/current/flicker/off/wake checks are pending.

The STM32 must nevertheless force both backlights off during soft-off, true
shutdown preparation, controller fault-safe entry, and an explicitly armed
RP2350-communication timeout. The timeout is a safety lease, not an excuse to
change normal brightness policy. Recovery from the timeout requires a valid
PicoOS handshake; it must not produce flashing or repeated power cycling.

### 8. Headphone detection

The existing headphone-detect input will be debounced and reported as:

- current inserted/removed state;
- an edge/event with sequence ordering; and
- a diagnostic state for an implausible or unstable signal.

PicoOS owns any audio-routing or user-interface response. The pin remains
permanently unavailable to the optional GPIO service.

### 9. Wake, reset, and diagnostic reporting

The controller will retain and expose, as hardware allows:

- controller firmware/protocol/build identity;
- current controller and power state;
- last controller reset cause;
- last Pico power-on/wake cause;
- last true-shutdown or safety cause available after restart;
- RTC validity and oscillator state;
- keyboard FIFO overflow, sequence gap, stuck-key, rollover, and matrix faults;
- I2C malformed-command, timeout, recovery, and rejection counters;
- PMU warning/fault state and recent cause;
- backlight fail-safe activation;
- GPIO safe-state restoration and invalid-command counters; and
- soft-off/wake counts where retention can be achieved without flash wear.

High-frequency diagnostics live in RAM or backup registers. The firmware must
not continuously write internal flash as an event log. PicoOS may copy a
snapshot into its own diagnostic log after boot.

### 10. Optional allowlisted low-rate GPIO

Only signals proven physically reachable, electrically safe, and unused on the
user's exact board revision may be exposed. The protocol uses stable logical
channel IDs, never STM32 port/pin numbers. Each channel descriptor fixes:

- supported input/output direction;
- allowed pulls and polarity;
- atomic output set/clear operations;
- current input and latched edge state;
- optional wake mask where physically valid;
- electrical restrictions; and
- boot, soft-off, reset, communication-loss, and fault safe states.

Keyboard-matrix, PMU, charging, backlight, headphone, RP2350 I2C, USB,
programming/debug, oscillator, and recovery signals are permanently excluded.
This service is for low-rate buttons, switches, presence signals, and suitably
buffered indicators. It is not a general I2C/SPI/UART bridge, waveform engine,
high-rate sampler, or power source. PicoOS maps verified channels through its
existing accessory broker and reclaims every lease on app exit or fault.

## Explicit non-goals

The first PicoOS controller image will not provide:

- scheduled/alarm-driven power-on;
- typematic, sticky modifiers, text translation, shortcuts, or app UI policy;
- automatic Pico reboot merely because a heartbeat is missing;
- unrestricted raw PMU registers or STM32 pins;
- a general external SPI, I2C, UART, ADC, PWM, or waveform bridge;
- app-owned controller commands;
- controller-resident applications or scripting;
- controller firmware updating over the ordinary PicoOS I2C protocol (the
  2026-11-21 requested resident-updater direction is under investigation in
  `STM32_STOCK_ROADMAP.md`; it is not present in existing candidates);
- a resident custom updater in existing candidates (see that amendment); or
- a claim of time retention across true PMU shutdown or battery removal.

## Host implementation before controller flashing

Implementation is active in `controller/`. The fixed-frame C codec, initial
versioned command server, keyboard event/held-state model, protected power
transaction, RTC model, headphone debounce, backlight state, heartbeat
fail-safe, coherent PMU snapshots, and optional logical-GPIO allowlist are
covered by host tests. A fixed-memory callback boundary now imports matrix,
headphone, PMU, retained-RTC, and observed-power state and emits explicitly
permissioned RTC, backlight, Pico-power, Stop, and hard-shutdown operations.
Every output permission defaults off. A restricted `DiagnosticRuntime` now
hard-codes an empty output policy and exposes only identity, status, session
sync, key reads, and diagnostics; state-changing commands are rejected before
dispatch. Apart from the isolated backlight adapter above, real controller register/interrupt adapters and production RP service
integration remain to be completed. The generic RP client, duplicate-safe transaction endpoint, and dormant physical RP I2C
callback are implemented and cross-build for both compute modules; they are not
selected while the stock controller is active. The complete portable controller
logic cross-build was refreshed on 2026-11-16: 17,700 reported program bytes
and 1,680 reported global bytes. Its 18,008-byte proof binary hashes to
`9D9AD9C16528C87195D84951599287EAF15A67515CD9081EC66F40057845B7AC`.
The separate restricted proof uses 15,172 reported program bytes and 1,804
reported global bytes; its 15,476-byte binary hashes to
`AFA4DC46A01A2F3DD780A645B7989D3D8A591A870232A546DAF5F31843950444`.
A deterministic shared self-test covers codec and CRC behavior, exact duplicate
replay, protected power, keyboard overflow recovery, telemetry, GPIO safe-state
cleanup, identical-request client retry, and the default-deny hardware boundary.
It additionally checks that the restricted diagnostic profile rejects a power
command after synchronization.
Reset fixtures additionally cover retained-RTC bootstrap, held-key reconstruction,
GPIO safe-state restoration, reset-nonce token invalidation, output failures,
and strict graceful-soft-off ordering: confirm backlights dark, remove Pico
power, then enter Stop. The same test passes in the host suite and as real Arm
code on a loose Pico 2 W RP2350. That result does not test
the physical STM32 or any board adapter. The device-facing build stays disabled
until factory recovery is physically proven.

Protocol 1.1 also requires an explicit, side-effect-free session sync before
ordinary RP2350 transactions. Its reserved transaction zero clears only the
controller replay window and echoes the RP boot nonce, so a restarted RP cannot
collide with a remembered pre-reset transaction ID. Lost sync responses retry
the identical nonce safely; controller model and power state are unchanged.

Before a functional custom image is flashed, implement a hardware-independent
reference model for:

- the complete protocol encoder/decoder and version negotiation;
- keyboard FIFO, sequence gaps, overflow, and held-state repair;
- debounce and matrix-event fixtures;
- protected power prepare/commit/cancel/timeout behavior;
- the soft-off, wake, forced-off, and safety state machines;
- RTC validity, set/read/invalidate, reset, and loss-of-supply behavior;
- coherent PMU/backlight/headphone/diagnostic snapshots;
- heartbeat/backlight fail-safe behavior without automatic reboot; and
- GPIO allowlist, lease cleanup, edge latching, reset, and safe-state recovery.

Tests must inject truncated I2C transactions, unknown versions, invalid lengths,
bad integrity values, duplicate/stale tokens, resets at every state transition,
FIFO overflow, held keys during reset, PMU faults, lost heartbeat, and recovery
after either processor restarts.

The PicoOS simulator does not emulate electrical behavior, but it must use the
same protocol records and normalization rules so app-facing keyboard, power,
time, and diagnostic behavior remains consistent.

## Physical development and regression order

1. Photograph and record the exact mainboard/controller revision and installed
   factory firmware.
2. Prove factory backup, unmodified rebuild, flash, and restoration.
3. Run and record the complete stock keyboard, backlight, battery, charging,
   headphone, power-button, and shutdown baseline.
4. Flash a minimal PicoOS diagnostic image that preserves stock behavior and
   adds only identity/diagnostic access; prove recovery again.
5. Validate the new protocol and keyboard transport without changing power
   behavior.
6. Validate richer PMU telemetry, headphone state, both backlights, time set/read,
   RTC drift, and reset retention while the Pico remains powered.
7. Exercise protected shutdown preparation without lowering `PICO_EN`.
8. Validate `PICO_EN`, rail order, SD integrity, Stop entry, PC9 wake, RTC
   retention, repeated soft-off cycles, charging interactions, and both compute
   modules.
9. Validate forced true-off, low-battery/safety shutdown, battery removal,
   invalid time after real power loss, and factory recovery.
10. Measure running, screen-off, soft-off, charging, and true-off current; use
    measured values to estimate battery life rather than relying on the STM32
    datasheet alone.
11. Inventory and validate optional GPIO channels last. No GPIO endpoint is
    enabled merely because the controller firmware supports the protocol.
12. Repeat the full regression matrix and package the final controller image,
    recovery image, hashes, instructions, and test record.

## Required physical regression matrix

Acceptance testing must cover:

- every physical key alone, representative chords, all modifiers, rollover,
  held keys, rapid transitions, stuck-key recovery, queue overflow, and reboot
  during a held key;
- perceived UI repeat and game movement through PicoOS, confirming that repeat
  policy remains outside the STM32;
- short, long, accidental, repeated, and forced power-button actions;
- SD writes interrupted before prepare, during prepare, after commit, and only
  after Pico power removal;
- at least hundreds of repeated soft-off/wake cycles without a stuck PMU,
  backlight, key, or invalid clock state;
- RTC continuity across soft-off and STM32 core reset, drift over a useful
  interval, NTP/manual reseed, oscillator failure handling, and invalidation
  after true power loss;
- battery-only, USB-only where supported, charging, full, low-battery, battery
  removal, VBUS insertion/removal, and relevant PMU fault cases;
- both backlights at limits, fade/step behavior if implemented, communication
  loss, soft-off, wake, forced-off, and controller reset;
- headphone insertion/removal, bounce, boot-inserted state, and audio behavior;
- malformed/unsupported I2C commands and resets of either processor at every
  protocol and power-state boundary;
- optional GPIO electrical limits, leakage, safe states, lease cleanup, and
  conflicts; and
- standard Pico 2 W and Pico Plus 2 W results recorded separately.

No host test, cross-build, loose Pico board, or brother's PicoCalc substitutes
for this validation on the user's development Calc.

## Completion criteria

The STM32 firmware is complete for the initial PicoOS revision only when:

- the factory image and restoration procedure are proven;
- all controller dependencies and sources are pinned and reproducible;
- the protocol and each state machine pass host fault-injection tests;
- the final image fits with explicit flash/SRAM headroom and no runtime heap;
- keyboard, power, RTC, telemetry, backlight, headphone, diagnostics, and any
  enabled GPIO pass the physical regression matrix;
- low-battery and PMU safety behavior are at least as protective as stock;
- measured soft-off current and expected battery life are recorded;
- PicoOS and controller versions reject incompatible protocol combinations
  safely;
- the final and recovery images, checksums, flashing instructions, protocol
  reference, and troubleshooting guide are packaged for another developer; and
- `PROJECT_TRACKER.md`, `HARDWARE.md`, `KEYBOARD.md`, `ACCESSORY_IO.md`, and the
  hardware-test records agree on the observed behavior.

After that point, ordinary app development must not require controller changes.
Further controller work should be limited to confirmed defects, hardware-revision
support, or a separately approved new product requirement.
