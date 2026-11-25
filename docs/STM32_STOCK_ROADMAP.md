# Stock-derived controller: Wednesday demo target

Current superseding candidate: build0x53540106/protocol1.3, one resident-updater
plus stock-derived application installation. General Settings/power-button
shutdown handoff is now implemented; [Monday installation](MONDAY_INSTALLATION.md)
is the grouped acceptance plan. Earlier build53540105 checkpoints below are
historical. No controller image has been installed or physically accepted.

Decision2026-11-20: user requests a working modified stock controller by end of
Wednesday2026-11-25 for a demo to their brother. Aim for reliable key-state
reporting, graceful shutdown and retained time; defer anything not proven safe.
This is a target, not a claim that hardware validation can be skipped or that all
features will fit the available physical-test time. Never use the brother's Calc
as the development unit. Preserve the accepted user-facing PicoOS controls.

## Implementation direction

Use the downloaded/pinned ClockworkPi stock source, not a board-support rewrite.
Active fork: `controller/stock/picocalc_keyboard`, provenance `upstream.json`.
Retain the stock register interface and append the bounded private protocol for
new capabilities. Reuse tested portable controller logic where useful. This
supersedes the old plan to replace the register interface wholesale and ship
every controller feature in one first image. Existing custom models/isolated
backlight proof remain useful reference; they are not the active board firmware.

The ordinary RP2350 firmware/apps keep their input and backlight contracts.
No new STM32 firmware is needed for keyboard/LCD brightness; those already work.

## Milestones in order

Latest implementation checkpoint2026-11-21: combined build53540105 now includes
stock-board soft-off and STOP/wake sequencing. RTC and power are independently
admitted until controller reset; the same image supports grouped acceptance
without another controller flash per feature. RP launcher-only shutdown binds
actual settings/service/file/SD cleanup and pauses background maintenance.
General app/power-button shutdown UI is still separate software work. Factory
recovery, RTC, PC9 wake, current and charging observations remain mandatory
before enabling these physical actions. See `SHUTDOWN_SERVICE.md` and
`../proofs/POWER_BLUETOOTH_2026-11-21.md`; older sizes below are historical.

### 2026-11-21 amendment: minimize case opening before first installation

The user reports that changing the loader switches requires disassembly and
reassembly. Do not plan a controller reflash for each individual feature/test.
Complete host checks first, batch physical acceptance, and investigate the
Pico-driven update route below **before** asking for the first custom install.
The milestones below describe feature admission, not a mandatory sequence of
different binaries or repeated factory restores after every successful check.

User clarification: closed-case updating does not relax the batching requirement.
Prepare one coherent candidate and a short combined acceptance session covering
ordinary input/modifiers, both backlights, RTC and any implemented power/update
features. Complete software fault checks beforehand; keep unproven power actions
disabled. Use existing stock baseline evidence where applicable. Ask for a
combined report rather than a separate response for each key or setting. Only
split a sequence when an observed result is needed before safely proceeding.
Declare the batch's completion criteria up front; optional additions must not
continually move the everyday-use finish line. Follow the repository-wide
batched acceptance rule in `../AGENTS.md`.

**Pico-driven controller update: core implemented, installation not ready.** ST's
PM0075 explicitly permits STM32F103 in-application programming over I2C. The
existing RP-to-controller PB8/PB9 bus supplies the communication path; no new
wire, connector or mainboard alteration is proposed. The F103 factory ROM
loader uses USART1, so an ordinary keyboard command cannot turn that ROM loader
into an I2C programmer. A separate resident updater must first be installed
through the established factory programming route.

Implementation checkpoint2026-11-21: the bounded receiver, recoverable commit,
package codec/tool, streaming sender, F103 flash-register backend and polled
I2C1 receiver are implemented. Real flash/I2C MMIO adapters cross-link for M3;
keyboard/RTC firmware links at0x08002000 within55KiB. Host tests include984
before/torn/after mutation interruptions, retries and actual register adapters.
The subsequent integration checkpoint supplies real reset/startup/handoff,
independent PMU/Pico power, guarded application entry, early HOLD, boot-only
RP maintenance/UI and combined image packaging. See `CONTROLLER_UPDATE.md`.
Resident6340B and application49436B fit their reserves. Restricted USB RTC
admission now uses the serialized RP keyboard bus. Physical acceptance remains. Exact
protocol/layout/build evidence is in `STM32_PROTOCOL.md` and
`../proofs/LONG_HAUL_2026-11-21.md`. Current everyday/controller outputs remain
unchanged. Never flash the standalone size-proof ELF or relocated application.

Design constraints retained for the combined candidate and its acceptance:

