# App-owned Bluetooth clients — provisional ABI 0.26

These are resident services, independent of the foreground drawing loop. Apps
select an explicit peer by its displayed name/alias, then use an opaque session.
They must poll while yielding and handle busy/error results. No app callback or
app-owned buffer is retained. Only one Bluetooth profile owns the radio at once.
Enabling Bluetooth does not keep it awake; operations wake it on demand.

The definitions are in `sdk/include/calc/api.h`. Use the corresponding
`calc_*_is_available` helper before accessing each API. The Windows simulator does
not expose these three client services; radio-free host tests exercise the actual
resident adapters against controlled BTstack events. Those tests are not physical
interoperability acceptance.

## BLE central / GATT client

`api->ble_client` supports scan, named saved/discovered peer enumeration, explicit
connection, primary-service/characteristic discovery, reads, writes, commands,
and notification/indication subscription. The `saved` selector must be used
consistently between `peer` and `open`. Stop scanning before opening a peer.
Tokens are temporary; never save them as durable addresses.

Initialize `struct_size` in requests and events. Submit one request at a time;
`WOULD_BLOCK` means it was not accepted. A successful request emits zero or more
results followed by COMPLETE. UUID bytes use canonical big-endian order.
CHARACTERISTICS uses the discovered service's start/end handles. SUBSCRIBE uses
the characteristic's value/end handles and properties, and subscription 0 (off),
1 (notify) or 2 (indicate). At most four listeners are supported. A failed CCCD
write rolls back a newly created listener.

Writes copy at most 20 bytes, compatible with default ATT MTU 23. Longer messages
are an app protocol: submit successive chunks after completion. Event values
are bounded at 64 bytes; the event queue holds 32 entries. Overflow or oversized
data produces a terminal FAULT and disconnects instead of silently dropping data.
Read-long/prepared-write, arbitrary descriptor discovery and MTU negotiation are
not provided by this API.

Event `status` depends on `kind`: LINK carries `CALC_BLE_CLIENT_*` state; COMPLETE
carries ATT status (0 means success); FAULT carries a `CalcResult` represented in
the unsigned field. Compare FAULT status to `(uint32_t)CALC_ERROR_*`. A write
command's completion means local transport acceptance, not a peer acknowledgement.
Connection timeout is 20 seconds; request timeout is 10 seconds. Cleanup retains
ownership until disconnect; a stalled cancellation powers down Bluetooth after
five seconds. Wi-Fi is not powered down by this operation.

This generic client permits unpaired services. It does not silently pair or
confirm security prompts. Use Settings for explicit supported pairing first when
the peripheral requires a bond.

## Classic RFCOMM serial client

`api->bluetooth_serial` lists saved Classic peers. `open(peer, channel, &session)`
requires an authenticated Classic bond. Channel 1–30 is explicit; channel 0 uses
SDP to find a unique Serial Port Profile service (UUID 0x1101). No service or
multiple different channels is an error; the OS does not guess a target.

`write` copies a complete chunk of at most 512 bytes or returns WOULD_BLOCK.
The transport splits it by negotiated frame size, sending from radio callbacks.
Do not resubmit accepted bytes. A failed send terminates the stream because
delivery is uncertain. `read` is an ordered byte stream, not a line reader; CR/LF
interpretation belongs to the app. The 1024-byte receive ring uses RFCOMM credits
to pause incoming frames while the app is busy. Oversized/protocol-invalid frames
fail explicitly. The connect deadline is 20 seconds, followed by bounded cleanup.

This is a client, not an incoming RFCOMM server. Legacy PIN-only/unauthenticated
serial adapters are not admitted by the current pairing policy.

## External keyboard/controller input

`api->bluetooth_input` connects to one selected saved BLE or Classic device in
HID report mode. Pair it in Settings first. BLE requires an authenticated Secure
Connections bond; Classic requires an authenticated SSP key. Settings can show
a passkey to type on the other keyboard, or request numeric comparison. New
pairing is not implicitly accepted while an app is connecting.

Poll `CalcBluetoothInputEvent`. LINK/CONNECTED means descriptors are ready and
report admission has begun. REPORT carries the HID report bytes, including the
report ID when the descriptor declares one; transport framing and the BLE
helper's synthetic zero ID are removed. The `service` index selects one of at
most three BLE HID services (Classic uses 0). Reports arriving before CONNECTED
are not application input.

Use `descriptor(session, service, offset, ...)` to copy the report descriptor in
chunks. The OS owns the backing data for the connection. Total descriptor
storage is 1024 bytes; a completely filled buffer is rejected because the pinned
library does not expose its descriptor-overflow flag. Reports are at most 64
bytes; 32 are queued in order. Overflow is a visible terminal fault/disconnect.
The app interprets HID usages; this service does not inject keys into the global
PicoCalc keyboard stream or automatically map arbitrary gamepads.

Connection/discovery has a 30-second deadline. Close/F10 revokes app access
immediately, but descriptor storage stays alive until the radio library has
retired the connection. Delayed re-encryption after cancellation cannot reopen
the profile. Input and output roles are separate: use `bluetooth_hid` for BLE or
Classic HID device/output, described in `BLUETOOTH_HID_API.md`.

## Memory and acceptance

Large client queues/descriptors are allocated on open, not permanently at boot.
Allocation failure is explicit. The generic BLE server likewise allocates its
RX/TX queues with its profile. Core HCI state and bounded core pools remain
statically accounted. Only BTstack's memory-allocator translation unit enables
dynamic optional HID-host allocation; enabling HAVE_MALLOC globally would hide
permanent HCI memory from the standing-memory check. No dependency was upgraded.

Physical pairing/reconnect, counterpart report descriptors, radio coexistence,
runtime high-water memory and disconnect recovery remain grouped hardware gates.
Do not advertise arbitrary Bluetooth device compatibility from these host tests.
