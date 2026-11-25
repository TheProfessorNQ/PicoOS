# Isolated mainboard PSRAM hardware testing — 2026-11-18

Standard Pico 2 W in the user's PicoCalc, stock keyboard firmware. Batteries
out, mainboard and Pico USB connected, J703 accessories/jumpers disconnected,
cold power cycle confirmed by user before the session. Full flash and changed
app packages backed up as recorded in ALIGNED_W5500_RESIDENT_2026-11-18.md.
This record does not authorize shared accessory wiring or production activation.

## Initial checks

- User confirmed Memory Check shows ISOLATED TEST PROFILE REQUIRED before
  admission and Escape returns to launcher. No chip probe occurs in that state.
- Memory Check initially invisible as the 13th package in a folder limited to
  12 catalog entries. Backed up and hash-verified old c-api.capp, then removed
  only its matching SD copy. Proper bounded launcher paging remains a separate
  open defect; this temporary test-card arrangement is not a fix.
- Isolated admission succeeded, result0: `build/psram-isolated-admission.log`.
  An initial host attempt could not open COM11 while passive capture held it;
  no command reached the board. Capture was closed before the successful request.

## First physical run — failed, retained for diagnosis

Firmware6ECEE72C, Memory Check7591F056, SRAM placement.
`build/psram-first-integrity.log` records successful initialization with raw
identity `0d5d5332`, then write-pass1 error at chunk offset36864, result-3
(CALC_ERROR_IO). The app returned through normal cleanup; no reboot occurred.
The 8 MiB allocation is the configured capacity, not a capacity measurement.
Only full-bank data verification can establish usable capacity and absence of
address mirroring. No read-back integrity result was reached in this run.

Code review found a timeout race in the HAL: elapsed wall time was treated as
failure after an earlier incomplete FIFO observation, even if PIO completed
while the task was descheduled. The corrected check rereads FIFO completion
at deadline and starts the deadline after enabling the state machine. True
incomplete deadlines still quiesce the engine and fail; timeout logs now include
command/address, bit count and actual/required RX word counts. A deterministic
host regression models completion between observation and timeout handling.

All131 host tests passed in17.60s (`build/psram-timeout-host.log`), including
completion during timeout handling and true stalled-FIFO failure/quiescence.
Standard Release BIN1039960/libc49764, UF2 SHA256
`04577EC46FFD4747F04B1857673DC08CE4DE267506EA0BFEBC9285610962B5D3`.
Restricted PSRAM Release BIN1069360/libc49696, UF2 SHA256
`25177B456238F6C4160050A93FC4FC1F9ACD75CC93FDBC1A10EB3F7E9E11B063`.
Both pass stack, flash-safety and size gates (`build/psram-timeout-firmware.log`,
`build/psram-timeout-kit.log`). App packages and ABI are unchanged.

After the failed run, PSRAM_OFF succeeded (profile unknown), confirming no
remaining live memory lease prevented profile cleanup:
`build/psram-after-failure-profile-off.log`. Corrected physical test pending.
The race is demonstrated in the logic, but its responsibility for the observed
hardware failure was consistent with this race; the corrected physical run below
passed without increasing the timeout or changing bus speed.

## Corrected full-bank run — PASS

Firmware25177B45 loaded and verified (`build/psram-timeout-flash-verified.log`).
The first load command ran before USB BOOTSEL enumeration finished and found no
device; it made no flash write. The subsequent targeted load/verify succeeded.
Startup display/keyboard/radio/SD ready, no fault/safe mode; isolated profile
readmitted explicitly. Logs: `build/psram-timeout-startup.log`,
`build/psram-timeout-corrected-admission.log`.

`build/psram-corrected-integrity.log` records ID0d5d5332, buffered_memory result0
bytes8388608, normal app return0, and STAGE 2 RETURNED. The app completed two
full-bank address-dependent patterns, each written across all8MiB before reading
it back (second pattern inverted); no mismatch or transport error occurred.
Host command elapsed115.336 seconds, including launch/return/protocol overhead:
`build/psram-corrected-integrity-duration.txt`. This establishes isolated full-bank
integrity for this run, not long-term retention, electrical timing or sharing.

Separate PSRAM Test UF2 now matches25177B45; ZIP SHA256
`D0DDD3F9722FC575AA079A28E7FE0D35D752690205BEEAD3A373F29320C12EC3`,
all20 archived manifest hashes verified. Existing demo/restore artifacts preserved.
Fresh acquisition for Escape cancellation initialized with matching ID. User
confirmed advancing progress through write/read phases and Escape promptly
returned to launcher. `build/psram-escape-cancel.log` records explicit
buffered_memory cancelled, loader status0/app-16 (CALC_ERROR_CANCELLED), no
reboot. The default automated runner correctly rejected incomplete integrity
as a full-test pass; firmware's generic STAGE 2 APP ERROR label is misleading
for this intentional diagnostic cancellation, not evidence of a memory fault.

