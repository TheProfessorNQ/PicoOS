> Historical snapshot archived 2026-11-20. Earlier pending/current statements may be superseded; use [REMOTE_UI_TEST.md](REMOTE_UI_TEST.md) for the current state.

# USB screen and keyboard testing

Status (2026-11-19): implemented and exercised on the standard Pico 2 W in the
physical Calc, with factory keyboard firmware. Controller-memory captures,
navigation, editing, native app controls, TCP over Wi-Fi and F10 exit pass.
This does not enable remote control in ordinary firmware. Evidence and exact
installed image: [UNATTENDED_2026-11-19.md](../proofs/UNATTENDED_2026-11-19.md).
Current restricted storage remote38F321E8 / nonremote4859DC1F adds resident
eight-profile Wi-Fi setup; see WIFI_SETUP.md and
../proofs/WIFI_PROFILES_2026-11-19.md. Remote BIN1110412/libc49260. Add scans
nearby networks and offers prefilled Save + connect. USB key traces
are suppressed while credential setup is open. Exact app admission is unchanged.
Previous restricted storage remote4503143D / nonremoteF95ED650 adds root-location
aliases for the same everyday app packages, retaining all feature/seal gates.
See LAUNCHER_LAYOUT.md. Remote BIN1075816/libc49372; app flash preserved.
Previous restricted storage remote5FA2A012 / nonremoteE660EB78 admits TCP0.2.2
with packet-independent transcript labels/grouping. Actual controlled Wi-Fi
reply/EOF/reconnect checks pass; user's delayed M0 reply remains unresolved.
See ../proofs/TCP_DELAY_2026-11-19.md. Resident budgets and feature gates unchanged.
Previous update restricted storage remote529F8519 (matching nonremote2E1D68F6)
adds SD startup recovery; exact app admission and package versions unchanged.
Five deliberate mount-probe failures recovered apps, saved settings, file and
resource APIs, USB maintenance and Wi-Fi/TCP without reboot on the Calc. The
separate injected build must be replaced after testing. See
../proofs/SD_STARTUP_RECOVERY_2026-11-19.md for final deployment and pending
battery/USB physical retest. Ordinary builds exclude remote input and injection.
Previous installed restricted storage remote11A292EC admits Thermal Adjust0.4.0
with measured-based correction, deviation and draft-preserving focus commits.
Matching nonremote77AB47B6; startup/settings/app-flash preservation verified,
user passed physical nominal preservation/results/redraw recheck. See
../proofs/THERMAL_CORRECTION_2026-11-19.md.
Previous restricted storage remote14E4C7BD admits Grind Tracker0.6.0
and passes its Quick Points/theoretical-factor local workflows; same resident
budgets as E65BCB7F. See ../proofs/GRIND_QUICK_2026-11-19.md. Other outstanding
physical/network gates remain. Earlier restricted file-exchange image870F33A7 passes picker-driven
SD/SMB paging, rooted listing, import/export, large import, F10 cleanup/reuse and
Wi-Fi/NTP recovery. Its six exact fixtures differ from the storage app catalog;
pin mutation and printing remain locked. A black/frozen screen reported around
the flash transition is unresolved; subsequent diagnostics and workflows pass.
The preserved restricted storage image7516449A also admits Character Map0.3.0 and the
updated Notepad symbol grid; SSH0.3.2 integrated Wi-Fi workflows pass. Earlier
initial implementation evidence remains in `../proofs/REMOTE_UI_2026-11-18.md`.

Product decision (2026-11-18): screenshot capture will be retained in the final
OS, with a small Windows capture/view/save app planned. This is a planning note,
not current production enablement. Remote keystroke injection remains a separate
test feature. See [UNATTENDED_TEST_PLAN.md](UNATTENDED_TEST_PLAN.md).

The standard PicoCalc LCD's RAMRD command supports reading its RGB666 pixel
memory over SPI. The existing isolated LCD diagnostic established the dummy-byte
framing and color samples. The new test HAL reads one 320-pixel row at 1 MHz,
restores the normal write clock after every row, and streams four small hex
segments per row. No full-screen framebuffer or SD screenshot file is needed.
The PC verifies every row/segment and the complete SHA-256 before saving a PNG.

This is a capture of the display controller's actual pixel memory, not a
simulator reconstruction. It cannot show the backlight, panel damage, viewing
angle, tearing during movement, or the visible timing of flicker. Capturing
pauses foreground app execution for several seconds and therefore must not be
used as a benchmark of normal frame timing. Background RTOS services continue.

## Build and use

```powershell
.\scripts\firmware.ps1 -Configuration Release `
  -Stage2FixtureHeader build/validation-storage-kit/fixture-allowlist.hpp `
  -ValidationFeatures storage -RemoteUiTest

.\scripts\remote-ui.ps1 -Action Screenshot -OutputPath build/calc-home.png
.\scripts\remote-ui.ps1 -Action Key -Key F5
.\scripts\remote-ui.ps1 -Action Key -Key Tab -Modifiers 4  # Alt+Tab
.\scripts\remote-ui.ps1 -Action Text -Text 'example'
.\scripts\remote-ui.ps1 -Action Key -Key F10
```

