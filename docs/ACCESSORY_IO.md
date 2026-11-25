# PicoOS Accessory I/O Platform

2026-11-21 GPIO update: ABI0.27 adds app-scoped digital input/output and GP28
analog input through the accessory service. The explicit saved GPIO header
boot mode excludes W5500/PSRAM and restores leased pins to inputs on exit.
See [App GPIO](APP_GPIO.md) for the current contract, mapping and acceptance;
older statements below about no physical accessory endpoint predate this work.


Status: **ABI0.27 J703 GPIO/ADC adapter implemented; physical acceptance pending.**
GPIO mode exposes six logical signals through the resident broker. Generic typed
I2C/SPI remain host/simulator implementations with their separate physical-profile
gates; this GPIO addition does not activate arbitrary bus wiring. The historical
checkpoints below describe earlier stages. APP_GPIO.md is the current GPIO contract.


**2026-11-17 correction:** mainboard U301 PSRAM also occupies GP2-GP5/GP21,
with its own GP20 select. The old expansion plan omitted it. Follow
`MAINBOARD_PSRAM_PLAN.md` before enabling or fabricating accessories: exclusive
PSRAM/expansion use is accepted, and a PSRAM-aligned shared-SPI profile is the
preferred future wiring candidate. No shared physical profile is validated.

Implementation checkpoint: the new resident expansion coordinator and GP20
boot deselection now guard the existing SPI/I2C HALs. The ordinary profile stays
unknown, so neither can touch connector pins on a rejected request. Shared
device-lease/transaction semantics and the internal buffered bank are host-
tested. The 2026-11-18 private serial/PIO PSRAM driver also has host coverage;
it only admits an isolated memory transaction. Its foreground owner is now
constructed and bound to app start/restore without any automatic probing.
Driver/bank cleanup is integrated. ABI 0.21 now exposes the buffered service;
Windows has a logical provider and a separate restricted PSRAM kit permits
explicit isolated-profile admission. A separate private aligned W5500 HAL and
PSRAM handoff mode now have host coverage. The resident owner now accepts an
explicit private shared-driver mode; ordinary construction remains isolated.
Actual owner/bank/HAL tests cover busy Ethernet transactions, cleanup retry and
memory-fault isolation. The W5500 backend already uses the aligned HAL. A separate
`shared-psram` kit now instantiates both resident owners, with explicit volatile
PSRAM_SHARED admission and cleanup-safe revocation. Everyday sharing remains
disabled. Concurrent physical validation remains pending; see
`MAINBOARD_PSRAM_PLAN.md` and `PSRAM_TEST.md`.

## Purpose

PicoOS should support more than the first infrared accessory. Likely future
uses include sensors, external measurement tools, serial instruments, simple
switches and indicators, waveform-driven devices, and accessories not yet
designed. Those uses need one consistent ownership and safety model without
giving each application unrestricted control of RP2350 pins and peripherals.

The platform therefore has two layers:

1. an OS-owned accessory-I/O broker that discovers approved logical endpoints,
   validates bounded operations, allocates shared hardware, and guarantees safe
   cleanup; and
2. optional device-specific services and drivers, such as infrared transmit and
   capture, built on that broker when a semantic API is safer or easier to use.

Applications never depend on a board pin number, PIO instance, PWM slice, DMA
channel, I2C controller address, or connector reference. A board profile maps a
stable logical endpoint to the physical resources available on that particular
PicoOS target and PicoCalc revision.

This is a general accessory contract, not an IR contract. `IR_REMOTE.md`
describes the first proposed client and its additional carrier, database, and
fail-dark requirements.

## Design rules

- PicoOS retains ownership of all hardware and arbitrates conflicts centrally.
- Only endpoints approved by the active board/accessory profile are visible.
- An unavailable, occupied, or electrically unverified endpoint is absent; it
  is not exposed with a warning that applications may ignore.