The host runner now has PSRAM-only `-ExpectCancellation`, requiring both the
explicit cancellation log and exact clean-loader/cancelled-app result. Default
mode still rejects cancellation, and expected-cancel mode rejects completion.
F10 cancellation run initialized with another successful fresh acquisition and
matching ID. User confirmed prompt return without reboot;
`build/psram-f10-cancel.log` records the exact cancelled result and the updated
host runner passes expected cancellation.

Complete reuse after both cancellations also PASSED: full two-pattern8MiB
write/read, ID0d5d5332, result0, normal return,114.924 seconds. Logs:
`build/psram-after-cancel-integrity.log` and its `-duration.txt` companion.
No retries of failed data chunks or increased timeout were used in either pass.

Restart check is underway. A direct picotool application reboot did not provide
fresh startup evidence, so it was not counted as a reset. Explicit BOOTSEL
entry followed by application reboot produced a fresh clean startup, all devices
ready, boot_fault0/safe_mode=no (`build/psram-reset-confirmed-startup.log`).
User confirmed profile-required denial after this reset and clean Escape return.
Longer retention/soak, electrical timing/rails and shared accessory gates remain.

## Idle-retention fixture follow-up

Memory Check0.2 now leaves each fully written pattern idle for60 seconds before
readback. It performs no memory calls during that interval, polls input and
sleeps in10ms increments, and redraws the small countdown region once per second.
Host tests use a virtual monotonic clock for actual-app timing and cancellation
during retention, with real-clock simulator integration separately exercised.
Hardware proof of the updated fixture is pending at this entry. The verified
basic-pass kit is preserved as
`build/hardware-backups/2026-11-18-psram/psram-basic-pass-kit.zip` (D0DDD3F9).

Actual-app host coverage passes full virtual-clock retention, normal and
mid-retention cancellation/release, and corrupted readback detection. All23
native packages validate; updated Memory Check is23204 bytes, XIP11008 /
SRAM10868 code, data/heap/stack21512,25 relocations.
The first broad host run passed130/131 tests; the dedicated simulator test
hit its old30-second wall-clock limit because the fixture now intentionally
waits120 seconds. Its limit is180 seconds and its focused rerun PASSED in120.36s.
The separate generic simulator run passed the complete new fixture. Removed
that redundant generic run from future registration, retaining the dedicated
success/absence integration test; current suite now has130 tests, not lost
behavioral coverage. Logs: `build/psram-retention-host.log`,
`build/psram-retention-apps.log`, `build/psram-retention-simulator-retest.log`.

All currently registered130 tests have passing evidence across those runs.
Updated Memory Check SHA256:
`6350A3C9217F4011900F5A4B139FA4D2F28625E8AD9F7CA05896E24D8EBC8C86`.
Matching restricted UF2 SHA256:
`316C4536640AF9E47E45F4A510B79FDD98BC2FEA49E817A7A76489326D81BA33`.
Restricted BIN1069360/libc49696 and all firmware gates pass; ordinary firmware
unchanged (04577EC4). See `build/psram-retention-kit.log`.
App uploaded and remote hash verified, firmware loaded/verified, clean startup
and explicit isolated admission recorded in `build/psram-retention-flash.log`,
`build/psram-retention-startup.log`, `build/psram-retention-admission.log`.
Full idle-retention hardware run PASSED: `build/psram-retention-integrity.log`.
Both explicit60s idle holds completed, each followed by correct full-bank
readback; final result0/bytes8388608, loader/app0, normal launcher return.
Host elapsed235.261 seconds, including launch/USB overhead. Duration file:
`build/psram-retention-integrity-duration.txt`. This is powered idle retention
with the memory allocation held, not persistence across power loss or a long
temperature/voltage soak. No physical accessory was connected.

Final PSRAM_OFF succeeded, profile unknown, proving the completed retention
run released its live lease (`build/psram-retention-final-profile-off.log`).
Passive post-test telemetry (`build/psram-retention-final-resources.log`):
shell stack minimum free5848 bytes, heap free/minimum24024 bytes, keyboard
stack minimum free2744 bytes, maintenance minimum2792 bytes. The logged
network-stack value0 is not treated as a measured margin for an inactive worker.
No fault/reboot was observed. Serial capture closed; Calc left at launcher.

Final separate published kit: UF2 matches316C4536 above; ZIP SHA256
`035F05AA903AA8F5D52E0C50DB76A1BD04DE9D46C03619DE0FF2266F47EC1F23`.
All20 archived manifest entries verified, including updated diagnostic, firmware,
procedure and expected-cancellation host script. Original demo/restore artifacts
and complete pre-test flash backup remain preserved. The temporary removal of
old c-api.capp is documented above; full launcher paging remains open work.

Subsequent catalog work is recorded in CATALOG_PAGING_2026-11-18.md. It replaces
the twelve-entry display limit with bounded pages and reinstalls a matching
ABI0.21 C ABI Check, bringing Diagnostics back to13 packages. Original ABI0.20
backup remains preserved. Use the newer proof/tracker for current deployed UF2.
