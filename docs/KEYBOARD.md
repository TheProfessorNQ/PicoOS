# PicoOS Keyboard Behavior

2026-11-24 Keyboard app Mouse Mode: once output is enabled, Ctrl+] switches
between typing and pointing. Held arrows move with acceleration; Enter and Alt
are physical left/right mouse buttons (release ends a click/drag). Sticky Alt
does not hold a mouse button. Mode changes release both output interfaces and
require a fresh press for already-held mouse keys. Shift+Esc pauses; resident
F10 exits. These are app/OS output changes, not controller firmware changes.

2026-11-24 controller53540111 adds sleep masking for the front PC13 power LED.
Explicit LCD-zero and soft-off suppress the indicator, including battery/charge
callbacks; wake restores its desired state. PMU warnings and shutdown thresholds
remain stock. No keyboard mapping, bus protocol or resident-loader change.
See SUSPEND_SERVICE.md and the standby proof for installation/acceptance.

2026-11-24 standby candidate: controller53540110 replaces the stock interscan
busy spin with WFI while keeping its timers, I2C listener and PMU wake active.
Pico standby cooperatively parks the keyboard worker and reads Power events
between bounded sleep slices. Wake restores normal polling and discards
sleep-time typing. No wire-format, key mapping, scan-delay or resident-loader
change; controller STOP remains disabled. Physical acceptance is recorded in
../proofs/STANDBY_2026-11-24.md, separately from host sequencing checks.

2026-11-23 post-fix human acceptance: launcher search and TCP Terminal typing
respond correctly; unsent text survives short-Power sleep/wake and F10 exits.
Log lights=ready and5240 controller exchanges without errors. The atomic Power
handoff correction is physically accepted; no numerical latency claim.

2026-11-23 latency follow-up: short-Power requests are published by the existing
controller sampling owner into an atomic foreground latch. Checking it during
ordinary input polling no longer waits on the controller-bus mutex. Actual
controller exchanges remain serialized; physical scanning and wire timings
are unchanged. Focused queue-under-bus-contention and suspend-event tests pass;
physical responsiveness acceptance pending. See ../proofs/INPUT_LATENCY_2026-11-23.md.

Latest2026-11-23: controller5354010F starts RTC and ordinary soft-off services
automatically, retaining physical readiness/token checks and leaving STOP off.
Installed/readback-verified; read-only RTC ticking, OS-clock agreement and power
readiness passed with no admission command or reseed. Accepted suspend/input/
PWM behavior remains unchanged. Normal Settings shutdown/wake recheck pending.

## Latest power/input status — 2026-11-23
Build5354010D physically passes ordinary shutdown, short-button wake, retained
RTC and deliberately interrupted application-update recovery. Candidate0E adds
SUSPEND_UI capability bit12: short Power events are available independently of
power-cut admission, and explicit LCD PWM zero is supported for OS suspend.
The matching Pico parks the current foreground app rather than exiting it or
showing a confirmation. Sleep-time typing is discarded; previously held keys
receive releases. Seven focused host tests and both builds pass; physical
unsaved-state suspend acceptance is pending. See SUSPEND_SERVICE.md. Historical
short-Power shutdown-confirmation descriptions below are superseded.

## Current status — 2026-11-23, build5354010B
The corrected resident and stock-derived controller application are installed.
Full51268B self-update/readback verification passed; normal polling then reached
5754 exchanges with no read/write errors. The Pico handoff now verifies the
expected running build even when the final BOOT reply is lost; this path passed
on hardware with keyboard ready immediately. The subsequent checksum-deadline
correction physically passed in Pico BIN1300236: current image recognized in532ms, BOOT acknowledged in533ms, no rewrite and keyboard ready immediately.
Only INSTALLED/BOOT commands use3sec, because both synchronously CRC the image
on the resident's8MHz clock; ordinary packets retain500ms.18 focused boot tests
pass. No further ROM installation or switch changes for these Pico corrections.
Grouped human brightness/input/repeat/sticky/F10 and cold-start checks PASS.
Post-cold-boot524 exchanges had zero errors; queued update absent. Optional
RTC/graceful-power services and physical interrupted-update recovery remain
unaccepted. Factory128KiB backup and verified ROM restore remain available.
The chronological entries below record earlier intermediate states.

2026-11-23 controller transport correction: stock-derived build53540108 wraps
the exact pinned STM32 HAL event handler to complete a one-byte sequential
Wire request handled through BTF. Upstream BTF omits the completion that its
RXNE/TXE paths perform. The production wrapper and actual pinned HAL functions
pass ordered receive/rearm and exactly-once callback tests. Existing stock key
translation, scan/debounce and PMU policy are unchanged. This is software
evidence; the corrected resident subsequently passed a full50976B transfer and
booted08, but ordinary polling still fails intermittently. Build09 adds a
read-only32B CRC16 diagnostic at legacy register0x10, saving state/error/count,
SR1/CR1/CR2 and ages only after recovery is already committed; it never reads
SR2. Pico reads this only for exact09 identity. No optional services admitted;
custom input acceptance remains open. See the dated CKS controller proof.