- Endpoint identity and capabilities are stable logical values. Physical pins
  and peripheral allocation remain replaceable implementation details.
- Every value is explicitly bounded and checked for overflow before hardware is
  configured or an asynchronous job is accepted.
- The OS copies request data that must outlive a call. It never retains an
  application pointer for later DMA, interrupt, or asynchronous use.
- Returning from `calc_main`, a fault, cancellation, watchdog reset, or service
  teardown releases every lease and restores each endpoint to its declared safe
  state.
- Direct register access, unrestricted pin muxing, app-owned interrupts, and
  app-owned PIO/DMA are outside the public application contract.

## Endpoint model

An endpoint is an OS-defined connection that can be opened only in one of its
advertised modes. Its descriptor should contain:

- a stable logical endpoint ID and short user-facing name;
- the operation classes it supports;
- input/output voltage and logic constraints known to PicoOS;
- supported pull, drive, polarity, and safe-idle choices;
- numeric limits such as sample rate, baud rate, PWM range, transfer length,
  waveform duration, and queue depth;
- whether the endpoint is built in, physically detected, configured by the
  user, or only simulated;
- resource-conflict and exclusivity information expressed as capabilities, not
  RP2350 peripheral numbers; and
- a profile revision so diagnostic reports can identify the mapping in use.

The initial implementation may expose only one or two verified endpoints. The
descriptor format must still permit these operation classes to be added without
changing how an application discovers and leases an endpoint:

- digital input with optional edge/event capture;
- digital output with a mandatory safe-idle state;
- analog input where a physically routed ADC channel is approved;
- bounded PWM or pulse output;
- bounded timestamped waveform transmit and capture;
- OS-mediated UART transactions or streams;
- OS-mediated I2C controller transactions; and
- OS-mediated SPI controller transactions.

Not every endpoint supports every class. Bus operations expose validated bus
semantics, speeds, modes, addresses, chip-select identities, and transfer
limits—not arbitrary pin reassignment or controller registers. An endpoint
profile may further restrict I2C addresses or SPI/UART modes when it represents
a known accessory.

Power is descriptive by default. PicoOS may report an approved rail and its
measured/configured budget, but it must not claim switchable accessory power
unless the physical board provides a verified OS-controlled switch. High-current
loads require their own driver and electrical validation; GPIO is never treated
as an accessory power source.

## ABI 0.11 service shape

The optional application service is provisionally assigned to ABI 0.11 as
`CalcAccessoryIoApi`. Its C layout remains a version-0 candidate until one
physical profile is proven. The service provides:

1. endpoint enumeration and descriptor queries;
2. an exclusive, opaque lease opened for one advertised operation class;
3. bounded synchronous calls for small operations whose data is consumed during
   the call;
4. request/status/cancel/release jobs for timed, queued, captured, or otherwise
   long-running operations; and
5. diagnostic result codes that distinguish unavailable hardware, a resource
   conflict, an electrical/profile restriction, invalid data, timeout,
   cancellation, and device I/O failure.

Leases and job handles are app-scoped, opaque, nonzero values. A job may not
outlive its lease. Version 1 should allow one active foreground accessory job
unless measurements show that concurrency is useful and safe. Applications
must tolerate a valid endpoint becoming temporarily busy because display, SD,
audio, radio, or another resident service has priority.

For complex devices, PicoOS should prefer a higher-level service layered over
this broker. For example, the IR service accepts carrier-aware mark/space frames
and capture requests instead of making every remote app reconstruct PIO timing.
A future environmental-sensor driver may expose calibrated readings rather than
raw I2C transactions. The generic layer is reusable plumbing, not a reason to
discard useful device semantics.

## Resource and safety management

The resident resource manager must own pin mux, GPIO direction, pulls, drive
strength, IRQ routing, ADC, PWM, PIO state machines, DMA channels, timers, and
serial controllers used by accessories. Before granting a lease it must check
the active display, SD, audio, keyboard, radio, debug, and power configuration.

