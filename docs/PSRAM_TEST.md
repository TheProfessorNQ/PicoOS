# Restricted mainboard PSRAM tests

2026-11-24: shared full-bank retention and paired65537-byte RAM/TCP tests PASS
on the user's standard Pico2W/W5500. Both endpoints and cleanup verified; beta
restored. See ../proofs/SHARED_PSRAM_W5500_2026-11-24.md. The procedures below are
retained for affected regressions, not a request to repeat accepted checks.
Current packages use ABI0.28 and may live in /apps/Diagnostics; exact fixture
aliases and test lookup support that installed layout. Pattern listener allows
five minutes for the operator to start, with unchanged connected-transfer bounds.

Standard Pico 2 W in a PicoCalc only. These are candidate procedures, not a
hardware acceptance result. No Plus module or quad mode. The original procedure
below is isolated-only; shared W5500 testing uses the separate final section.
Do not flash while an app is running. Preserve the installed demo and its SD
packages before replacing them: ABI 0.21 packages require matching firmware.

Build with `scripts/stage2-kit.ps1 -Feature psram` after the host and native app
builds pass. The separate `build/validation-psram-kit` includes exact authorized
package seals. It does not overwrite the previously prepared combined kit.
Memory Check is under PicoOS/Diagnostics and is a conformance fixture.
Physical session evidence and the first timeout correction are recorded in
`../proofs/PSRAM_HARDWARE_2026-11-18.md`; consult its latest result before reuse.
The launcher now pages through directories; the former12-package visibility
limit is corrected in the catalog update. See LAUNCHER_CATALOG.md for ordering
and explicit scan/audit bounds. INVALID labels on older ABI0.20 packages are
expected in this0.21 kit.
The boot line `psram_bytes=0 psram=absent` describes compute-module PSRAM,
not mainboard U301. Use the buffered-memory profile/identity/test results for
U301; that old module inventory field is not a physical chip detection result.

## Physical admission

1. Confirm the actual board revision, stock mainboard memory and no accessories
   or jumper wires on J703. Inspect rail/select behavior as described in
   MAINBOARD_PSRAM_PLAN.md. Existing external SPI/I2C wiring is not admitted.
2. Completely remove power, then power the mainboard before the Pico as in the
   established hardware procedure. Keep the batteries out during dual-USB tests.
   Admission does not infer wiring or persist across resets.
3. Install this kit's firmware and matching packages using the established USB
   maintenance flow. Before admission, Memory Check should report ISOLATED TEST
   PROFILE REQUIRED, without accessing the chip. Escape/F10 returns normally.
4. Only after the physical confirmation, from the launcher run:

   ```powershell
   .\scripts\usb-test.ps1 -Port COM11 -Test PSRAM_ISOLATED -ConfirmIsolatedColdBoot
   ```

   The switch is an operator assertion, not detection. The command only changes
   resident admission metadata; it does not probe. Reset returns to unknown.
   Profile changes refuse live leases; no foreground USB command dispatch occurs.

## Integrity and cleanup

Run Memory Check manually with Enter, or use `usb-test.ps1 -Test PSRAM` for a
recorded automated run. It acquires the bank, then writes and reads two complete
address-dependent patterns (second inverted) using 4096-byte chunks. A complete
write precedes each read pass to reveal mirrored address regions. Version0.2
holds each written pattern idle for60 seconds before reading it, with no memory
I/O during the countdown. Input polling and normal OS tasks continue. It releases
the allocation before returning and logs result/capacity. No SD, flash or printer
data is used as test storage. Progress changes only its small text region.
On a mismatch, USB logging includes the first failing byte offset, pass,
expected value and actual value. Transport failures identify read/write, pass
and chunk offset. Preserve that first failure log; do not repeatedly retry it.

Allow up to ten minutes for the first test; stop on error, do not auto-retry.
Record the real duration, identity, data result, input responsiveness and rail
observations. Then repeat to test fresh acquisition, cancel a run with Escape,
repeat and cancel with F10, and rerun to completion. Test reset followed by
profile-required denial again. Do not infer electrical proof from host results.
For a USB-started cancellation check, add `-ExpectCancellation` to the PSRAM
command. It requires both the explicit cancelled log and clean loader return
with CALC_ERROR_CANCELLED (-16); ordinary completion does not pass that check.
The provisional firmware's generic status may still say STAGE 2 APP ERROR for
this intentionally incomplete automated run. A manually started test exits
normally without that diagnostic status. Default automated runs still require
full integrity completion and reject cancellation.