- Reserve a small boot/update region at the start of the controller's documented
  64 KiB flash. Relink the stock-derived keyboard image above it. Current RTC
  relocated candidate is 49,436 bytes; the implemented 8 KiB updater and
  1 KiB commit metadata layout leaves 55 KiB for the application. Verify linked
  sizes, vectors and page boundaries; do not assume undocumented extra flash.
- Ordinary updates may erase/write only application pages. They must never
  modify the updater, factory ROM, option bytes or protection configuration.
  No write-protection option change is authorized by this design note.
- PicoOS validates the complete image and retains it on SD before starting.
  Exchange bounded, checked chunks with explicit busy/status/retry handling;
  F103 flash stalls must not lose I2C commands or cause blind retransmission.
- Commit validity only after full flash readback/integrity checks. A reset or
  interrupted write must return to a usable update receiver, never jump into
  partial code. There is insufficient documented flash for two current-sized
  keyboard images: retry/recovery is required; automatic old-image rollback
  must not be advertised.
- The receiver must preserve safe PMU behavior and make the Pico able to boot
  and reach it even when the keyboard application is absent. Prove PICO_EN,
  startup power, watchdog and I2C initialization independently of that app.
  This is a required board implementation, not just a packet protocol.
- Provide a bounded startup recovery opportunity even for an integrity-valid
  application that crashes or cannot process an update request. Normal updater
  entry is OS-owned and explicit; applications do not gain flash commands.
- Keep exact-unit factory backup and DIP/ROM recovery. The aim is one initial
  installation procedure and closed-case ordinary updates thereafter, not a
  guarantee that emergency recovery or updater replacement can never require
  opening the case. Factory restore acceptance remains a separate prerequisite.
- Test malformed images, wrong chip/layout, truncation, duplicate chunks, reset
  during every erase/write/commit phase, and recovery with no valid keyboard
  image on the host before a consolidated physical session. No destructive
  updater test is enabled in the current prepared firmware.

The earlier prohibition on a custom updater/I2C update path is superseded for
this requested investigation and implementation direction only. Current input
and RTC candidates contain no resident updater and must not be presented as
the planned one-install solution. Consider one combined candidate with optional
RTC admission from PicoOS to reduce reflashes independently of the updater.
The combined build now includes the guarded volatile controller command and
restricted RP USB admission control; neither runs automatically in ordinary firmware.

