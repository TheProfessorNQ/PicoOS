# PicoOS Infrared Remote Accessory

Status: **ABI 0.11 host service, simulator model, and first app MVP implemented;
production scope corrected to transmitter-only; physical backend pending.** The reusable endpoint, resource-ownership, and
keyboard-controller policy lives in `ACCESSORY_IO.md`. Neither the host results
nor Arm cross-builds validate a connector, GPIO ownership, current limit, range,
or real-device compatibility.

## Decision summary

An IR blaster and database-backed universal remote are reasonable PicoOS
features. The user's accessory will contain an emitter but no IR receiver, so
local learning is not a supported workflow. The RP2350 can generate the required
microsecond timing, the PicoCalc keyboard is a good remote-control input surface,
and the SD card is ample for reviewed device code sets.

It is not an application-only project. PicoOS deliberately prevents apps from
touching hardware directly. ABI 0.11 now has optional accessory-I/O and infrared
services, while GPIO, PIO, PWM, Bluetooth, and general network control remain
OS-internal. The IR service is layered on the broker and modeled in the
simulator. This preserves a
reusable foundation for later sensors, instruments, serial devices, and other
accessories. An unrestricted raw-GPIO ABI would still leak board wiring into
applications, permit pin conflicts, and make cleanup after app faults unreliable.

The practical scope is:

1. IR transmit, common protocol encoders, saved device profiles, and macros;
2. an SD-resident, provenance-checked IR database and import path, with Vizio
   televisions as the first required brand;
3. parsed or raw database records for model-specific signals, without requiring
   a receiver or original remote;
4. stateful air-conditioner protocols only after ordinary TV/AV control works;
5. Vizio SmartCast ASCII key commands as the first keyboard/text transport;
6. Bluetooth HID or other vendor-specific LAN control as separate later transports
   for TVs whose "keyboard remote" is RF, Bluetooth, USB, or Wi-Fi.

"Universal" must mean broad and extensible, not guaranteed control of every
device. Some products use rolling/encrypted RF, Bluetooth pairing, proprietary
LAN authentication, or no infrared receiver at all.

## PicoCalc electrical path

The official mainboard v2.0 schematic at the repository-pinned ClockworkPi
commit shows no built-in IR emitter. It does show internal debug connectors that
make a transmitter accessory plausible:

| Proposed function | Signal | Schematic connection | Reason |
|---|---|---|---|
| IR transmit gate | GP0 / UART0 TX | J702 pin 2 | Currently unused by PicoOS; output direction avoids contention with a UART receiver input. |
| Power | 3V3_OUT | J703 pin 1 | Transmitter pulse budget still requires measurement. |
| Ground | GND | J702 or J703 pin 8 | Common reference. |

This is a candidate, not a wiring instruction. Before committing it, inspect
the user's exact board revision and connector accessibility, identify the
connector pitch and mating part, check the mainboard UART-select switch/mux,
confirm GP0 with a continuity test, and measure 3.3 V rail droop while
transmitting. PicoOS USB serial logging currently does not require UART0, but
firmware must reserve GP0 explicitly so a later UART feature cannot drive the IR
LED accidentally. GP28 is not part of the transmitter-only IR profile and remains
available for an independently validated I2C or W5500 auxiliary profile.

The accessory should fail dark. The transmitter driver needs a gate/base
pulldown, and firmware initialization, cancellation, app exit, faults, watchdog
reset, and boot must all force the emitter off.

### Recommended prototype parts

The fastest low-risk prototype uses one emitter breakout:

- one high-power 940 nm IR emitter board with an onboard transistor/FET driver,
  such as Adafruit product 5639;
- matching JST-PH leads or 0.1-inch headers for the board;
- a small PicoCalc J702/J703 adapter or verified mating pigtail, not loose wires
  that can short inside the case;
- 100 nF plus 10-47 uF local supply decoupling if the chosen boards do not
  already provide adequate pulse-current filtering;
- heat-shrink, strain relief, and a small enclosure or printed bracket that
  points the emitter out of the case.

