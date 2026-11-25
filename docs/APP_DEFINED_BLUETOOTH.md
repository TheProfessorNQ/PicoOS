# App-defined Bluetooth peripheral services

Decision, 2026-11-21: MODUS is a compatibility example, not a resident OS
profile. Provisional ABI 0.24 replaced the fixed Nordic UART API contract;
current source ABI is 0.26 and all apps must be rebuilt together.
The OS accepts a copied `CalcBleGattProfile` in `ble_data.open`; no application
callbacks or pointers survive the call. The real device and simulator use the
same validation, queues and ownership rules.

An app declares up to four primary services, eight characteristics and eight
immutable read-only descriptors. UUIDs are 16-byte canonical big-endian values;
standard Bluetooth UUIDs use their expanded 128-bit form. Characteristics name
their service by array index. Descriptors name their characteristic likewise.
Read, Write, Write Without Response and Notify properties are independently
selectable. The OS generates CCCDs. Unknown properties, oversized definitions,
invalid references and app-supplied CCCDs/declarations are rejected.

Initial/readable characteristic values and static descriptor values may contain
up to 128 bytes. Received writes and notifications remain at most 20 bytes each,
compatible with ATT MTU 23; larger application messages must be chunked. There
are 32 copied receive events and 16 copied notification chunks. A full transmit
queue returns WOULD_BLOCK; unacknowledged receive overflow is reported explicitly
and disconnects the stream. Data is never silently truncated or overwritten.
Notifications and read values name a characteristic index. Receive/subscription
events identify that index, and status exposes a subscription bitmask. Removing
one subscription discards only its pending notifications. Closing revokes the
session immediately and resident state completes asynchronous disconnect.

Each profile's validated definition and generated ATT table occupy bounded heap
storage only while owned. RX/TX queues now share that active allocation instead
of consuming idle resident SRAM; allocation failure is reported on open.
Allocation failure is explicit. No allocation, display calls or app callbacks
occur during incoming writes or notification delivery. Radio processing remains
independent of foreground display work.

One ATT server/dispatcher is initialized. Tables change only without a live app
connection and restore the resident HID lab table on release. Generic app
advertisements use an unbonded static-random identity derived from the table and
physical controller address, isolating different schemas from central-side GATT
caches. This is not a security identity or a cryptographic collision guarantee.
The name and raw advertising/scan-response data remain app supplied, including
manufacturer data and 100 ms legacy connectable/scannable advertising.

This first generic contract is an unpaired peripheral server. It does not claim
support for all Bluetooth profiles: indications, prepared/long writes, bonded
generic services and long-message GATT procedures are outside this server API.
Central/client, external HID input and RFCOMM are separate resident APIs in
`BLUETOOTH_CLIENT_SERVICES.md`; selected-host BLE/Classic HID output is public in
`BLUETOOTH_HID_API.md`. None is a reason to bake an app-specific service into the OS.

`apps/ble-data-check` supplies the Nordic UART service/RX/TX definition using the
example header `calc/ble_example_profile.hpp`. Only that app and tests/lab use
the example; the generic OS implementation contains no MODUS UUIDs. The scripted
simulator peer uses characteristic 0 for writes and 1 for reads/subscriptions;
that is a fixture convention, not a service restriction in the OS API.

Physical Windows enumeration, cache behavior across app/schema changes,
notification pacing and Wi-Fi coexistence still require grouped hardware
acceptance. Cross-builds and simulated radio events do not establish those.
