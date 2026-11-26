# PicoCalc Hardware Contract

2026-11-23 exact-unit observation: the user's CPI2.0 mainboard carries
CKS32F103RBT6 (128KiB flash,20KiB SRAM), not the assumed STM32F103R8T6.
Pinned schematic U201 labels CKS32F103Rx. Full factory backup/restore readback
matches; custom resident now explicitly targets CKS RB while retaining its
lower64KiB update layout. See STM32_RECOVERY.md and the CKS controller proof.

2026-11-21 GPIO update: ABI0.27 adds app-scoped digital input/output and GP28
analog input through the accessory service. The explicit saved GPIO header
boot mode excludes W5500/PSRAM and restores leased pins to inputs on exit.
See [App GPIO](APP_GPIO.md) for the current contract, mapping and acceptance;
older statements below about no physical accessory endpoint predate this work.


Status: **Cross-build verified; physical hardware validation pending.**

Current development and acceptance target: **standard Raspberry Pi Pico 2 W**.
Pimoroni Pico Plus 2 W work is deferred by user decision on 2026-11-15. Its
board details below are retained reference; current bundles omit its UF2 and
new changes are not routinely verified against it.

This document records the board wiring and peripheral protocols used by PicoOS.
It prevents future sessions from silently substituting pin mappings from
unrelated PicoCalc variants.

Controller development2026-11-20 now starts from the pinned stock source. The
first candidate preserves stock PMU/charging/rail behavior and exposes a separate
read-only key-state extension. No controller flashing or new power/RTC/low-rate
GPIO admission has occurred. See `STM32_STOCK_ROADMAP.md` and `STM32_RECOVERY.md`.

The2026-11-21 RTC candidate now contains actual F103 LSE/RTC/backup-register
access, but is uninstalled. Oscillator/drift/reset retention still need physical
acceptance; normal stock shutdown is unchanged and does not promise retained
time. Optional controller GPIO has no approved physical channels; the reserved
pin inventory is in `STM32_GPIO_INVENTORY.md`.

Direct compute-module USB testing uses **removed batteries** because of reported
overcharging through that power path. Battery/charging tests must instead use
the mainboard USB-C or batteries alone, with Pico USB disconnected. See
`HARDWARE_TEST.md` for the evidence, power-off handling and current procedure.

## Authoritative reference

- Upstream: `https://github.com/clockworkpi/PicoCalc`
- Pinned commit: `fdcfe2c87a56b6dbcd540e91de1161d483872af9`
- Reference archive SHA-256:
  `5AE60EAE3C7EE36E2BA82556A920E14349B400F7A96B9295492F58AAB788DC57`
- Board schematic: `clockwork_Mainboard_V2.0_Schematic.pdf`
- LCD controller specification: `ST7365P_SPEC_V1.0.pdf`
- Reference implementations consulted:
  `Code/picocalc_helloworld`, `Code/picocalc_kbd_tester`, and
  `Code/pico_multi_booter`.
- Pico Plus 2 W product reference:
  `https://shop.pimoroni.com/products/pimoroni-pico-plus-2-w`

The upstream code is a hardware reference, not a PicoOS build dependency.
PicoOS contains its own small drivers and does not require the upstream
repository to compile.

## Compute-module connections

| Peripheral | Controller | Signals |
|---|---|---|
| 320x320 LCD | SPI1 | SCK GP10, MOSI GP11, MISO GP12, CS GP13, DC GP14, reset GP15 |
| Keyboard/power MCU | I2C1, address `0x1F` | SDA GP6, SCL GP7 |
| microSD card | SPI0 | MISO GP16, CS GP17, SCK GP18, MOSI GP19 |
| Mainboard 8 MiB PSRAM (U301) | Serial GPIO/PIO; not currently used by PicoOS | CS GP20, SCK GP21, SI GP2, SO GP3; quad IO2 GP4, IO3 GP5 |
| Audio | PWM | left GP26, right GP27 |