The emitter breakout can draw about 200 mA total at 3 V during marks. That must
not be assumed safe from the PicoCalc 3.3 V rail until measured. A lower-current
first prototype is preferable if the rail margin is unknown.

A custom lower-current board would use:

- one TSAL6200 or comparable 940 nm high-power IR LED;
- one logic-level N-channel MOSFET whose on-resistance is specified at 2.5-3.3 V
  gate drive;
- approximately 100 ohms in series with the gate and 47-100 kilohms gate to
  ground;
- a current-limiting resistor selected from the measured supply voltage, LED
  forward voltage, driver drop, desired pulse current, and duty cycle;
- local 100 nF and bulk decoupling.

For a conservative 3.3 V, single-LED prototype, 22 ohms is a reasonable
bring-up starting value near the 70-90 mA pulse range, but it is not a final
design value. Verify current with an oscilloscope/current probe and stay within
the exact LED, driver, rail, connector, and thermal ratings. Do not drive a
high-power IR LED directly from an RP2350 GPIO.

No receiver is required. Carrier frequencies, timings, repeat rules, and command
parameters come from the reviewed database records and protocol encoders.

## IR service layered on accessory I/O

ABI 0.11 adds an optional service provisionally named `CalcInfraredApi` above the common
endpoint leases, resource allocation, and cleanup defined in
`ACCESSORY_IO.md`. The IR API supplies the domain semantics apps need; it does
not expose a pin number, PIO instance, DMA channel, timer, or board-specific
address to the application. Its version-0 layout remains provisional.

### Capability discovery

The service must report independent capabilities and measured limits:

- modulated transmit;
- raw carrier capture for learning;
- optional demodulated-envelope capture;
- minimum/maximum carrier frequency;
- carrier-frequency resolution;
- minimum/maximum mark and space duration;
- maximum edge/duration count and total capture time;
- supported duty-cycle range;
- whether transmit and capture can be active together (version 1 should say no).

The generic ABI keeps capture as an independent optional capability for future
accessories and simulator conformance. The user's physical profile will advertise
transmit only; no capture pin, receiver circuit, or learn action is required.

The capability bit and table pointer must both be checked. Firmware without the
accessory advertises no IR capability. The simulator may advertise a deterministic
virtual device.

### Transmit contract

The app supplies a bounded, validated signal description:

- carrier frequency in hertz;
- duty cycle in a documented integer unit;
- an even sequence of alternating mark/space durations in microseconds;
- a bounded initial frame, optional repeat frame, repeat count, and inter-frame
  gap;
- flags only for semantics the OS explicitly supports.

Transmission should be asynchronous because a held key may repeat for seconds.
Use the established request/status/cancel/release lifecycle. The OS copies or
otherwise owns the bounded description before returning from `request`; it must
not retain an application pointer that could become invalid. Status reports
queued, active, completed, cancelled, and failed states plus repeat/progress
information.

The OS must reject zero/overlong durations, arithmetic overflow, unsupported
carrier/duty values, excessive total on-time, and unbounded repeats. It must
enforce a maximum continuous mark and cumulative duty policy even if the app is
trusted. Returning from `calc_main`, faulting, cancellation, watchdog reset, or
service teardown immediately disables the output and releases PIO/DMA/timer
resources.

### Learning contract

Only one foreground capture may exist. A capture request specifies a timeout,
idle gap that terminates a frame, and bounded destination capacity. The service
returns:

- alternating mark/space durations;
- measured carrier frequency or an explicit unknown value;
- observed duration/edge counts and overflow/truncation flags;
- a quality indication sufficient to ask the user to retry;
- terminal timeout, completed, cancelled, or failed state.

Capture storage belongs to the OS while active. The app retrieves a completed
result into its own bounded buffer. The service must never write asynchronously
into application memory after the call that supplied that memory has returned.

Learning UX should capture the same key at least twice, normalize small timing
jitter, compare the captures, and refuse to save unstable results. Decoding to a
known protocol is an optimization and validation aid; the raw signal remains
the compatibility fallback.

### RP2350 backend

