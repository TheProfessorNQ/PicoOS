# Resident shutdown work — 2026-11-21

Current2026-11-23: short Power suspends/resumes the current app without a
confirmation or losing unsaved state; grouped Notepad/wake checks passed on0E
with the Pico PWM-readback correction. See [SUSPEND_SERVICE.md](SUSPEND_SERVICE.md).
Explicit Settings → Shut down is separate. Ordinary soft-off,30sec wait,
button wake and RTC retention passed on0D after correcting PMU library logging.
Deliberately interrupted controller-update recovery also passed.

Normal-startup build5354010F now selects `ServicePolicy::rtc_soft_off`: RTC and
ordinary soft-off permissions start enabled on every boot. Hardware SOFT_OFF
capability still waits for initialized PMU, ready RTC oscillator/no pending
write, and a healthy sequencer. STOP stays disabled; test STOP permission is
volatile and does not survive reboot. No Pico-side test enable command is
needed. The confirmation page rechecks hardware readiness every500ms and only
redraws when it changes. Five focused host tests and both builds pass. Installed
and readback-verified49428B/201882ms, BOOT acknowledged516ms. Read-only normal
boot observation confirms valid/ticking RTC, matching OS time and power_ready=yes
without admission or reseed. User grouped normal Settings shutdown, lights-off,
30sec wait, short-Power wake and launcher/arrows/clock check: GOOD. Normal-use
acceptance is closed. After correcting an initially hours-off display and
repeating the check, user confirmed correct time returned. Read-only post-wake
RTC1795461807..1809 matched OS1795461809; power_ready=yes, admission_sent=no.
The original hours offset's cause is unconfirmed.

Shutdown now lets the normal clock-maintenance owner confirm a fresh manual or
network time in the RTC before pausing it (bounded3sec). After joining, the save
stage checks the revision again, before file closure or unmount. Failed RTC
readback cancels shutdown safely and resumes maintenance; it cannot silently
lose a newly entered time. Saved stale fallback time never creates this barrier
or overwrites retained RTC time. Focused clock/transaction tests and Pico build
pass; this is separate hardening, not a proven cause of the initial wrong time.

The following sections describe the implementation's history. Earlier
short-Power app-exit and operator-admission requirements are superseded above.

Protocol1.3/build0x53540106 adds `POWER_REQUEST`0x34: status plus a little-endian
32-bit sequence, readable without consuming it. The STM32 increments it only
for an admitted short press while running; otherwise stock behavior continues.
The Pico baselines it at session synchronization and latches each new request
once. App polling/drawing yields request cooperative exit; the resident retains
the request across app cleanup. It then shows a confirmation screen. Cancelling
leaves the app closed and returns to the launcher; this is not a document-save
UI, and apps should close/save according to their existing exit contract.
Settings → Shut down uses the same transaction. Long forced-off remains stock.
Worker cancellation proceeds before maintenance is paused, preventing a paused
transport from blocking its own worker's cleanup. Progress repaints one region.

Status: the coordinated candidate implements Settings shutdown and the admitted
physical power-button request, including cooperative foreground app exit and
Settings-worker cancellation/join. Soft-off/STOP/wake remains physically unaccepted. The controller advertises no
soft-off capability until explicit volatile admission and RTC/PMU readiness.

## Implemented

`firmware/src/app/shutdown_transaction.hpp` enforces this ordering:

1. Explicit physical admission and controller capability; exclude new work.
2. Request orderly foreground exit and wait for joined workers/buffer ownership.
3. Save settings; close dependent services before their private files.
4. Synchronize/unmount SD, then request a short-lived controller token.
5. Commit that token only before its local deadline; leave writers excluded.

Each poll performs at most one stage. Pending drain has a 30-second bound;
timing out retains ownership and requires recovery rather than killing a task.
Callbacks must themselves be bounded and maintain their documented ownership.
Cancellation still waits for drain. After PREPARE, recovery requires CANCEL and
a positive powered/running status before remounting. Failed remount, failed
close/sync, or uncertain COMMIT never reopens writers. A lost COMMIT reply may
mean the power command already executed. Do not infer safety from a timeout.

The actual `ControllerKeys`/`Keyboard` implementation sends prepare/commit/cancel
through the same locked protocol session as input/RTC. It checks capability,
response size, nonzero token and bounded expiry. Transport retransmission uses
the endpoint's existing duplicate protection. Input polling never initiates
power operations, and factory/input-only controllers receive no power commands.