The separate build directory is `build/firmware-pico2w-validation-storage-remote-ui`.
The same test hooks can also be built with `-ValidationFeatures file-exchange`
and `build/validation-file-exchange-kit/fixture-allowlist.hpp` (generate that
kit first with `scripts/stage2-kit.ps1 -Feature file-exchange`). Its separate
directory is `build/firmware-pico2w-validation-file-exchange-remote-ui`. This
route enables the existing SD/SMB exchange tests, not pin mutations or printing.
Both routes retain the normal 48 KiB libc headroom, stack, flash and exact
package-admission gates. A successful build is not device acceptance.
Use its exact matching admitted SD packages; the usual native-launch restrictions
and safe-mode logic still apply. USB does not provide an arbitrary launch command.
COM11 is the current Calc port; specify `-Port` when it changes. Close passive
serial capture/file-transfer clients before opening this client. Screenshot
files are not overwritten unless `-Force` is supplied.
Keep `remote-ui-frame.ps1` beside the client when copying it elsewhere. Its
pure decoder is tested by `tests/host/remote-ui-frame-test.ps1` (also part of
`scripts/verify.ps1`): bad dimensions, duplicate/out-of-order/truncated rows,
bad hex/digest, missing completion and simulated disconnects all fail closed
before a PNG is written.

Named keys: Enter, Backspace, Tab, Escape, Left/Up/Down/Right, Home, End, Delete,
Break, Space and F1..F10. Text accepts printable ASCII. Modifier mask: Shift=1,
Control=2, Alt=4, combinable. These are normalized input taps downstream of the
physical keyboard policy; they test application/resident handling, not STM32
scan codes, debounce, sticky modifiers or physical typematic timing. Each tap
delivers a down and up event. The host waits for KEY_DONE before sending another.
If USB disappears after a down event, the release is still delivered; taps not
yet started are discarded. Human input remains available and F10 follows the
normal resident exit path.

## Protocol and ownership

`PUI1 <8-hex-token> <hex-sequence> OPEN|SNAP|KEY <hex-code> <hex-modifiers>|CLOSE`
is separate from PFT1. Sequence0 opens, then exact increasing sequences prevent
duplicate tap delivery. There is one session and one tap at a time; idle sessions
expire after30 seconds. Input lines are capped at96 bytes. Screenshot transmission
has a15-second deadline and disconnect checks, with watchdog servicing per row.
The host checks BEGIN dimensions/format, all1280 ordered segments, END digest and
the successful completion response. It does not retry keys after a lost reply.

The launcher feeds both parsers, with mutually exclusive maintenance sessions.
While an app is foreground, only the test UI protocol is polled from its existing
input/present ABI calls. All screen access and injected events remain on the
current foreground execution path; no new concurrent LCD writer or RTOS task is
introduced. An app that stops polling/presenting cannot be remotely controlled
through this hook; the existing watchdog/recovery mechanism still owns that case.
The production build has no remote parser, pixel-read method or key hook.

## Acceptance boundary

Use this route for menu/form layouts, text entry, numerical results, control
state, application transitions and device network results. Inspect each captured
screen before sending actions that depend on its contents. Do not automatically
repeat an action whose acknowledgement was lost, especially printing, pinning
or file deletion. A capture is a settled image, not video or a repaint trace.
Keep the existing host damage/pixel tests for incremental drawing, and retain
short human checks for visible flicker and physical keyboard behavior.

The first hardware session verified Slider Right/Left/None readouts, 11/21 ticks,
Home/End limits, Alt+Tab, and clean native-app F10 exit. TCP Terminal connected
over Wi-Fi to the user's authorized Keyence emulator at 192.168.2.55:64000,
sent M0 with CRLF and displayed twelve returned values. Its original endpoint
was restored, the connection closed, and the device left at the launcher.

The current separate build adds 3,072 bytes of resident flash and 1,592 bytes of static
RAM versus the matching restricted storage build. It streams rows instead of
allocating a 320x320 framebuffer. Current captures take several seconds; normal
display writes retain their existing clock/DMA behavior after each row read.

Host protocol checks cover malformed/oversized lines, wrong tokens, duplicate
sequences, invalid codes/modifiers, maintenance exclusion, capture failure,
tap delivery and cancellation before/after a press. Physical captures and device
workflow results must be recorded separately in the tracker/proof.
At the launcher, `scripts/remote-ui-exclusion-test.ps1` performs a read-only
device test of PUI/PFT mutual exclusion and reopen after close. It sends no keys
or file writes. A serial timeout during busy SSH negotiation was observed; a
subsequent screen capture confirmed normal password state, with no reset. Do
not replay unacknowledged keys to work around busy foreground execution.