The device backend should use PIO for deterministic carrier generation and
edge timing, with DMA or bounded FIFO servicing where it reduces CPU jitter.
The ordinary application loop must never bit-bang microsecond timing. RP2350 has
three PIO blocks and hardware PWM, but the firmware must allocate shared
resources centrally and prove coexistence with display, SD, audio, Wi-Fi, and
the optional FreeRTOS/network build on both board targets.

The first backend should reserve one state machine for transmit and one for
capture only while a job is active. Exact PIO/DMA ownership remains an internal
implementation detail so it can change without an ABI revision.

### Simulator backend and verification

The Windows simulator should:

- accept and validate the same transmit descriptions;
- write a deterministic trace containing carrier, duty, durations, repeats,
  cancellation, and terminal state;
- load fixture captures from files for learning tests;
- inject timeout, overflow, malformed capture, cancellation, and I/O failures;
- prove that app exit/fault always returns the virtual emitter to off;
- render an obvious `IR ACCESSORY UNAVAILABLE` path when the service is absent.

Host tests should cover ABI size negotiation, every bound, overflow-safe total
duration calculations, cancellation at every state boundary, repeats, capture
normalization, persistence round trips, corrupt records, and service cleanup.

Physical tests must use an oscilloscope or logic analyzer for carrier frequency,
duty, mark/space accuracy, idle-low behavior, repeat gaps, cancellation, and
reset behavior. Range and angle should be tested on battery and USB power, in
bright ambient light, and against at least 36, 38, 40, and 56 kHz devices.

## Device profiles and saved signals

The application can store remote definitions in its existing private SD data
directory. Use an explicitly decoded, little-endian, versioned format with
bounded counts, offsets, lengths, CRC/integrity checks, and atomic whole-file
replacement. Do not cast file bytes to structs.

A saved device should contain:

- stable internal ID, display name, category, manufacturer, and model notes;
- one or more pages/layouts and user-selected key assignments;
- signal records referenced by stable IDs rather than file offsets;
- protocol form when decoded (protocol ID plus typed parameters);
- raw form when not decoded (carrier, normalized durations, repeat behavior);
- provenance: learned locally, built-in, imported source, source revision, and
  any required notice;
- optional macros as bounded sequences with delays and no infinite loop;
- transport type so IR, Bluetooth HID, and future LAN devices are not confused.

Keep ordinary TV/AV commands stateless. Air-conditioner remotes often transmit
an entire state frame rather than a single command; those need protocol-specific
state models, checksums, and UI, not a pretend list of independent buttons.

## Protocol and database strategy

No single document or library makes a remote universal. Use three layers:

1. **Native compact encoders/decoders** for the common families: NEC and
   variants, Samsung, Sony SIRC, Philips RC5/RC5X/RC6, Panasonic/Kaseikyo, JVC,
   Sharp/Denon, LG, and other high-value protocols established by real devices.
2. **Offline-generated device data** converted from reviewed upstream sources
   into a small PicoOS format. Keep conversion tooling on the development host;
   do not add Java/Python or a large generic protocol interpreter to firmware.
   Vizio TV and remote-model families are the first acceptance target.
3. **Raw database records** for signals that cannot be represented by a compact
   encoder. They are replay-only records with explicit carrier/timing bounds;
   PicoOS does not depend on local capture or an original remote.

Useful upstream research sources include Arduino-IRremote for common protocols,
IRremoteESP8266 for broad and stateful HVAC coverage, HARCToolbox's
`IrpProtocols.xml` for protocol definitions and analysis, and Flipper-IRDB for
model-organized parsed/raw captures. Treat all imported records as untrusted:
validate bounds and names, deduplicate, retain provenance, and test representative
codes against real devices.

Do not bulk-copy a database merely because it is public on GitHub. The current
Flipper-IRDB fork uses CC0 for covered contributions but explicitly warns that
commits before its stated cutoff are not covered. `irdb` uses its own license
and notice conditions. Review each source and imported subset before placing it
in a private or distributable SD bundle. Do not import the converted/mirrored
trees twice.

The first importer should consume only post-cutoff CC0-covered records from the
maintained Flipper-IRDB lineage, pin an exact source revision, and generate a
reviewable Vizio-first subset. The more ambiguous `irdb` licensing should not be
used for shipped data unless its terms are resolved. Each generated record must
retain brand, equipment category, source remote/model, command name, protocol or
raw carrier/timings, source revision, and provenance.

