# Keyboard Mouse Mode — 2026-11-24

Physical acceptance update: user approved mouse operation on development PC,
typed from Calc, and then confirmed operation on the formerly failing PC.
Basic wired keyboard/mouse and affected-PC recognition are PASS. No additional
retest requested; individual drag/idle-wake assertions were not separately
reported. Bluetooth pointer acceptance remains separate. Preparation and
installation notes below retain their historical context.

Update: corrected USB-order firmware and all28 packages are now installed and
hash/readback-verified after the user returned the device. Windows on the
development PC enumerates keyboard+mouse successfully; launcher is visible and
all USB sessions are closed. Controller unchanged. See USB_ENUMERATION_2026-11-24.md
for exact installed UF2 and evidence. Earlier away/uninstalled notes below
describe preparation; physical mouse and affected-PC acceptance remain pending.

Scope: standard Pico 2 W, Keyboard0.3.0 and PicoOS ABI0.28. The user took the
Calc away during development; no device access, flash, app transfer or host
mouse injection is authorized while it is away. Controller53540111 is unchanged.

## Behavior and decisions

- Explicit Enable is still required. Ctrl+] switches keyboard/mouse modes.
- Arrows move at 3 pixels per20ms, rising to6 after600ms and10 after1500ms.
  Enter/Alt are left/right buttons; holds allow dragging. Physical release ends
  the button state independently of sticky modifiers.
- The shortcut and mouse actions do not become host keystrokes. Switching sends
  neutral keyboard/pointer state, clears the app's held-key map, and blocks old
  held mouse keys until release. Shift+Esc pauses; F10 closes/reclaims output.
- USB adds a separate non-boot HID mouse interface4/endpoint0x84 beside the
  existing boot keyboard3/0x83, CDC0/1 and reset2. Report size5, packet size8,
  interval5ms, device revision0x0222. Relative GET_REPORT deltas are always zero.
- `CalcKeyboardOutputApi::pointer` shares the explicit session and one ordered
  queue with keyboard reports. Eight compact report entries fund the additional
  TinyUSB interface while preserving the49152-byte resident libc headroom gate.
  Backpressure never silently overwrites a press/release. Close, sleep and fault
  cleanup prioritize neutral states for both endpoints. New enumeration revokes
  ownership. Existing permission-gated USB remote wake also covers pointer input.
- Bluetooth uses its existing selected-host pointer service and subscription
  state; no new Bluetooth profile or controller protocol is introduced.
- Mode/hint/status labels update partially; arrow motion does not redraw the page.
- ABI0.28 is a coordinated provisional contract update. All in-repository app
  manifests/template and host/device consumers rebuild together. No flash-layout
  change, dependency update, or Plus-board work.

## Verification

Seven focused suites PASS: actual USB adapter, shared report queue/mapping,
Keyboard USB/Bluetooth UI, ABI availability, manifest decoding, package stream,
and launcher package discovery. Coverage includes pointer bounds, wrong-endpoint
completion, ordered mixed reports, both-interface cleanup, first click/release
through host wake, Ctrl+] consumption, held-arrow acceleration, physical Alt
release, partial repaint and selected Bluetooth pointer routing.

Full host tools/simulator/apps/tests cross-consumer build PASS. The manifest test
had a hardcoded ABI27 expectation; it now checks the current declared ABI. Initial
packaging with the old host packer was rejected; the rebuilt packer is required.
No stale output from that rejected pass is used in the candidate.

Standard everyday Pico firmware with capture/controller-update/Bluetooth-data
build and existing stack/flash/headroom gates PASS: resident1312244 bytes,
libc49176 bytes (49152 minimum), scratch X/Y1088 bytes each. Linked descriptor
inspection confirms134-byte configuration, five interfaces, keyboard0x83,
mouse0x84, remote-wake attribute0xa0 and device revision0x0222.
UF2 SHA256: `8F54CB26EC941626CB5799DCFBA41A4BBAF088FB0C146B774BC9E0D6B8F7EA96`.

Rendered actual-app mouse screen inspected: readable labels, no clipping or
overlap. Capture: `build/mouse-mode-preview.png`; no device screenshot claimed.
Logs: `build/mouse-mode-{host-build,host-final,pico-build,tests}.log` and
`build/mouse-mode-usb-descriptors.txt`. Host tests use report sinks; they do not
prove physical USB enumeration or pointer feel.

All28 native packages rebuilt forABI0.28 and strict validation/stack gates PASS.
Keyboard0.3.0 is91488 bytes; entry3664 + largest helper240 +8192 allowance fits
its16384-byte stack. Package SHA256:
`507BD925FDD46910AFA610509CE6D993874ED55ECF83C9E1090D142EA928C675`.
Logs: `build/mouse-mode-apps-build.log`, `build/mouse-mode-app-stack.log`.
The validation runner checked each exit status (successful validator is silent).
Staged set: `outputs/PicoOS Mouse Mode - 2026-11-24`, including SHA256SUMS,
ordinary same-layout Pico update and all28 apps. No controller package is staged.

## Grouped physical acceptance after installation

No checks are requested while the user has the device away from the computer.
Once the matching candidate is installed:

1. Enable Keyboard over USB. Type a short string, use Ctrl+] to switch, move
   with arrows, click with Enter/Alt, and drag a harmless test-window title bar.
2. Switch back with Ctrl+], confirm ordinary typing/arrows return, then pause
   with Shift+Esc and exit with F10. Check that movement/buttons stop and the
   mode labels stay steady. Stop on any stuck input or unexpected host action.

Bluetooth physical Mouse Mode remains a separate optional acceptance gate;
host routing tests do not establish radio/peer acceptance. The previously
affected PC's USB suspend check and standby current/drain gate remain open.
