# Bluetooth host output — provisional ABI 0.26

The OS owns the standard composite HID descriptor, bonding, host identity,
report queues and radio lifetime. Apps use `CalcApi::bluetooth_hid`; they never
include BTstack or handle bond keys. This is the shared keyboard/mouse/media
service, now including gamepad output, not an application-specific GATT profile. Arbitrary app-defined GATT
remains the separate `ble_data` service.

Check `calc_bluetooth_hid_is_available(api)`. Availability means the build
supports the service; the user's Bluetooth preference can still be off.

| Call | Contract |
|---|---|
| `peer(index, out)` | Enumerate up to eight saved BLE/Classic peers by alias/name. Select a computer/HID host, not an arbitrary saved peripheral. `NOT_FOUND` ends enumeration. `WOULD_BLOCK` means the radio/bond store is waking; retry while yielding. `PERMISSION_DENIED` means disabled in Settings. |
| `open(peer_token, &session)` | Explicitly chosen host only. Opens asynchronously; never automatically pairs or tries another saved host. The token is run-local and must not be saved as an app preference. |
| `status(session, out)` | Initialize `struct_size`. Reports idle/waiting/connected/closing/failed/host-suspended, subscription mask and queued reports. Bits0/1/2/3 mean keyboard/pointer/consumer/gamepad. An expired or revoked session reports `INVALID_STATE`. |
| `keyboard(session, report)` | Copy modifiers plus six HID usages. Reserved byte must be zero; usages/duplicates are validated. Send a neutral report to release keys. |
| `pointer(session, buttons,x,y,wheel)` | Relative motion, each component −127..127; buttons bits0..4 only. Out-of-range values are rejected, never clamped. |
| `consumer(session, usage)` | Supported usages: release0, play0xB0, pause0xB1, next0xB5, previous0xB6, stop0xB7, play/pause0xCD, mute0xE2, volume up0xE9, down0xEA, AC Home 0x223 and AC Back 0x224. |
| `gamepad(session, report)` | `CalcGamepadReport`: sixteen button bits, reserved zero, absolute X/Y/Rx/Ry axes each −127..127. Out-of-range input is rejected; zero is neutral. Six-byte HID report ID 4. Uses the same bounded queue and selected-host ownership. |
| `close(session)` | Stop advertising, release held input where possible, disconnect, then release resident ownership. F10/app cleanup also invokes this path. |

Only a matching authenticated saved bond with encryption may receive HID input.
For BLE, the selected host must connect and subscribe before reports can be accepted.
For Classic, PicoOS opens outgoing control/interrupt channels to the selected
authenticated SSP-bonded host and enables all four reports after channel setup.
Classic advertises a standard SDP record only while that profile is owned, uses
report mode (not boot mode), and rejects unsolicited incoming HID channels. It
supports GET_REPORT and report-protocol negotiation; unsupported requests receive
an explicit handshake error. Send failures terminate rather than losing or
replaying relative motion. A 20-second connection deadline and bounded neutral
release/disconnect run on radio timers. This is the same app API, not a second
application-specific Bluetooth profile.
The single bounded queue has sixteen reports. `WOULD_BLOCK` means a report was
not accepted: preserve it and retry, without blocking the input/F10 loop. Do not
collapse a down/up pair or replay relative motion after an uncertain transport
failure. Success means resident acceptance, not proof that the host application
consumed the input. During close, radio ownership outlives the app token until
release/disconnect completes. Switching to another profile while closing returns
busy. Generic GATT and HID cannot own the radio simultaneously.

F5 → Bluetooth: F6 enables/disables and saves that preference; F1 opens a bounded
host-pairing window. Both that window and BLE reconnect advertise the full name
`PicoOS Keyboard`, HID service UUID `0x1812` and Keyboard Appearance `0x03C1`
in the primary advertising packet so a host can classify it before connecting.
Confirm the displayed code. After a successful bond, Settings keeps the incoming link available for HID service discovery for up to 60 seconds. Opening the same authenticated host from Keyboard reuses the link and its subscriptions. The host can disconnect earlier. A newly saved host prompts for
an alias. F3 renames; F4 forgets; F2 scans nearby devices. Discovery holds at most
eight rows to preserve standard-board SRAM. Enabling alone does not advertise.
The radio sleeps after fifteen idle seconds and wakes for a requested operation.
The shared Wi-Fi chip is not shut down by Bluetooth idle handling.

BLE keyboard enrollment uses the board's public address and a 30–50 ms advertising
interval. Saved-host reconnect uses that same local identity and advertises at
20–30 ms for 30 seconds, then at 1–1.5 seconds while the user keeps that host selected.
Link loss restarts the fast interval on the same app session and clears queued input.
The HID NormallyConnectable bit is clear because closing Keyboard releases the radio.
A host Suspend inhibits input until Exit Suspend on the existing link; resume sends neutral reports first.
The HID identity includes Battery Level, PnP ID and Service Changed. A subscribed
bond receives a full-range indication after its previously acknowledged keyboard schema changes.
Unbonded app-defined servers retain their separate schema-derived identities.
Active scanning is open, connection requests are
filtered to the selected bond, and the transport checks the encrypted peer before
sending any reports. The intervals follow [HID over GATT tables 5.1 and 5.2](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/HOGP_v1.0/out/en/index-en.html).
After a BLE Keyboard attempt, F5 → Bluetooth shows the last stage reached
and, when available, the controller's hexadecimal disconnection reason.

`apps/usb-keyboard` is the concrete app example: USB remains the default, and
Bluetooth requires choosing a named host and pressing Enter or F2. Break pauses;
F10 exits and releases. Current HID has input reports only, so Bluetooth host
Caps Lock feedback is unavailable; leave host Caps Lock off for matching case.
Keyboard uses the consumer report for media mode. The optional trailing
`preference_key` callback returns an opaque 64-bit key for the selected bond.
Use it for per-host preferences across launches. Check the subtable size before
using this callback. Session and peer tokens are scoped to the current run.

The real ATT/HID and Classic L2CAP adapters are exercised by host tests, and the Keyboard UI test
uses a fake radio sink that cannot type into Windows. Real pairing, privacy
address reconnect, Classic host acceptance, counterpart behavior and runtime memory are physical
acceptance items. No Bluetooth hardware acceptance is implied by compilation.