The full database should not be linked into application XIP. `.capp` v0 has no
general asset section and is bounded by the standard board's managed XIP slot.
Reuse the proposed OS-mediated content service from `EmulatorUpdates.md`: the
user selects a read-only IR database/package on SD, the app receives an opaque
handle, and private storage remains reserved for chosen devices and learned
signals. A small starter code set may be generated into the app or seeded into
its private data for early testing.

## Keyboard-capable televisions

This requirement is reasonable only as a multi-transport feature.

- The user's Vizio televisions are the first required keyboard target. Vizio's
  own manuals describe full-keyboard text entry through SmartCast Mobile. This
  is a LAN feature, not a reason to invent IR letter codes.
- The community-documented local SmartCast API discovers a TV with SSDP, pairs
  through an on-screen PIN, stores an authentication token, and sends remote
  actions to `/key_command/`. ASCII text uses codeset 0 with each character's
  ASCII value; Backspace, Tab, Return, and Escape use their control values. This
  must be validated against each of the user's TV model/firmware combinations.
- PicoOS should expose a narrow OS-owned Vizio transport: discover, pair/revoke,
  query connection, send named remote key, and send bounded ASCII text. The OS
  owns HTTPS, the token, retries, Wake-on-LAN policy, and certificate/security
  decisions. `CalcNetworkExportApi` remains completed-file exchange only and
  cannot be reused for live TV control.
- IR remains the reliable power/control path when the TV's LAN API sleeps or Eco
  mode disables network wake. The app may combine one saved Vizio device's IR
  profile and paired SmartCast transport without confusing their capabilities.
- Many modern TV remotes use IR only for power/volume and use Bluetooth or RF
  for text, voice, pointer, or keyboard functions. IR documentation cannot
  reproduce a non-IR transport.
- Both supported PicoOS boards have Bluetooth-capable radios, and the official
  Pico examples include Classic and BLE HID keyboard device demos. A later
  OS-owned Bluetooth HID service can make the PicoCalc appear as a paired
  keyboard to TVs that accept one. This requires pairing UI, bond storage,
  reconnect/revoke behavior, radio coexistence, security policy, layout/locale
  mapping, and cleanup; apps must not own BTstack directly.
- Other TVs/streamers accept LAN text APIs. Roku's documented ECP, for example,
  defines literal UTF-8 keypresses when an on-screen keyboard is active, while
  also documenting current device-setting and third-party-platform policy
  restrictions. Vendor LAN support therefore needs a narrow per-vendor OS
  adapter, discovery/pairing/authentication, and explicit compatibility tests.
  The ABI 0.9 export and ABI 0.19 import tables are only for OS-owned Shared/SMB
  file exchange and must not be reinterpreted as raw sockets.

The remote app should present text entry only when the selected saved device has
a proven text-capable transport. It must not imply that every IR-controlled TV
can accept PicoCalc keyboard text.

## Staged delivery plan

### Stage 0 - settle the accessory and contract

- Confirm J702/J703 physical access and the exact mainboard revision.
- Prototype one fail-dark emitter on GP0; no IR receiver is in scope.
- Measure rail current, carrier accuracy, output-off safety, and range with
  standalone gated firmware before exposing a physical capability.
- Retain the host-tested provisional service semantics, but do not finalize or
  advertise any physical profile until the electrical proof.

### Stage 1 - host service and IR MVP

- [x] Implement the accessory broker and IR service state machines, simulator
  trace/capture fixtures, C ABI, C++ wrappers, and conformance app.
- [~] Implement raw database replay plus NEC, Samsung, Sony, RC5/RC6,
  Panasonic/Kaseikyo, and JVC.
- [~] Build the focus-first device list/editor, button pages, code-set test
  button, rename/delete confirmation, and atomic persistence.