Each output endpoint has a profile-defined safe state established during boot
before applications can run. Cleanup must be idempotent and usable from normal
return, failed launch, fault recovery, cancellation, and watchdog preparation.
Timed-output policies must cap continuous active time and duty where a stuck or
malformed request could heat a component, draw excessive current, move an
actuator, or transmit indefinitely.

Accessory profiles are data/configuration owned by PicoOS, not app-supplied
authority. A future user-facing configuration screen may select among compiled
and validated profiles, but loading an arbitrary file from SD must not authorize
electrically unsafe pin mappings.

## RP2350-side expansion

The official PicoCalc material describes external SPI, I2C, and UART expansion,
but the exact connector access and safe signals depend on mainboard revision,
compute module, switch/mux state, and enclosure fit. PicoOS will use only signals
confirmed against the repository-pinned schematic and then measured on the
user's unit.

The pinned mainboard v2.0 schematic shows that J703 groups the following
alternate-function-capable signals. They also connect to onboard devices;
hardware-function labels do not establish free or compatible bus ownership:

| J703 pin | RP2350 signal | Relevant hardware functions |
|---:|---|---|
| 1 | `3V3_OUT` | Accessory logic supply candidate; current budget unverified |
| 2 | `GP2` | SPI0 SCK; I2C1 SDA |
| 3 | `GP3` | SPI0 TX/MOSI; I2C1 SCL |
| 4 | `GP4` | SPI0 RX/MISO; I2C0 SDA |
| 5 | `GP5` | SPI0 CSn; I2C0 SCL |
| 6 | `GP21` | SPI0 CSn; I2C0 SCL |
| 7 | `GP28` | SPI1 RX; I2C0 SDA; ADC-capable GPIO |
| 8 | `GND` | Common reference |

The existing dormant profiles use this grouping (not a coexistence guarantee):

- **Accessory SPI, existing HAL:** GP2 SCK, GP3 MOSI, GP4 MISO, and GP5 chip
  select. GP21 is the onboard memory clock, not an unconditionally spare select.
- **Accessory I2C:** GP28 SDA and GP21 SCL on I2C0. This is physically separate
  from the four primary SPI signals and from the keyboard's GP6/GP7 I2C1 bus.
- **Alternate I2C:** GP4 SDA and GP5 SCL on I2C0 may be offered by a profile
  only while the accessory SPI profile is inactive, because those pins overlap.

These are board-profile candidates, not app-visible pin assignments. All share
wires with mainboard PSRAM. Preferred future SPI is SCK21/MOSI2/MISO3/CS5,
with PSRAM CS20 and W5500 reset28/INT disconnected. This aligns the devices on
one serial bus but still needs new implementation and electrical acceptance.
Start with exclusive J703 ownership for a PSRAM allocation; permit shared
device leases only for a proven physical profile. SPI/I2C coexistence is not
implied. See `MAINBOARD_PSRAM_PLAN.md` for physical-presence and lifecycle rules.

Hardware-controller identity still matters inside PicoOS. The SD card already
uses SPI0 on GP16-GP19, even though J703's SPI-capable pins are physically
separate. Enabling the SPI0 input function on both GP4 and GP16 would combine
those inputs inside the peripheral, so PicoOS does not remux, pause, or share
the mounted SD controller.

The implemented internal transport instead drives GP2/GP3/GP4 through an
independent PIO SPI mode-0 master and owns GP5 as ordinary active-low GPIO chip
select. It dynamically claims one free PIO state machine and the two-instruction
program space rather than reserving a particular PIO block; if those resources
are unavailable, initialization fails without disturbing their existing owner.
Version 0 accepts 100 kHz through 20 MHz, transfers 8-bit MSB-first full duplex,
limits one call to 4 KiB and one selected transaction to 65,535 bytes, times out
a stalled transfer, raises chip select on abort, and returns the four bus pins to
safe GPIO state on shutdown. Its hardware-independent transaction model is
host-tested and the HAL cross-builds for both targets. It remains firmware-
internal and absent from application capability discovery until the broker and
physical validation are complete.