Coordinated controller candidate1.3: the short power-button request uses its
own status counter, not the physical-key FIFO. It reaches resident shutdown
confirmation after cooperative app exit. It cannot type, repeat, or replay an
old request at boot. This path is dormant until power admission; stock keyboard
handling and long-press forced-off remain available.

Status: **host-tested; standard Pico 2 W physical validation in progress.**
The 2026-11-16 Calc test confirms F1 diagnostic entry, A press/release and
arrow press/repeat/release reports. Full mapping, modifiers, rollover and
app-level behavior are not yet accepted. Plus development is deferred.

Editing-key mapping added on 2026-11-17; Calculator, TextBox and DataGrid
physical editing checks pass (see `../proofs/EDITING_KEYS_PICOCALC_2026-11-17.md`).
Captured stock codes are Home `0xD2`, End `0xD5`, Delete `0xD4`, Break `0xD0`.
They now map to distinct `CALC_KEY_HOME`, `CALC_KEY_END`, `CALC_KEY_DELETE` and
`CALC_KEY_BREAK` events. Sticky Shift+Tab/Del/Esc selects the green Home/End/Break
label, just as held Shift does. Break is an app-visible action, not Escape or
the resident F10 exit; apps may implement cancellation where appropriate.

In Calculator and SDK text editors, Ctrl+Left/Right and Home/End jump to the
start/end of the current logical line, including when it wraps. Shift+Left/Right
extends or shrinks the highlighted range by one character. Ctrl+Shift+Left/Right
extends to a line endpoint. Ctrl+A selects the field. Ctrl+Space toggles a mark
so plain arrows can extend a selection. Escape clears the selection or mark.
Typing, Backspace and Delete replace or remove the selection. DataGrid uses
the same editing keys while a cell is open. A live terminal session and the
USB Keyboard app retain their own key handling.

Shared Forms use Alt+Tab for reverse focus; tap/release Alt then Tab is supported
by the sticky modifier policy as well as a held chord. Shift+Tab remains Home.
Space toggles the focused CheckBox, without changing Space in editable text.
These Form additions are under host/device validation; physical retest is pending.
Desktop Windows can intercept held Alt+Tab for its own window switcher.

Captured stock behavior also includes releasing Shift before Del/End producing
an End press followed by a Delete release. The policy tracks both labels as one
physical key, retains the press-time emitted identity for release, and ignores
changed-code HOLD reports. The same pairing covers Tab/Home, Esc/Break and
F1–F5/F6–F10. This prevents stuck keys and suppressed subsequent presses.

## One input model, two useful interpretations

PicoOS uses one event stream rather than making applications select a fragile
global keyboard mode. Ordinary UI code reacts to key-down and text events,
including OS-generated repeats. A game keeps its own small down/up table and
updates movement once per frame. Repeated key-down events do not change that
table, so the same stream supports both uses without a mode switch.

The current implementation uses the stock STM32 controller and normalizes its
press, HOLD and release reports before the shell or an app uses them. The actual
factory unit tested on 2026-11-16 emits repeated state-1 press reports while
Right is held, rather than only a single HOLD transition. The policy ignores
press/HOLD reports for an already-active key, so those factory repeats do not
double the OS repeat rate or restart its delay. A planned custom controller protocol may replace that transport
before the initial final revision; pre-final compatibility is not a constraint.

## Typematic repeat

The main F5 Settings list wraps vertically at both ends. `KB BRIGHTNESS` and
`DIM KB AFTER` explicitly describe the keyboard illumination. `LCD BRIGHTNESS`
is independent, using the stock STM32 REG_ID_BKL (`0x05`, write command `0x85`)
instead of keyboard REG_ID_BK2 (`0x0A`). No replacement STM32 firmware is needed.
LCD PWM is restricted to16..240 in steps of16, default32 matching pinned stock
initialization. The response register/value is checked. This is a duty value,
not a measured optical brightness percentage.

Both settings apply immediately and save on leaving Settings; startup reapplies
them after loading SD preferences. Late SD admission and keyboard startup recovery
also reapply them. Alt+comma lowers LCD brightness one step and Alt+period raises
it one step. Held and one-shot Alt both work in the extended keyboard stream.
PicoOS consumes the punctuation and its repeats, then writes the absolute Settings
level once on key release. The change uses normal Settings persistence. The dim
timer changes only keyboard illumination. The screen
control is built but still needs a physical adjustment/reboot check on the Calc;
see `../proofs/SETTINGS_LIGHTS_2026-11-20.md`.

