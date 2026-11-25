# Bluetooth HID engine and BLE transport lab — 2026-11-15

## Implemented

- `sdk/include/calc/bluetooth_hid.hpp` and `sdk/src/bluetooth_hid.cpp` provide
  an allocation-free, private resident report engine. One selected HID session
  owns keyboard, relative pointer and media-control state. Authentication and
  individual subscriptions gate submission. Invalid/duplicate keyboard usages,
  unsupported media usages and out-of-range pointer fields fail explicitly.
- A fixed 16-report queue preserves transitions and reports backpressure.
  Cancellation replaces pending input with neutral states, even at capacity;
  completion or a wrapping-safe 250 ms deadline requests disconnect. Stale
  session callbacks cannot affect a different owner. Send failure, subscription
  loss and link loss clear or revoke work. Get Report preserves held buttons
  but never replays relative motion.
- `firmware/src/bluetooth_lab/hid_lab.cpp` replaces the keyboard-only lab's
  custom press/release state machine with that engine and three authenticated
  HIDS input characteristics. Explicit serial commands exercise F24, mouse
  movement/buttons and play/pause. No automatic keyboard forwarding occurs.
- Before radio startup, the lab checks descriptor lengths using BTstack's
  parser and verifies generated report IDs, lengths, types and characteristic/
  subscription handles. A 30-second explicit advertisement window admits only
  one connection; pairing has its own 30-second timeout. Cancel attempts neutral
  reports before disconnect; suspend closes the session. Oversized serial lines
  are discarded through newline instead of interpreting a suffix as a command.

This implements the reusable HID engine and BLE lab transport, **not the public
application service**. Production must use the OS selected saved host, resolved
bond identity, alias flow and lifecycle owner. The lab instead tests an explicit
operator-opened pairing window with run-local tokens. It must not be mistaken
for the production peer-selection policy. Bluetooth production activation stays
off; ABI 0.20 and existing application packages are unchanged.

## Verification

- Release host configure/build/test: **96/96 passed**, including new
  `calc_bluetooth_hid_tests`. The Plus-only test remains deferred/off.
- Independent descriptor short-item traversal verifies balanced collections,
  report IDs, bit lengths and relative mouse fields. Golden report bytes verify
  keyboard modifiers/usages, signed pointer deltas and little-endian media data.
- Tests exercise wrong peers, stale handles, authentication/subscription gates,
  malformed inputs, full-queue retry, cancellation while full, neutral states,
  no movement replay, subscription loss, uncertain-send failure, disconnect,
  deadline wrap/idempotence and 4,096 press/release queue wraparound cycles.
- Standard Pico 2 W composite Bluetooth lab cross-build passed with project
  warnings treated as errors and Arm stack reports. Largest individual frame
  in the new engine/adapter: **48 bytes**; this is not a complete stack bound.
- Standard resident firmware also rebuilt successfully: **996,688 BIN bytes**,
  **59,852 bytes initial libc headroom**, unchanged. Its existing frame/flash/
  RAM guards pass. The new transport is lab-only and was not enabled in the OS.
- No Plus build, hardware flash, actual Bluetooth connection, host input
  injection, or physical acceptance was performed in this session.

## Measured lab artifact

| Measurement | Value |
|---|---:|
| Standard Release lab BIN | 522,932 bytes |
| ELF text | 527,024 bytes |
| ELF data | 0 bytes |
| ELF BSS | 56,676 bytes |
| HID engine object, Arm | 216 bytes |
| Composite descriptor | 124 bytes |

The lab image includes discovery/manager modes, CYW43, both BTstack transports
and its own runtime. Its whole-image size is **not** the incremental cost of
adding HID to the resident shell. The 216-byte engine is only the portable
state/queue, not the Bluetooth transport's total RAM cost.

UF2: `build/bluetooth-lab-pico2w/picoos-bluetooth-lab.uf2`.
SHA-256: `0E2961AE782E7F9ADBEF64EB09BC928D39B2FB5645B93721C57EA76A805B1346`.
Logs: `build/bluetooth-hid-host.log`, `build/bluetooth-hid-lab.log`,
`build/bluetooth-hid-resident.log`.

## Remaining work

1. Integrate the selected saved-host admission policy and bond/alias manager
   with a production HID transport. Do not reuse the lab's open pairing window
   as the app connection policy. Keep other saved hosts unable to seize a session.
2. Add the coherent app ABI, simulator service and actual foreground cleanup
   wiring, followed by all affected package/consumer rebuilds.
3. Physically verify authenticated pairing, report parsing, host actions,
   cancel/release, reconnect, loss/suspend behavior and radio coexistence.
   `QUEUED_TO_RADIO` is local transport acceptance, not remote receipt; neither
   host delivery nor release delivery can be guaranteed on a broken link.
4. Add gamepad, Classic HID, HID host, GATT client and RFCOMM in measured stages.
   Boot keyboard protocol and keyboard LED output are also not implemented.

See `docs/BLUETOOTH.md` for the serial commands and physical acceptance procedure.
The HID descriptor follows the [USB-IF HID specifications and usage tables](https://www.usb.org/hid).
Transport API behavior was checked against the repository's pinned
`pico-sdk/lib/btstack/src/ble/gatt-service/hids_device.{h,c}` and event definitions;
no dependency version was changed.