The current MVP's two-capture learning flow is simulator scaffolding and is not
part of the production product. It also completes compact NEC/Samsung/Sony
SIRC12 encoding, four saved devices, corruption-checked atomic private
persistence, and obvious unavailable/test/new/save/navigation controls.
RC5/RC6, Panasonic/Kaseikyo, JVC, complete button pages, macro editing, and
rename/delete confirmation remain future app work.

### Stage 2 - database-backed universal remote

- Add the OS-mediated read-only content/import path and remove the product's
  dependence on the learn action.
- Add deterministic host conversion from a pinned, post-cutoff CC0 Flipper-IRDB
  subset with Vizio first, then expand reviewed IRP/Flipper records with
  provenance and license notices.
- Support brand/type/model search, code-set testing, and saving only the chosen
  device profile to private data.

### Stage 3 - difficult IR devices

- Add more decoded families based on failed real-device tests.
- Add stateful HVAC protocols and model-specific state UI.
- Add macros with bounded delays and explicit cancellation.

### Stage 4 - keyboard transports

- Add and validate the OS-owned Vizio SmartCast pairing, remote-key, and bounded
  ASCII text adapter for the user's home and lab TV models.
- Add OS-owned Bluetooth HID keyboard pairing and typing only if other real TVs
  accept it.
- Add only the vendor LAN adapters justified by the user's actual devices and
  current official interfaces/policies.

## Acceptance criteria

The feature is not ready merely because it compiles. Before calling it ready:

- both standard and Plus UF2 targets cross-build inside budgets;
- the service is absent when no accessory is configured;
- a fault, exit, cancellation, and watchdog reset all leave the emitter off;
- database carrier/timings replay within documented tolerances;
- representative 36/38/40/56 kHz equipment works at useful range;
- saved devices survive reboot and reject corrupt/truncated records;
- the pinned Vizio database subset has provenance and real-device checks;
- Bluetooth/LAN keyboard claims are recorded per tested TV/model and never
  generalized from simulator or compile-only results;
- results are logged separately for each compute-module target tested.

## Research references

Accessed 2026-11-04. These references are design inputs, not dependencies until
they are explicitly pinned in `dependencies.lock.json`.

- ClockworkPi PicoCalc mainboard v2.0 schematic:
  <https://github.com/clockworkpi/PicoCalc/blob/fdcfe2c87a56b6dbcd540e91de1161d483872af9/clockwork_Mainboard_V2.0_Schematic.pdf>
- Raspberry Pi Pico SDK GPIO, PWM, and PIO hardware APIs:
  <https://www.raspberrypi.com/documentation/pico-sdk/hardware.html>
- Raspberry Pi official Pico examples, including Bluetooth HID keyboards:
  <https://github.com/raspberrypi/pico-examples>
- Vishay TSAL6200 940 nm high-power emitter datasheet:
  <https://www.vishay.com/docs/81010/tsal6200.pdf>
- Adafruit high-power IR emitter product 5639:
  <https://www.adafruit.com/product/5639>
- Arduino-IRremote supported protocols and examples:
  <https://github.com/Arduino-IRremote/Arduino-IRremote>
- IRremoteESP8266 supported protocol/device matrix:
  <https://github.com/crankyoldgit/IRremoteESP8266/blob/master/SupportedProtocols.md>
- HARCToolbox IRP protocol database:
  <https://github.com/bengtmartensson/IrpTransmogrifier/blob/master/src/main/resources/IrpProtocols.xml>
- Maintained Flipper-IRDB fork and license notice:
  <https://github.com/Lucaslhm/Flipper-IRDB>
- Manufacturer-independent `irdb` database and license:
  <https://github.com/probonopd/irdb>
- Vizio V6-Series manual documenting SmartCast Mobile full-keyboard entry:
  <https://cdn.vizio.com/user-manual/PDF/2021/TV/2022_V6-Series-UM.pdf>
- Community-documented Vizio SmartCast pairing, remote-key, and ASCII codesets:
  <https://github.com/exiva/Vizio_SmartCast_API>
- Modern Vizio client reference describing batched ASCII codeset-0 entry:
  <https://github.com/raman325/vizaio>
- Roku External Control Protocol keyboard-character behavior and restrictions:
  <https://developer.roku.com/dev/docs/external-control-api>
