# USB screenshots and optional test input

Updated 2026-11-20. Everyday PicoOS retains screenshots independently of remote
keystroke injection. The default everyday build includes capture and excludes
the keyboard injection hook. A separate explicit test build can enable both.
Historical deployments and early proofs: [REMOTE_UI_HISTORY.md](REMOTE_UI_HISTORY.md).
Current artifact: [EVERYDAY_FIRMWARE.md](EVERYDAY_FIRMWARE.md).

## Build and use

```powershell
# Everyday firmware: screenshots, no remote input.
.\scripts\everyday-firmware.ps1
.\scripts\remote-ui.ps1 -Action Capabilities
.\scripts\remote-ui.ps1 -Action Screenshot -OutputPath build/calc-home.png

# Explicit unattended-test image, when remote input is needed.
.\scripts\everyday-firmware.ps1 -RemoteInputForTesting
.\scripts\remote-ui.ps1 -Action Key -Key F5
.\scripts\remote-ui.ps1 -Action Key -Key Tab -Modifiers 4  # Alt+Tab
.\scripts\remote-ui.ps1 -Action Text -Text 'example'
.\scripts\remote-ui.ps1 -Action Key -Key F10
```

These commands build/package firmware; they do not flash it. Default output is
`outputs/PicoOS Everyday - Pico 2 W.uf2`. The test output is
`outputs/PicoOS Remote Input - Pico 2 W.uf2`. Controller maintenance and the BLE
data service belong to the everyday image. Capture-only and remote-test build
caches are respectively `build/firmware-pico2w-validation-storage-capture-controller-update-bluetooth-data` and
`build/firmware-pico2w-validation-storage-remote-ui`. Only build the selected
variant. Restore the default everyday image when remote testing is finished.

The lower-level firmware script accepts `-ScreenCapture`. `-RemoteUiTest`
implies capture and still requires the existing compatible validation profile.
The default bare bring-up build has neither feature. Application integrity,
ABI, fault recovery and safe-mode restrictions are unchanged in every variant.
No remote command bypasses the normal launcher to execute arbitrary code.

COM11 is the current Calc port; use `-Port` if it changes. Close other serial
clients first. Keep `remote-ui-frame.ps1` beside the client. Existing PNG files
are preserved unless `-Force` is supplied. The client queries capabilities before
capturing or requesting keys, and fails clearly if input is disabled. Older
provisional firmware without CAPS requires its matching older client or an update;
there is no compatibility fallback that guesses whether injection is enabled.

## Capture behavior and limits

LCD RAMRD reads actual RGB666 display-controller memory one 320-pixel row at a
time, at 1 MHz, restoring the write clock after each row. Four bounded hex
segments stream each row over USB; SHA-256 covers the entire frame. The PC
requires all 1,280 ordered segments and a successful completion before saving
PNG. No full-screen framebuffer or SD screenshot file is allocated. The two LCD
read/write row buffers use checked lower scratch SRAM, separated from SDK stacks.

Capture pauses foreground execution for several seconds. Background RTOS services
continue. This is a settled image, not video, a repaint trace or a latency test.
It cannot establish panel appearance, backlight, tearing or visible flicker.
Normal display writes retain their clock/DMA behavior afterward. A small Windows
capture/view/save app is built at `outputs/PicoOS Screenshots/PicoOS Screenshots.exe`.
It offers Capture/Cancel/Save PNG/Copy and uses only OPEN/CAPS/SNAP/CLOSE.
Complete dimensions, row order, hex data and SHA-256 must pass before an image
replaces the prior capture. It never sends keys or installs files. Build/test:
`scripts/screenshot-viewer.ps1 -Test`. Offline checks and offscreen UI inspection
pass; device capture/cancel/save acceptance remains pending. PowerShell remains
available for scripted use.

The connected USB host can request a screenshot; this is not an authenticated
remote-network service. Use one serial owner. At the launcher, capture and PFT1
file maintenance exclude one another. While an app is foreground, capture is
polled at its existing input/present ABI calls, on the same foreground path as
screen drawing. An app that stops polling cannot be captured through this hook;
normal watchdog/recovery still applies. No concurrent LCD task is added.

## Protocol

`PUI1 <8-hex-token> <hex-sequence> OPEN|CAPS|SNAP|KEY <code> <modifiers>|CLOSE`

Sequence 0 opens a session; subsequent sequences increase exactly. CAPS replies
`OK CAPS SNAP` for everyday capture-only, or `OK CAPS SNAP KEY` for a test image.
KEY always replies `ERR DISABLED` in capture-only firmware, including a direct
request that bypasses the PC client's capability check. The physical keyboard
has no remote-input consumer in that build. This is separate from USB Keyboard,
which sends app-authorized keyboard reports *to* the computer.

One session and one test tap are allowed at a time. Lines are limited to 96 bytes;
sessions expire after 30 seconds idle. Capture has a 15-second deadline with
USB-disconnect checks and per-row watchdog servicing. A test tap sends down and
up, with KEY_DONE after delivery. Unstarted taps are discarded on disconnect;
a delivered press retains its release. Never replay an unacknowledged action.

Named keys: Enter, Backspace, Tab, Escape, Left/Up/Down/Right, Home, End, Delete,
Break, Space and F1..F10. Text is printable ASCII; modifiers are Shift=1,
Control=2, Alt=4. Test taps enter downstream of physical keyboard normalization;
they do not validate STM32 scanning, sticky modifiers or physical repeat timing.
Inspect state before any dependent action, especially writing or printing.

## Verification

`calc_remote_ui_tests` checks bounds, sessions, sequencing, tap lifecycle,
maintenance exclusion, capture failures, capability advertisement, default input
rejection and disconnect/timeout recovery. `tests/host/remote-ui-frame-test.ps1`
checks dimensions, missing/reordered/duplicate/truncated data, hex/digest failures
and disconnects. `scripts/remote-ui-exclusion-test.ps1` is the read-only actual
PUI/PFT exclusion/reopen check. No physical flicker claims follow from captures.
Current split/deployment evidence is recorded in
[OS_READINESS_2026-11-20.md](../proofs/OS_READINESS_2026-11-20.md).