This transport does not consume the deferred Plus module's QMI PSRAM capacity
or bus. Mainboard U301 is a different serial PSRAM and DOES share expansion
pins. It needs explicit deselection and central ownership even when unused.
Wi-Fi also uses PIO, so dynamic allocation is still required, but the accessory
driver will report unavailable rather than displace an existing state-machine
owner. I2C0 is currently unused by resident hardware, while the keyboard is on
I2C1, making the GP28/GP21 I2C0 pair the preferred initial I2C route.

The current transmitter-only IR investigation identifies GP0 at J702 as the
candidate gate signal, plus 3V3_OUT and ground. They are not yet general-purpose
public endpoints and are not approved wiring instructions. Stage 0 must confirm
connector parts and access, continuity, mux isolation, logic levels, rail
behavior, and coexistence with both supported compute modules. Other connector
signals require the same process before a profile may advertise them.

GP28 is not reserved by the transmitter-only IR profile. It remains part of the
preferred GP28/GP21 I2C0 pair or a separately validated W5500 auxiliary profile.

Sharing a serial bus with a resident peripheral is not automatically safe. A
candidate must account for electrical loading, voltage, pull-ups, clock speed,
address or chip-select collisions, transaction latency, and recovery when an
external device holds a line. The broker may reserve an entire bus or reject a
device even when its pins appear on a connector.

## Keyboard-controller I/O

The keyboard/power controller is a separate STM32F103R8T6 connected to the
RP2350 over I2C. With the stock ClockworkPi firmware, the PicoOS-visible protocol
provides key events, keyboard-backlight control, and battery state. It does not
provide a documented general GPIO, ADC, PWM, UART, I2C-bridge, or SPI-bridge
service.

Consequently, spare-looking STM32 pins are **not** part of the PicoOS accessory
platform. Using them would require all of the following:

- verified physical routing and electrical limits on the exact keyboard board;
- a custom keyboard-controller firmware and a safe way to flash and recover it;
- version/capability discovery so incompatible controllers are never confused;
- namespaced, bounded I2C commands that preserve keyboard, power, battery, and
  backlight behavior; and
- separate simulator, fault, upgrade, and physical regression testing.

That work is now a planned optional extension. Pre-final protocol compatibility
is not a design constraint: the extended controller and PicoOS driver may use a
clean replacement protocol, and all in-repository consumers will move together.
A known-good factory image and proven recovery route remain mandatory, but
continued stock-protocol support is only a bootstrap convenience. An extended
controller appears to applications only as another OS-owned logical endpoint;
applications never address the STM32 or its pin numbers directly.

The existing RP2350-to-keyboard I2C wires also must not be described as a free
external expansion bus. External sharing is allowed only if a physically
accessible connector and the complete electrical/protocol conditions are
verified. Until then, PicoOS reserves that bus for keyboard and power control.

### Planned optional STM32 extension

`STM32_FIRMWARE_PLAN.md` is the canonical, once-through implementation and
validation plan for this controller image. The accessory-relevant summary is:

1. On a short power-button press, deliver an explicit power event and assert a
   verified wake path. Normal PicoOS shutdown becomes a protected, coordinated
   RTC-retaining soft-off; preserve a deliberate true PMU shutdown plus
   unconditional safety/low-battery shutdown.
2. Present only physically verified, externally reachable, otherwise-unused
   STM32 signals as a small remote GPIO expander over the existing private I2C
   link.
3. Replace the lossy stock key-event transport with sequenced press/release
   events, modifier and held-key snapshots, overflow/resynchronization state,
   and matrix/rollover diagnostics. Matrix scanning and debounce remain in the
   STM32; repeat, sticky modifiers, text translation, shortcuts, and game policy
   remain in PicoOS.
