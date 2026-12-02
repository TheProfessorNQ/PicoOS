# Keyboard USB receiver

Use Adafruit 5199, Raytac MDBT50Q-RX. The receiver accepts live keyboard
and mouse reports from the selected Calc over BLE. The computer uses its
standard USB keyboard and mouse drivers. Bluetooth setup on the computer
is unnecessary.

## Install

1. Build with `./scripts/keyboard-receiver.ps1` from the repository root.
   The first build requires the normal bootstrap and `-InstallTools`.
2. Hold the dongle's button while inserting it into USB. Release the button.
   Open `INFO_UF2.TXT` on the removable drive. This build is for board ID
   `nRF52840-MDBT50Q_RX-verD` with S140 6.1.1. Use a matching build if either
   value differs. Copy the existing `CURRENT.UF2` to the PC for recovery.
3. Copy `build/nrf-keyboard-receiver/Keyboard-Receiver.uf2` to that drive.
   The drive disappears and the two HID interfaces enumerate automatically.
   The application image preserves the bootloader and SoftDevice.

## Pair and use

1. Use Keyboard 0.6.0 with PicoOS receiver support. Enable
   Bluetooth in PicoOS Settings. Open Keyboard and select **USB receiver**.
2. Click and release the plugged-in receiver's button three times within
   two seconds. Its LED turns on after the third release and stays on for
   up to 30 seconds. In Keyboard press **F1** during that window. One discovered
   receiver pairs automatically. If several appear, select yours and press
   **Enter**. The first accepted pairing request
   consumes the window. If it expires, repeat the triple click.
3. Use Left/Right to choose among paired receivers. Press **Enter** to type or **F2** to start in mouse mode. **Ctrl+]** switches
   between typing and mouse control. Arrows move, Enter left-clicks and Alt
   right-clicks. **Break** pauses output and **F10** exits.

Each side stores the bond. Subsequent sessions and moving the receiver to a
different computer use the saved pairing. Press Enter or F2 to start each session. The
USB cable and direct Bluetooth host options in Keyboard are independent.

## Wire format

Service `b59c0001-da35-48bf-a14d-0e722792b441` exposes authenticated write-with-response characteristics with the same base UUID.
The original input characteristic uses 0002 in the first group. The media
characteristic uses 0003 and accepts a three-byte frame containing type 3 and
a little-endian 16-bit Consumer usage. Zero releases the key. Keyboard checks
for this characteristic during discovery. Existing receivers support typing and
mouse movement until their firmware is updated.
Payload 1 carries the eight-byte USB boot keyboard report. Payload 2 carries
buttons, signed relative X, Y and wheel. New enrollment uses LE Secure Connections Just Works with a 16-byte key.
The physical window allows the first nearby central to enroll without a PIN
or number comparison. Existing links re-encrypt using the stored bond. A busy USB endpoint returns ATT error 0x11 before
accepting the report. The Calc retries that report in order. For a successful
write, S140 requires the authorization reply to include the update flag and
the complete value. The Calc waits for this reply before sending a release
or subsequent motion. If the stack rejects the reply after USB accepted
the report, the receiver releases held keys and buttons and closes the link.
Link loss also releases held input. The maintenance drive is available only
in bootloader mode.

## App-defined HID inputs

Keyboard 0.8.0 negotiates an input layout over the existing bonded BLE client.
It requests the built-in keyboard, mouse and Consumer Control layout. Other
PicoOS apps can supply additional fields with the SDK helper. For example,
this declares a joystick with signed X/Y axes and eight buttons:

```cpp
#include <calc/keyboard_receiver.hpp>

constexpr calc::receiver::InputField fields[]{
    // ID, application page/usage, field page, usage range, bits/count, min/max, flags
    {3, 1, 4, 1, 0x30, 0x31, 8, 2, -127, 127, 2},
    {3, 1, 4, 9, 1, 8, 1, 8, 0, 1, 2}
};
// In the foreground app, keep the receiver alive for the session.
calc::receiver::Receiver receiver(api, fields);
```

Open the selected receiver bond and call `poll(monotonic_microseconds)` in
the event loop. Once `ready()` is true, `send_report(3, bytes)` accepts three
bytes for this example (X, Y, buttons). Retry a backpressured enqueue and
call `close()` on exit. Keyboard shows the normal peer selection and lifecycle.

The receiver builds standard USB HID input descriptors from usage pages, usage
ranges, field widths, counts, logical limits and Input flags. Extension IDs
3 through 8 share the report-mode mouse interface. A layout can have 16 fields
total. Fields for each report must be adjacent and the total must fill whole
bytes. Each report has at most 19 payload bytes for single-write delivery at
the default BLE MTU. Define zero as neutral for each field. Boot mouse mode
continues to send the three-byte pointer report.

Characteristics 0004 and 0005 carry configuration and input respectively.
Configuration writes are BEGIN (1, protocol version 1, field count), FIELD
(2 and the SDK-encoded field), then COMMIT (3). A changed, complete layout
triggers a USB detach and reattach. The Calc retries COMMIT while the host is
enumerating. An identical layout leaves USB attached. A partial upload drops
on BLE disconnect. Layouts live in RAM. Unplugging restores the default and
the next app connection supplies its layout again. On 0005 the first byte
selects the report and the remaining bytes are the HID payload. ID 0 routes
to the boot keyboard, 1 to the mouse, and 2 to Consumer Control.

Host-to-Calc output reports, feature reports and extra USB interfaces would
require a protocol extension. Physical acceptance is to connect
Keyboard on the new receiver and check typing, pointer movement and one media
keypress. A changed-layout enumeration still needs a custom-profile device test.