Alt+B (held or one-shot Alt) opens the resident battery popup at a foreground
input boundary, including inside an app. It displays the reported percentage
and charging state. A confirmed absent battery gets a red X over the battery
outline. Estimating and unavailable readings have distinct labels. Escape
dismisses the popup, and typing resumes the app with that key. Otherwise it
closes after two seconds. PicoOS restores the exact RGB666 rectangle under the
popup before the foreground resumes. When it cannot save those pixels it skips
the popup. Extended firmware leaves the original LED blink to legacy FIFO users.

Idle keyboard-backlight dimming changes illumination only. The first key after
dimming restores the light and performs its normal action; no wake-only press,
repeat or release is discarded. This user-directed rule supersedes the former
first-key suppression behavior as of 2026-11-16.

Repeatable keys act immediately, wait 350 ms, repeat every 60 ms, then
accelerate after 1.2 seconds of continuous hold to every 30 ms. PicoOS emits at
most one catch-up repeat per poll, preventing a stalled application from
receiving a burst of old repeats.

Repeatable keys are:

- Left, Right, Up, and Down;
- physical Backspace;
- forward Delete;
- printable ASCII keys.

Confirm, Escape, Tab, Home, End, Break, modifiers, and F1-F10 do not repeat. The STM32 HOLD event
does not itself cause a second action; it only confirms that the key remains
down. Release always stops repeat.

## Sticky modifiers

Shift and Alt are one-shot sticky modifiers:

1. Press and release the modifier.
2. The modifier remains latched.
3. The next ordinary key receives it, after which the latch clears.

Pressing the same latched modifier again cancels it after that second press is
released. Physically holding Shift or Alt continues to work conventionally for
multiple keys. Control is a conventional held modifier and is not sticky.

Sticky Shift applies the usual US-ASCII uppercase and shifted punctuation
mapping. Alt changes the event modifier bits but does not rewrite text.
Sticky Shift also maps F1–F5 to the green F6–F10 labels. Already-translated
function keys from physically held Shift pass through unchanged. Stock F10 is
raw `0x90`, not `0x8A`; a physical held-Shift/F5 capture confirmed this value.
Host tests cover all five sticky function mappings and matching releases.

On the resident launcher, Settings, details and App Storage screens, the upper
right badge shows orange `CAPS`, muted `abc`, or `CAP?` if the controller query
fails. It reads the actual factory controller Caps Lock bit, including after a
Pico restart. The user physically confirmed the badge and one-shot `Ab` typing;
full modifier/rollover and native-app exit acceptance remain pending.

## Application events

Non-printable keys produce `CALC_INPUT_EVENT_KEY_DOWN` and
`CALC_INPUT_EVENT_KEY_UP`. Printable keys produce:

1. `KEY_DOWN` with `key == CALC_KEY_NONE` and the character in `codepoint`;
2. `TEXT` with the same codepoint and modifier snapshot;
3. `KEY_UP` with that codepoint when physically released.

A printable repeat produces another KEY_DOWN/TEXT pair. Existing text controls
consume TEXT and ignore the identity event. Games may track printable and
non-printable keys from KEY_DOWN/KEY_UP, ignore a duplicate down for an already
held key, and move or animate from that held table on each frame. This gives
smooth frame-rate movement instead of tying game speed to typematic cadence.

F10 remains PicoOS's reserved foreground-app exit shortcut and is consumed
before application delivery.

## Backspace, Escape, and exit

These three actions are deliberately separate in ABI 0.16 and later:

- Physical **Backspace** produces `CALC_KEY_BACKSPACE`. It may delete text or
  another explicitly editable item. When there is nothing to delete, it is a
  no-op. It must never navigate, cancel, close a screen, or exit an app.
- Physical **Escape** produces the historically named `CALC_KEY_BACK`. It goes
  to the previous screen or cancels the current operation. An app may return
  from its top-level screen in response to Escape.
- **F10** is intercepted by PicoOS and requests a safe global app exit through
  `CALC_ERROR_EXIT_REQUESTED`.

The current `CALC_KEY_BACK` name means Escape/navigation, not physical
Backspace. It may be renamed or renumbered during the pre-final ABI cleanup;
all in-repository apps will be rebuilt together.

## Controller event transport

2026-11-23 hardware correction: current protocol1.3 retains stock10kHz for
identity, framed input and maintenance, with a150ms framed-transfer timeout.
Pico SDK reads return the final RX byte before completing STOP; all controller
reads now explicitly drain STOP within the same deadline before another command
or baud change can disable the peripheral. The new back-to-back framed path
exposed this timing gap. Grouped brightness/typing/repeat/Shift/F10 passed before
this correction, but intermittent transport failures remained; corrected device
counters are being checked. Broader controller acceptance remains separate.
This supersedes the100kHz preparation note below; see
`../proofs/CKS_CONTROLLER_2026-11-23.md`.