4. Add the board-management services required by the same controller release:
   retained RTC read/set/validity, protected shutdown prepare/commit, richer PMU
   telemetry, backlight fail-safe behavior, headphone state, wake/reset causes,
   and bounded diagnostics. Scheduled/alarm-driven wake is explicitly excluded.

The extension protocol must begin with firmware-version and capability
discovery. Its GPIO commands must use fixed logical channel IDs rather than
STM32 port/pin numbers and provide only bounded configuration, input reads,
atomic output set/clear, latched edge status, and an explicit wake mask. Each
allowlisted channel declares supported direction, pulls, polarity, electrical
limits, and a boot/sleep/fault safe state. Pins used by the keyboard matrix,
PMU, charging, backlights, headphone detection, host I2C, programming/debug,
USB, or controller recovery are permanently unavailable.

PicoOS maps a discovered channel through the existing accessory broker and
retains lease, conflict, and cleanup ownership. Stock controllers simply
advertise no such endpoint. The initial extension is low-rate GPIO for buttons,
switches, LEDs through suitable current limiting, accessory presence, and wake
inputs; it is not a substitute for RP2350 SPI, I2C, UART, PWM, waveform, or
high-rate sampling services. External loads must not be powered directly from
an STM32 GPIO, and outputs must not remain active merely because the RP2350 is
asleep or off.

Before an extended image is distributed, preserve the exact factory image and
installed version, prove the official DIP-switch/USB recovery procedure, build
and reflash an unmodified pinned upstream image, and maintain a separately
versioned recovery binary. Regression testing must cover every key and state,
power short/long press, wake, charging, battery reporting, both backlights,
headphone detection, USB/programming recovery, I2C loss, invalid commands,
reset during an active GPIO lease, and safe output restoration. Physical
continuity, voltage, idle level, leakage, and sleep-current measurements decide
which channels—if any—are enabled on each mainboard revision.

## Planned initial accessory profiles

Only two physical accessories are currently planned. Neither requires SPI and
I2C at the same time:

1. **Infrared transmit:** the GP0 fail-dark emitter proposal in `IR_REMOTE.md`;
   the user's accessory has no receiver.
2. **WIZnet WIZ850io/W5500 Ethernet:** an OS-owned network adapter using J703.
   The existing dormant HAL uses SCK2/MOSI3/MISO4/CS5. The preferred future
   PSRAM-aligned profile is SCK21/MOSI2/MISO3/CS5/reset28, with INT disconnected.
   The old GP21 reset proposal conflicts with memory clock and is superseded
   for new PicoCalc adapter planning. See `W5500.md` and `MAINBOARD_PSRAM_PLAN.md`.

The provisional module selection is WIZnet's WIZ850io. The W5500 is a 3.3 V hardwired TCP/IP Ethernet controller with an SPI mode 0/3
host interface, internal packet buffers, and up to eight hardware sockets. A
specific module is preferable to a bare chip because the module can include the
RJ45 magnetics, clock, passives, and reset support. Module input voltage,
3.3 V current demand, physical fit, reset/interrupt behavior, and connector
wiring must be checked before selecting one; J703's `3V3_OUT` is not assumed to
have enough unmeasured margin.

The project-owned device/TCP driver, fake-chip tests, private PIO-SPI adapter,
and dormant firmware ABI backend are now implemented and cross-build on both
targets. The WIZ850io selection remains provisional until fit and power are
measured. See `W5500.md` for exact behavior and gates.

The Ethernet profile does not expose W5500 registers or hardware-socket
allocation directly to ordinary applications. PicoOS owns the SPI driver,
MAC/network configuration, link state, socket allocation, retries, and cleanup.
ABI 0.12's bounded `CalcTcpStreamApi` is the diagnostic semantic service used by
TCP Terminal; it exposes one opaque client stream rather than the controller.
SMB import/export remains a separate OS-owned file service. The current
Wi-Fi/lwIP SMB route remains the implemented build proof; adapting SMB to W5500
hardware sockets is a separate resident-backend task and does not change
`CalcNetworkExportApi` or `CalcNetworkImportApi`. See `TCP_TERMINAL.md`.