At the launcher `usb-test.ps1 -Test PSRAM_OFF` returns admission to unknown.
It cannot revoke a live allocation. Disconnect power before changing wiring.
Ordinary firmware rejects all three PSRAM commands. The protocol uses existing
sequenced USB sessions, rejects active uploads/replays, and never grants apps
permission to select a physical profile themselves.

Current evidence: ID0d5d5332, two complete8MiB/two-pattern runs, Escape and F10
cancellation, and successful full reuse after both pass on the standard Pico2W.
Post-reset profile-required denial also passed. Version0.2 passed both full-bank
patterns with60s idle holds before each readback in235.261s. Remaining gates:
longer environmental soak, rail/timing sequencing and separately reviewed
aligned W5500 transport plus electrical sharing tests. Passing isolated memory
does not authorize the candidate accessory wiring or promote PSRAM to production.

## Restricted shared-owner route (2026-11-21)

`scripts/stage2-kit.ps1 -Feature shared-psram` produces its own kit and exact
package allowlist. It instantiates the real aligned W5500 backend and the shared
serial PSRAM owner together. It never enables shared memory in everyday builds;
combining this feature with the everyday profile is a compile error.

The Ethernet owner reads `/shared/w5500-test.cfg` (the existing restricted wired
configuration format). No guessed address or network traffic target is supplied.
With no valid configuration, it does not initialize the module. Settings can
configure that test profile using the ordinary Ethernet UI. Memory stays
unavailable even when the Ethernet bus profile is active.

Only after confirming the reviewed clock21/MOSI2/MISO3/CS5/reset28 wiring,
distinct PSRAM select20, no conflicting accessories, cold power-on and the
documented power arrangement, admit memory from the idle launcher:

```powershell
.\scripts\usb-test.ps1 -Port COM11 -Test PSRAM_SHARED -ConfirmAlignedColdBoot
```

The switch is an explicit operator assertion, not a wiring detector. It changes
only the resident memory gate, never the live Ethernet coordinator profile.
Run Memory Check with `-Test PSRAM`; the existing foreground Ethernet maintenance
continues during input/yield calls. `-Test PSRAM_OFF` disables memory after clean
app teardown, preserving Ethernet's lease. Commands refuse foreground or pending
cleanup changes. Reset always removes admission. Isolated admission is rejected
by this build; ordinary builds reject shared admission.

This route permits the full memory-integrity fixture alongside Ethernet
maintenance. It does **not** by itself establish electrical timing, reset/cable-
loss or fairness acceptance. Host tests cover the actual owner/HAL, live Ethernet
lease, gate/restart, transaction contention, failed cleanup/retry and memory-fault
isolation.

### Paired payload test

The same kit includes **Memory + Ethernet** under Diagnostics. It uses only
leased RAM and the existing isolated PC listener; it never prints, formats,
changes network settings or sends data before Start test. On the isolated test
cable configure the Calc as192.168.50.2/24 and PC adapter as192.168.50.1/24 using
the established test procedure. Do not change the shop network for this test.
After physical admission above, explicitly start the existing PC tool:

```powershell
.\build\host-debug\tools\w5500-lab-listener\picoos-w5500-listener.exe --pattern
```

Then open Memory + Ethernet and select Start test. It fills a65,537-byte leased
bank with an offset pattern, keeps that allocation while opening TCP to
192.168.50.1:19000, reads outgoing bytes from RAM, and verifies the peer's XOR-A5
response. After all network traffic it rereads the whole retained allocation.
Partial writes/reads and backpressure are supported; the job has a120-second
total bound, polls input/watchdog yields, and attempts both cleanups on every
exit. Escape/F10 cancels; there is no automatic replay or retry. One pass per
app launch prevents accidental repeat jobs. Only changed progress text paints.

Require both the app's PASS and the listener's65,537-byte verified PASS. Host
fixtures cover partial traffic, corruption in each path, cancellation, timeout
and cleanup failures; the native package and stack guard pass. The initial UI
has been inspected through a headless simulator capture. No paired hardware
run has occurred. Generic automated UI launches only draw the page and exit;
they never start the connection. The app stays in Diagnostics in normal bundles
and disables Start when either required optional service is absent.