The LCD driver uses 12.5 MHz SPI writes and a bounded 1 us CS high pause between
transactions. The ST7365P specification requires at least 66 ns per write clock
and 40 ns CS high. The first physical test exposed too-short CS pulses on
RP2350; slower SPI alone did not fix them. See `LCD_DIAGNOSTIC.md` for the
controlled pixel-readback/visible-pattern proof. DMA remains enabled in the OS.

These Pico-footprint signals are common to both supported firmware targets.
PicoOS has one source tree, but board flash, PSRAM, and radio configuration
require separate UF2 builds:

| PicoOS target | Pico SDK board | Module flash | Module PSRAM (not mainboard U301) | Bundle UF2 |
|---|---|---:|---:|---|
| Standard Pico 2 W | `pico2_w` | 4 MiB | none | `picoos-pico2w.uf2` |
| Pimoroni Pico Plus 2 W (PIM726) | `pimoroni_pico_plus2_w_rp2350` | 16 MiB | 8 MiB | `picoos-pico-plus2w.uf2` |

Both module choices sit above the PicoCalc mainboard's separate 8 MiB serial
PSRAM. The standard row's "none" means no PSRAM on the Pico module, not no
PSRAM in the assembled Calc. Mainboard U301 is not memory-mapped or supported
by the current pointer-based external-memory service. Its pins overlap J703.
R302 pulls its GP20 select high through 10 kohm to 3V3_OUT; U301 power is ALDO2.
See `MAINBOARD_PSRAM_PLAN.md` for rail/startup checks, exclusive ownership and
the proposed buffered-memory service. No mainboard memory driver is enabled.
The software foundation now drives GP20 high before enabling its output during
normal board startup, without probing or clocking the chip. Logical ownership
guards the dormant accessory HALs, but physical rail timing and simultaneous
PSRAM/W5500 operation remain unverified.

The Plus specifications and wireless/PSRAM pin definitions come from Pimoroni's
product documentation and the board header in the pinned Pico SDK. The Plus
firmware initializes its defined PSRAM and reports the available byte count over
USB. The portable `.capp` v0 profile does not assume PSRAM and stays within the
standard board's first 4 MiB flash layout; the extra memory is not yet exposed
to applications.

Both modules include the CYW43439 Wi-Fi/Bluetooth radio. Production PicoOS now
uses Wi-Fi for time and gated network services. Bluetooth remains disabled, but
its OS-owned Classic/LE architecture, pairing/bond policy, fixed flash region,
profile boundaries, and coexistence gates are defined in `BLUETOOTH.md`.
Applications will not receive raw controller access.

## Wall clock

The standard PicoCalc mainboard and either supported compute module do not expose
a dedicated, battery-backed calendar RTC to PicoOS. The RP2350 has an always-on timer, but it
must not be treated as retaining correct wall time after the compute module
loses all power.

The launcher reserves the lower-right corner for `HH:MM`. The desktop simulator
uses the host clock. Device firmware will show `--:--` until the time is set,
then maintain time using the RP2350 timer while powered. The intended automatic
source is NTP over the compute module's Wi-Fi, with manual time and timezone
settings as a fallback.

Settings' UTC offset changes presentation only: it does not rewrite the timer,
mark synchronized time as manual, or make unknown time known. Network updates
apply UTC using the clock's current offset, including a change made while a
reply was queued. Offsets are fixed values, not automatic daylight-saving rules.
The simulator uses Windows UTC with the launcher's saved offset; a fresh launcher
seeds its offset from Windows, while standalone app runs follow the host offset.
Negative sub-hour offsets display their sign correctly (for example UTC-00:30).
See `../proofs/CLOCK_TIMEZONE_2026-11-16.md` for host/device evidence and limits.