Profile exclusivity is acceptable, including PSRAM versus physical expansion
(user decision 2026-11-17). The revised W5500 candidate uses GP21 for shared
clock and GP28 for reset, excluding the preferred I2C pair. Poll interrupts.
Only approved electrical profiles may later share PSRAM/SPI transactions;
lease absence is not evidence that an attached accessory is electrically idle.
GP0-only IR has no PSRAM pin overlap but retains its own mux/power/PIO gates.

## Simulator and development without hardware

The host simulator should model endpoint descriptors, leases, conflicts, safe
states, and deterministic jobs before physical capability is advertised. Test
profiles should support digital changes, serial responses, waveform fixtures,
timeouts, malformed/oversized input, cancellation, disconnection, and injected
I/O failures. Trace output must make it possible to verify ordering and cleanup.

A small accessory conformance app should enumerate endpoints, display limits,
exercise only the selected safe test mode, cancel jobs, and confirm cleanup. It
is a diagnostic, not permission for ordinary applications to bypass semantic
services.

Host success proves the contract and app workflow only. Firmware cross-builds
prove integration and budgets only. An endpoint remains absent from normal
device capability discovery until its board target and accessory circuit pass
the physical checks recorded in `HARDWARE_TEST.md` and this document.

## Staged delivery

### Stage 0 - inventory and electrical proof

- Inventory physically reachable candidate signals on the user's exact
  mainboard and both compute-module mappings.
- Define one minimal profile for the first accessory without claiming that every
  candidate pin is safe or available.
- Verify the J703 GP2/GP3/GP4/GP5 SPI group and GP28/GP21 I2C0 pair, including
  the SD/SPI0 controller conflict and U301 PSRAM wiring. Evaluate the revised
  SCK21/MOSI2/MISO3/CS5 SPI profile before new adapter construction.
  Transmitter-only IR does not consume GP28.
- Prototype with standalone gated diagnostics and measure logic levels, current,
  timing, idle/reset behavior, bus recovery, and conflicts.
- Keep the stock keyboard-controller firmware unchanged during base bring-up;
  do not flash the optional extension until stock recovery is physically proven.

### Stage 1 - host contract

- [x] Settle endpoint descriptors, leases, jobs, limits, and error behavior for
  the diagnostic and waveform foundation.
- [x] Implement the simulator backend, deterministic fixtures, cleanup tests, C
  table, C++ wrapper, and conformance app.
- [x] Layer the IR-specific host service over hidden broker endpoints as the
  first client.
- [x] Add typed, bounded I2C and SPI limit/transaction payloads, C/C++ wrappers,
  deterministic simulator devices, invalid-request checks, and conformance-app
  coverage. UART remains a later operation class.
- [x] Define the bounded ABI 0.12 TCP client-stream contract, real host backend,
  and TCP Terminal workflow independently of the physical W5500 driver.

### Stage 2 - internal firmware broker

- [~] Mainboard-PSRAM/expansion coordinator, early GP20 deselection and guarded
  legacy SPI/I2C HALs implemented; host tests exercise the real adapters with
  fake peripherals. Internal buffered bank, private driver and foreground
  lifecycle, public ABI/emulator and restricted isolated admission are integrated.
  Production profile UI and aligned W5500 transport remain pending under
  `MAINBOARD_PSRAM_PLAN.md`. No physical gate is closed.
- [~] The generic GP28/GP21 I2C0 HAL and the existing GP2/GP3/GP4/GP5 PIO-SPI
  HAL now consume the ABI 0.18 transaction records and restore safe pin states.
  Device endpoint advertisement and live central arbitration remain locked
  pending physical validation.
- [x] Cross-build the common fixed-memory broker and IR state machines for both
  targets; this is compile/link proof only, not a hardware backend.
