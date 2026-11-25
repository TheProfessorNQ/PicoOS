# USB keyboard host-suspend correction — 2026-11-24

The user reported that Keyboard could not enable on another computer but worked
on this development PC. Inspection found a definite resident defect: TinyUSB
host suspend called connection(false), revoked output and disabled the app's
Enable button. This is not proof that suspension caused that other PC's failure.

## Implemented correction

- Host suspend/resume preserves configured connection, owner and ordered queue.
- USB configuration advertises remote wake; device revision is0x0221.
- Explicit Enable or accepted key input can request remote wake when the host
  permits it, no earlier than5ms after suspend, once per suspend interval.
  Status polling services pending wake without relying on absent SOF events.
- Report submission remains in TinyUSB callbacks. Only the bounded SDK remote
  wake operation can run from foreground, under the existing critical section
  masking local USB/scheduler IRQs. Both foreground and USB run on core0; this
  assumption must be revisited if their affinity changes. Pinned SDK wake code
  checks state/permission and sets RP2350 resume/SOF bits; it does not block or
  pump USB tasks. No upstream dependency modification.
- A host refusing wake returns PERMISSION_DENIED; app says USB ASLEEP - WAKE
  COMPUTER. Enable completes automatically after a pending wake/initialization,
  bounded to5seconds and cancellable by Escape/F10.
- Disconnect/new enumeration and uncertain report failure still revoke output.
  Mount explicitly resets ownership even without an earlier unmount callback,
  preventing replay after a cable change while mainboard power keeps Pico alive.
- No ABI layout, Bluetooth, controller53540111, radio, or device-sleep change.

## Verification and installation

Three focused suites PASS: actual resident USB adapter, keyboard output queue,
actual Keyboard UI. Cover permission refusal, no-SOF wake, minimum idle delay,
first press/release ordering, retained enabled state, failed-transfer revocation,
100 reconnects, re-enumeration without unmount, one-click pending enable,
cancellation and bounded timeout; existing Bluetooth route/UI checks also pass.
Logs: build/usb-keyboard-suspend-tests.log and corresponding host/ui build logs.

Standard firmware build/stack/flash gates PASS:1311524B resident,49156B libc
headroom. Linked configuration descriptor bytes include attributes0xA0 (remote
wake); linked device descriptor bcdDevice0x0221. Firmware artifact:
build/standby-20261124/picoos-usb-keyboard-suspend.uf2,
SHA256 6C4AA63BBE4E7E9AA944C3A06CDB39C2C88FF63A38AE2A73E85E333C5315D237.

Keyboard0.2.1 hybrid package82616B passes strict validation and stack check:
2936B entry +192B helper +8192B service allowance within16384B budget.
Package SHA256 73E0DD6F15B3E5D284FA798312055DA84D5A7ADBAB20E54F254E83BE187953F5.
Previous package backed up as build/usb-keyboard-before-suspend-fix.capp.
New package uploaded/hash-verified to /apps/usb-keyboard.capp. Pico flash/readback
verified (build/usb-keyboard-suspend-install.log). Controller unchanged.

Windows enumeration after install: Composite, CDC COM11, vendor Reset, HID
interface3 and HID Keyboard all Status OK. Serial telemetry recovered. This is
real enumeration evidence on this PC, not physical suspend acceptance on the
other computer. Do not claim that host's original failure is resolved without
a retry there. No keystrokes were injected into Windows for this check.

Remaining focused acceptance: use Keyboard on the previously affected computer,
Enable once, type briefly, leave it idle, and verify the next first key appears.
If the host refuses remote wake, wake it manually and enable again. Report the
exact status if it still fails; no unrelated OS tests need repeating.