Primary evidence: [ST flash programming manual PM0075](https://www.st.com/resource/en/programming_manual/pm0075-stm32f10xxx-flash-memory-microcontrollers-stmicroelectronics.pdf)
and [STM32F103x8/xB datasheet](https://www.st.com/resource/en/datasheet/stm32f103t8.pdf).

### Feature milestones

1. **Source/build and first-contact candidate — implemented, acceptance pending.**
   Pinned stock fork, source/provenance guard, guarded legacy FIFO, bounded I2C
   dispatch, independent debounced physical events/held snapshot/overflow count,
   distinct build identity and read-only protocol. Existing stock PMU/setup,
   charging, power, lights and headphone code retained. Updated RP detects the
   1.2 identity/capabilities and selects physical input. Host tests and
   cross-build are software evidence only; see dated proof for exact artifacts.
2. **Factory recovery on user's unit — physical prerequisite.**
   Confirm board/controller/port, preserve two identical factory reads plus a
   second copy, prove restore/verify and normal stock behavior. Use
   `STM32_RECOVERY.md`. Do not silently substitute the downloaded stock binary
   for the user's installed factory image. No option-byte/protection/bootloader
   changes. Then install the combined candidate and verify ordinary keys,
   lights, power/charging/headphone behavior plus the additive protocol.
3. **Use reliable physical-key transport in PicoOS — implemented, physical acceptance pending.**
   Map physical IDs to existing OS input semantics; retain repeat, sticky
   modifiers, Caps, Home/End, Alt+Tab and F10 policy. Use sequence/overflow plus
   coherent snapshot pages to repair held state after loss/reset, without
   synthesizing accidental text/shortcuts. Compare stock/new input on the same
   user tests; do not require app rewrites. Add focused gap/reset/held-release
   host tests before enabling it on hardware. Implemented with coherent Caps,
   startup/loss/app-boundary held-key quarantine and bounded retries; evidence
   in `../proofs/CONTROLLER_INPUT_2026-11-20.md`. No app rebuild is required.
4. **RTC while running — software implemented; physical acceptance pending.**
   Use fitted LSE/STM32 RTC with bounded oscillator startup and invalid-time
   handling. Read/set from manual/NTP time through an explicitly advertised
   capability. Preserve backup-domain validity across supported reset; never
   report a software elapsed-time model as the hardware RTC. Verify oscillator,
   reset retention and drift before depending on it for soft-off.
   The2026-11-21 register-backed candidate and RP integration are built and
   host-checked; see ../proofs/LONG_HAUL_2026-11-21.md. Admit RTC behavior after
   basic input/power behavior in the combined session, without mandating a
   separate image. The present RTC candidate starts its adapter automatically;
   runtime admission is still implementation work, not an existing switch.
   RTC retention through stock PMU shutdown is not established.
5. **Graceful shutdown — controller and OS integration pending.**
   Report power request, quiesce app/network/files, flush/unmount SD, then
   protected prepare/commit. Interrupted/duplicate/stale commands cannot remove
   power. Preserve forced-off and PMU safety. First exercise request/ack ordering
   without changing rails, then physical shutdown on backed-up data.
   A private resident transaction and serialized RP power commands are now
   implemented and checked against the actual framed controller endpoint.
   Close failures retain file ownership; app admission retries dependent cleanup
   before opening a new file scope. Lost COMMIT replies never reopen writers.
   Whole-OS request/admission hooks and board actions remain unbound; see
   `SHUTDOWN_SERVICE.md`. This is not an enabled soft-off feature.
6. **Retained-time soft-off/wake — electrical admission pending.**
   Verify rails/PICO_EN and PC9 wake; retain required controller supply, disable
   lights/compute power, enter Stop, wake through physical button, restore
   time. Measure current and charging interactions; test forced/safety shutdown
   separately. True power loss/battery removal may invalidate time. No scheduled
   wake, new charging policy or unverified low-battery override.
7. **Demo cutoff and package.**
   Use the latest fully accepted stage by Wednesday. If RTC/soft-off fails a
   gate, leave stock shutdown enabled and advertise those features unavailable.
   Include factory restore, build identities, concise instructions and limits.
   Optional STM32 GPIO and broader diagnostics are later; they must not delay
   a stable demo or create unnecessary app changes.

## Next physical session

Prepare Monday's factory recovery/first-contact session first. The user is away
with the Calc, so no controller flashing or hardware acceptance has occurred.
Software compilation is allowed now by the user's explicit development request;
older documentation that required physical restoration before even building a
candidate is superseded. Installation still requires recovery evidence.
Existing stock acceptance can be referenced; repeat only controller-affected
checks, not W5500/SMB/app pinning matrices. Once recovered, a successful stage
should remain a usable fallback throughout development.

### Frozen integration batch: implemented, physical acceptance pending

The five bindings below now exist in the combined candidate. The RP runs them
only at startup, before ordinary clients, and retains the queued package across
power loss. This avoids depending on unfinished live shutdown integration.
Software evidence is recorded in `../proofs/LONG_HAUL_2026-11-21.md`.
Optional RTC has a controller admission command and the candidate-only USB
CONTROLLER_RTC control, ready for that portion of the combined physical session.

1. Implement reset/vector startup and application handoff, preserving the
   eight-KiB resident boundary. Establish HSI/PCLK1 explicitly before using
   the existing flash/I2C adapters; reset interrupts/peripherals before the
   relocated application's reset entry. No direct jump from its Wire callback.
2. Bind stock-derived PMU safeguards and Pico power independently of a valid
   keyboard app. An erased app must not strand the Pico without power or
   disable battery/forced-off safety. Keep this separate from new soft-off
   behavior; do not alter charging policy to implement updates.
3. Provide explicit application-to-resident entry and an early-boot recovery
   opportunity even if a CRC-valid keyboard app is broken. The RP must acquire
   the bus before normal keyboard traffic. Measure the required startup window
   rather than assuming the SD/UI has already initialized.
4. Bind the existing sender to resident RP maintenance: validate and retain the
   complete package before mutation, stop competing keyboard/RTC traffic,
   record recovery intent before any controller reset that can reset the Pico,
   and restore normal input only after checking the new controller identity.
   Cancellation after erasure means recovery is required, not normal exit.
5. Package one initial-install image plus its matching update package and RP
   firmware. Check combined ranges/metadata/readback with automated failures;
   keep the old factory and candidate artifacts intact. Add volatile RTC
   admission so the same candidate can cover the combined acceptance session.

Completion of this batch means these bindings exist and their focused software
checks pass. It does not mean physical power/flash acceptance. Do not add app
refinement, optional GPIO, Bluetooth or cosmetic changes to this batch. The
remaining shutdown/Bluetooth work stays in the existing long-haul queue.

Physical acceptance is three grouped phases, with one report per phase:
factory recovery once; ordinary input/lights/power plus RTC observations;
closed-case update/restart/recovery. Reuse recorded stock evidence and remote
logs. A failed phase may need a targeted retry; a successful feature does not
trigger another disassembly or a repeat of the unrelated OS/app matrix.