Checked cleanup now extends through actual app files, Shared SD endpoints and
the transfer engine. Failed close handles cannot be overwritten or forgotten;
service restoration fails and preserves its dependent file scope. New app
admission retries cleanup before replacing that scope. Unreachable network
temporary-file deletion remains best-effort after handles have closed: the
unpublished staging name stays hidden, and next preflight removes it. Failure
to remove a remote temporary file does not imply an open local file handle.
Launch preflight now finishes prior services/files before Loader::prepare can
replace app RAM or cached code. Runner clears app RAM only after restoration
succeeds. Failed cleanup therefore cannot be hidden by wiping the old arena and
then discovering its retained owners. Actual runner/session host checks cover
this order and rejection/retry paths.

Host checks drive the real controller server/client/transaction bytes, including
lost PREPARE/COMMIT replies, duplicate replay, expired/malformed tokens,
cancellation, unfinished workers, failed closes/unmount/remount and missing
status. These establish software behavior, not rail or SD power-loss acceptance.

The actual Storage HAL now also has a checked `synchronize_and_unmount` operation.
It requires the caller's explicit drained-owner assertion, performs CTRL_SYNC
before unregistering volume0, and keeps mounted state on either failure. Host
checks cover rejected admission, flush/card failure, unmount failure, retry and
idempotent completion. This is the concrete storage hook, **not** a global writer
barrier: it cannot discover open handles or stop concurrent clients. The coordinated everyday candidate binds it through `LauncherShutdown`, after
USB cancellation, network-worker join and dependent-service/file cleanup.

USB transfer teardown now returns a checked result as well. The protocol never
reports CLOSED/CANCELLED or queues a native TEST after failed cleanup. The
existing transfer FIL is retained for retry; uncertain temporary-object closure
latches failure until restart and prevents atomic cleanup from deleting an open
file. Its session continues excluding ordinary shell actions while unresolved.
Escape is a retry, not an ownership override. This closes one more prerequisite;
the whole-OS shutdown hook must still check USB recovery explicitly, including
startup recovery failure where no USB session was admitted.

## Still required before activation

- Physically validate the implemented PC9 wake, STOP clock restoration and board
  rail adapters after exact-unit factory backup/restore and RTC acceptance.
- Test power/current/charging interactions and SD durability on the user's unit.

Do not admit SOFT_OFF or call this hardware-ready merely because transaction
tests pass. There is no scheduled wake feature.

## Coordinated candidate binding — 2026-11-21

The opt-in `-ControllerUpdate` RP build now accepts `CONTROLLER_POWER`,
`CONTROLLER_SLEEP`, and `SHUTDOWN` through its restricted USB test protocol.
RTC admission comes first; POWER admits soft-off without STOP, SLEEP admits both.
These are candidate operator actions, not app ABI calls or everyday commands.
An accepted admission means permission was recorded, not that hardware passed.
SOFT_OFF is advertised only after the LSE-backed RTC is ready, no RTC write is
pending, PMU initialization succeeded, and the physical sequencer has no fault.
The Pico re-reads capabilities before shutdown, without disturbing key state,
because board readiness can follow the initial input handshake.

`LauncherShutdown` is entered only from the catalog after the app has returned,
outside Settings/diagnostics, with no network worker running and successful USB
file cleanup. Its blocking owner excludes new launch, USB file dispatch, settings
writes and Ethernet maintenance. An atomic request/acknowledgement gate lets
the network/RTC maintenance worker finish its current poll before pausing; it
never suspends a task holding a bus lock. The coordinator saves settings, checks
service/private-file cleanup (including the package resource cursor), disconnects
SMB/Bluetooth, then uses checked SD sync/unmount and the existing token protocol.
Failed resource closure now reaches the caller and prevents rebinding over the
retained FAT cursor. Tests exercise failure, retry and old-handle invalidation.

Failed close, uncertain COMMIT and other recovery-required states keep admission
closed. Stages are logged once per change; the restricted loop does not continue
USB file commands. If Pico USB keeps the processor powered after EN falls, it
stays quiescent until the controller positively reports a button wake, then
reboots normally. It does not resume stale filesystem or radio state.

Controller build `53540105` waits 200 ms after COMMIT before changing outputs,
preserves the factory critical-battery threshold/handler, saves and blanks both
backlights, disables the amplifier and lowers Pico EN. Optional STOP preserves
the RTC backup domain, wakes through the stock PMU PC9 interrupt, and restores
the prior clock source with bounded register waits. Wake restores PWM/lighting
and EN before publishing running state under the I2C interrupt guard. Clock or
sequencing failure does not silently report successful recovery. The stock long
press and PMU shutdown/charging code remain in place. No scheduled wake or spare
GPIO is enabled. Exact board current, wake and charging behavior is unproven.

See `../proofs/POWER_BLUETOOTH_2026-11-21.md` for builds and software evidence.