2026-11-20: the prepared OS selects the stock-derived protocol 1.2 event stream
after a non-consuming 0x0f signature/version/capability check. Factory controllers
retain stock FIFO input at 10 kHz, with no framed requests or extra state
allocation. Recognized 1.2 controllers use 100 kHz standard-mode I2C, nonce sync,
framed identity verification and coherent held/Caps state. Unknown extension
versions fail closed. Apps keep the same ABI and input policy. Neither updated
image has been installed; physical acceptance remains pending. See
`../proofs/CONTROLLER_INPUT_2026-11-20.md` and `STM32_STOCK_ROADMAP.md`.

The sampling worker owns the new stream under the same I2C lock as brightness
and battery queries. It maps all populated physical positions, aggregates both
Shift keys, applies modifier snapshots before simultaneous ordinary keys, and
preserves the code of a letter until release even if Caps changes while held.
Protocol 1.2 carries Caps in the debounced event/status generation; the legacy
Caps register cannot supply it safely because the two debounce paths can differ.

On corrupt/failed transactions, sequence gaps, overflow, or controller reset,
the consumer releases its old held keys and clears queued actions, repeat and
sticky state. Recovery checks both snapshot pages and status for matching
sequence/overflow values. Queued pre-snapshot events are discarded; keys held
at recovery/startup/app boundaries are suppressed until release. This deliberately
does not turn uncertain held keys into fresh text, game movement or F10 actions.
The same rule covers physically held modifiers. A fresh press works normally.
Retries are paced at 100 ms; no fallback into a stale legacy FIFO after the new
stream has been selected. Periodic status checks run every 250 ms. No controller
power, RTC, output or GPIO command is issued by this input path.

The optional PicoOS STM32 firmware should improve physical event reporting,
not absorb shell interaction policy. Its extended event stream should provide:

- monotonically increasing sequence numbers and an overflow indication;
- stable physical key identities with explicit press and release transitions;
- a modifier snapshot and a complete held-key bitmap for resynchronization;
- an event-available interrupt that can also wake a sleeping RP2350;
- a separate short-power-button event while preserving long-press shutdown;
  and
- diagnostics for stuck keys, rollover limits, queue loss, and matrix faults.

The complete controller scope, including recovery, power, RTC, telemetry,
backlights, headphone state, diagnostics, and validation, is defined in
`STM32_FIRMWARE_PLAN.md`. Scheduled wake is not part of that firmware plan.

On a sequence gap or overflow, PicoOS reads the complete held-key snapshot,
repairs its state, clears stale repeat/sticky state, and resumes without leaving
a modifier or movement key stuck. The STM32 owns matrix scanning, debounce, and
truthful physical transitions. PicoOS continues to own repeat and acceleration,
sticky modifiers, text translation, Backspace/Escape semantics, shortcuts, F10
exit, and game-facing normalization so firmware and simulator stay equivalent.

The active stock-derived plan preserves factory registers beside the new
endpoint. A known-good factory image and proven recovery path remain mandatory.
The private extension remains provisional; matching controller/OS builds must
be used when that contract changes.

## Validation still required

### Startup recovery (2026-11-18)

The resident shell now retries an unavailable keyboard once per second. A failed
first I2C probe no longer permanently disables input. Once detected, it starts
the sampling worker, restores configured backlighting and refreshes battery
telemetry. A failed worker allocation is retried at the same bounded cadence;
the existing synchronous polling fallback remains available meanwhile. A healthy
worker is never recreated. Probing reads the non-consuming factory ID/state
register 0x04 instead of consuming a queued key event from FIFO register 0x09.

`calc_keyboard_startup_tests` checks delayed discovery, allocation failure,
bounded retry cadence and no duplicate workers. A restricted storage-only
`-KeyboardProbeFailures 3` build can inject failed startup probes before normal
I2C access; see DEVELOPMENT.md. This exercises recovery, not an electrical
power-sequencing fault or runtime stuck-key recovery. Physical results belong
in the dated hardware proof, not inferred from host tests.

Host tests cover repeat timing, acceleration, release cancellation, controller
HOLD suppression, sticky Shift/Alt, physical modifier holds, cancellation, and
non-repeating action keys. Both firmware targets cross-build the same policy.
When the user's PicoCalc arrives, `docs/HARDWARE_TEST.md` must verify the actual
STM32 event order, key codes, rollover behavior, sequence-gap recovery, wake
signalling, and perceived repeat cadence before this behavior is called
physically complete.