- [x] Keep normal firmware capability absent until physical validation passes.

### Stage 3 - validated profiles and additional accessories

- Enable only the endpoint/profile combinations proven on each board target.
- Add buses and operation classes in response to real accessories and tests.
- Add higher-level drivers where raw transactions would duplicate complex or
  safety-critical behavior in every app.
- [~] The W5500 device engine, OS-owned TCP backend, and PIO-SPI binding are
  implemented and cross-build. Static settings, resident diagnostics, and the
  gated activation/API path are also implemented. Add and validate hardware
  reset, then enable the profile only after the common SPI endpoint, WIZ850io
  power/fit, and live TCP behavior are proven; never expose registers or
  hardware-socket allocation.

### Stage 4 - optional keyboard-controller extension

- Treat `STM32_FIRMWARE_PLAN.md` as the complete scope and acceptance contract;
  do not implement the controller piecemeal or add scheduled wake.
- Inventory the exact upstream keyboard source, installed BIOS version,
  externally routed STM32 signals, and the candidate RP2350 wake path.
- Prove backup, stock rebuild, flash, and recovery before functional changes.
- Specify and host-test a clean namespaced version/capability, sequenced key,
  held-state/resynchronization, protected power, RTC, telemetry, backlight,
  headphone, diagnostics, wake, and allowlisted GPIO protocol.
- Add a private PicoOS controller driver and map only verified channels into the
  existing logical accessory broker; never expose STM32 pin numbers to apps.
- Measure sleep/wake behavior and run the complete keyboard, PMU, charging,
  backlight, fault, and safe-state regression matrix before enabling anything.

## Acceptance gates

The accessory platform is not ready merely because it compiles. Before any
physical endpoint is advertised:

- its board revision, connector, mapping, voltage, current, and safe state are
  recorded;
- conflicts with all resident peripherals are tested;
- invalid, oversized, cancelled, faulted, and watchdog paths restore safety;
- disconnects and held bus lines recover without breaking the keyboard, SD,
  display, audio, radio, or launcher;
- the simulator and device use equivalent bounds and lifecycle behavior;
- standard and Plus results are logged separately; and
- no result from host simulation or a cross-build is mislabeled as physical
  hardware validation.

## Reference notes

### Deferred accessory identification EEPROM (2026-11-23)

The user approves the idea for future accessories, not implementation now.
A small SPI EEPROM could hold a module type, revision and integrity check,
sharing the accessory SPI data/clock lines with its own chip select. GP4 on
J703 pin 4 is a candidate extra select in the current single-bit SPI arrangement;
it also serves PSRAM quad IO2, so this is not an approved quad-PSRAM pin mapping.
Reserve no pin and make no electrical acceptance claim until the module and bus
contract are designed and verified. Existing modules need no EEPROM retrofit.
Apps can declare their expected peripheral; that declaration alone does not
prove which hardware is attached.

Accessed 2026-11-04. These are design inputs, not build dependencies.

- ClockworkPi PicoCalc repository and expansion overview:
  <https://github.com/clockworkpi/PicoCalc>
- Repository-pinned mainboard v2.0 schematic:
  <https://github.com/clockworkpi/PicoCalc/blob/fdcfe2c87a56b6dbcd540e91de1161d483872af9/clockwork_Mainboard_V2.0_Schematic.pdf>
- ClockworkPi keyboard-controller development procedure, showing that modifying
  the STM32 requires a separate keyboard-firmware flash workflow:
  <https://github.com/clockworkpi/PicoCalc/wiki/Setting-Up-Arduino-Development-for-PicoCalc-keyboard>
- Raspberry Pi Pico SDK hardware APIs:
  <https://www.raspberrypi.com/documentation/pico-sdk/hardware.html>
- WIZnet W5500 official datasheet and product documentation:
  <https://docs.wiznet.io/Product/Chip/Ethernet/W5500/datasheet>