The planned custom STM32 controller image adds RTC retention during normal
PicoOS soft-off without claiming an independently battery-backed clock. The
fitted 32.768 kHz crystal can run the STM32 RTC while DCDC1/MCU_3V3 remains on
and `PICO_EN` removes compute-module power. True AXP2101 shutdown and battery
removal still lose time because STM32 VBAT is tied to the switchable MCU_3V3
rail and the PMIC VRTC/VBACKUP outputs are not connected to it. The complete
plan and physical gates are in `STM32_FIRMWARE_PLAN.md`; scheduled wake is
explicitly outside its scope.

## Keyboard MCU protocol

The ClockworkPi reference uses a 10 kHz I2C bus. A register is selected by a
one-byte write, followed by a two-byte little-endian response after a short
processing delay.

| Register | Purpose |
|---|---|
| `0x09` | Key event. Low response byte is state; high byte is key code. |
| `0x0A` | Keyboard backlight. Write command is `0x8A, brightness`. |
| `0x0B` | Battery state. High response byte contains percent and charging bit. |
| `0x13` | Controller 53540113 qualified battery report. Low byte echoes the register. High byte is 0–100 with bit 7 indicating active charging, or exactly 0x7D (absent), 0x7E (estimating), or 0x7F (unavailable). |

The qualified report discards its history on battery insertion, removal or gauge watchdog IRQ.
Two awake samples five seconds apart must agree within two percentage points before publishing.
For a raw 0–1% only, a failed voltage check or a reading of at least 4.0 V withholds the estimate.
This is a display plausibility rule chosen for the observed reinsertion failure. It does not
calculate capacity, identify a cell model, or participate in charging or cutoff decisions.
The factory register on its own cannot distinguish a missing pack from a discharged one.

Observed key states in the official reference are `1` for press, `2` for held
or modifier-down, and `3` for release or modifier-up. Unknown states must be
preserved rather than guessed away.

PicoOS does not treat the controller's one HOLD transition as typematic input.
The resident policy owns repeat timing, sticky Shift/Alt, and complete down/up
delivery so firmware and simulator behave consistently. See `KEYBOARD.md`.

The controller is a separate STM32F103R8T6. The stock protocol above does not
document general GPIO, ADC, PWM, UART, I2C-bridge, or SPI-bridge access. Spare
controller pins therefore are not available to PicoOS applications. A planned,
optional, separately recoverable controller firmware may later provide an
RP2350 wake signal and a strictly allowlisted low-rate GPIO-expander protocol.
It requires verified physical routing, protocol version/capability discovery,
safe-state ownership, and regression testing of keyboard, power, charging,
battery, backlight, and recovery behavior. Pre-final protocol compatibility is
not a constraint: PicoOS may require the extended image after its recovery and
regression gates pass. A known-good factory image remains preserved for
recovery. The complete proposal and gates are in `ACCESSORY_IO.md`.
The coordinated controller implementation, including keyboard, power, RTC,
telemetry, backlight, headphone, diagnostics, and recovery, is specified in
`STM32_FIRMWARE_PLAN.md`.

The I2C1 connection to the controller is also reserved for keyboard and power
control. It is not treated as a free external bus unless a future hardware
inspection proves a physically accessible connection and safe electrical,
address, clock, loading, and bus-recovery behavior.

## Accessory and expansion I/O

PicoOS may support sensors, instruments, serial peripherals, waveform devices,
and other accessories through the OS-owned logical endpoint model in
`ACCESSORY_IO.md`. Applications do not receive raw pins or peripheral blocks.
The active board/accessory profile maps verified endpoints to hardware and the
resident resource manager protects display, SD, audio, keyboard, radio, and
debug ownership.

The pinned mainboard v2.0 schematic exposes this deliberate J703 grouping:

| Pin | Signal | Intended accessory-bus capability |
|---:|---|---|
| 1 | `3V3_OUT` | Candidate 3.3 V logic supply |
| 2 | `GP2` | SPI0 SCK / I2C1 SDA |
| 3 | `GP3` | SPI0 MOSI / I2C1 SCL |
| 4 | `GP4` | SPI0 MISO / I2C0 SDA |
| 5 | `GP5` | SPI0 CS / I2C0 SCL |
| 6 | `GP21` | Additional SPI0 CS / I2C0 SCL |
| 7 | `GP28` | SPI1 RX / I2C0 SDA / ADC-capable GPIO |
| 8 | `GND` | Common reference |

The implemented dormant accessory SPI profile uses GP2/GP3/GP4/GP5 and the
candidate I2C0 profile uses GP28/GP21. Both overlap mainboard PSRAM wiring;
neither is a free bus merely because its pins are exposed. The alternate
GP4/GP5 I2C0 pair also overlaps U301. These assignments remain internal and
physically gated; applications see logical endpoints.

The 2026-11-17 preferred future SPI profile instead aligns with serial PSRAM:
SCK GP21, MOSI GP2, MISO GP3, external CS GP5, and W5500 reset GP28 with INT
unconnected. This is a design candidate, NOT the current driver's wiring or
approved construction instructions. See `MAINBOARD_PSRAM_PLAN.md`; initial
memory/accessory use may be exclusive. GP21 cannot double as reset while used
as the memory clock. Unknown attached hardware must not be presumed inactive.

The signal grouping does not remove controller conflicts. The SD card already
uses hardware SPI0 on GP16-GP19; configuring GP4 as a second SPI0 receive input
would combine it with GP16 inside the peripheral. PicoOS therefore implements
the J703 GP2/GP3/GP4 path as an independent bounded PIO SPI mode-0 master and
keeps GP5 as its OS-owned chip select. The driver dynamically claims a free PIO
state machine/program slot, never remuxes the mounted SD controller, and leaves
the pins safe when unavailable or shut down. This HAL and its host transaction
model build for both targets, but the production PIO/J703 path remains internal
and physically unvalidated. A separate original-RP2040 hardware-SPI lab has
proven the shared W5500 register/TCP driver, GP21 reset, 100 Mb/s link, and an
exact TCP PING/PONG against a real W5500 Lite; it does not validate this PIO HAL
or PicoCalc electrical integration. See `W5500.md`.
I2C0 is not currently used by resident hardware; the keyboard uses I2C1 on
GP6/GP7. The user's transmitter-only IR profile does not consume GP28, so it
does not create an IR/I2C pin conflict.

ABI 0.18 now has typed logical I2C/SPI transactions and the simulator exposes
virtual bus devices. Firmware contains dormant adapters for GP28/GP21 I2C0 and
the existing PIO SPI transport. Neither J703 endpoint is advertised on device:
cross-building these adapters does not validate pull-ups, rail margin, bus
recovery, connector continuity, or electrical coexistence.

The Plus module's PSRAM uses the RP2350 QMI/XIP interface, not PIO, so that
particular memory bus is separate. This does NOT apply to the PicoCalc's U301
serial PSRAM, whose wires overlap expansion. The current accessory HAL uses
one dynamically allocated PIO state machine and a two-instruction program while
initialized; if Wi-Fi or another resident PIO client leaves no compatible free
resource, the accessory endpoint stays unavailable rather than stealing it.

GP0 at J702 remains the proposed transmitter-only IR signal; no receiver or
capture pin is planned. All J702/J703 mappings are
provisional research results, not public endpoints or wiring instructions.
Exact board revision, connector access, continuity, mux state, 3.3 V electrical
limits, rail behavior, enclosure fit, and both compute-module targets require
physical validation before normal firmware may advertise them. `IR_REMOTE.md`
records the IR-specific circuit and waveform gates.

## Hardware validation rule

A driver may be described as implemented and cross-built without hardware.
Milestones such as “display integrated” or “keyboard integrated” are complete
only after the behavior is exercised on a physical PicoCalc and the result is
recorded in `PROJECT_TRACKER.md`.
