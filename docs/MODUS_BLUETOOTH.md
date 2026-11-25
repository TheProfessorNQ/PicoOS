# MODUS Control Bluetooth requirements

**2026-11-21 correction:** the fixed MODUS service described in historical
checkpoints below is superseded by app-defined GATT in ABI0.24. The OS contains
no MODUS UUIDs; the diagnostic app supplies that example. Bluetooth starts on
demand and sleeps when idle. See [current contract](APP_DEFINED_BLUETOOTH.md)
and [radio ownership](RADIO_DEMAND.md). Earlier fixed-table descriptions below
record development history, not the current app contract.

Recorded 2026-11-21 from the user's brother's existing PicoCalc application.
The existing Windows application is out of scope. Preserve its wire protocol;
do not invent PC changes, framing, acknowledgements or mandatory pairing.
The bounded core, real BTstack adapter, provisional app API and virtual-peer
simulator are implemented. Physical admission is still pending; ordinary
published firmware does not enable the service.

## Implementation checkpoint — 2026-11-21

- `sdk/include/calc/ble_data_server.hpp` / `sdk/src/ble_data_server.cpp` provide
  the fixed-memory policy: 32 incoming events, 16 outgoing chunks, 20 bytes per
  chunk, connection/session generations, independent readable TX value, and
  a terminal overflow/error latch outside the data queue. Host object size is
  1544 bytes, with no heap allocation. The C ABI wraps these private OS types.
- `firmware/src/app/bluetooth_data_transport.*` and
  `firmware/src/bluetooth/picoos_profiles.gatt` implement the exact three UUIDs,
  RX Write/Write Without Response, TX Read/Notify, CCCD validation, open access,
  actual link events, advertising and asynchronous notification flow control.
  Can-send callbacks drain queued output without waiting for foreground polling,
  including BTstack's synchronous-callback case. Radio callbacks never call app
  code, draw, or perform filesystem I/O.
- Runtime advertising configuration copies and validates both 31-byte packets
  and the GAP device name. Interval160 is100ms. The diagnostic identity is
  `PicoOS Data Lab`; it is not a guessed production MODUS identity. GAP name and
  raw scan-response name are deliberately separate fields supplied by the app.
- Manager-owned cleanup invokes the resident profile on app exit and shutdown.
  App delivery is revoked immediately; connection ownership remains until its
  asynchronous disconnect/power-off completes. This is tested through Manager,
  and the opt-in shell candidate binds normal return/F10 service cleanup.
- Actual generated GATT bytes are tested with the pinned BTstack ATT parser,
  using an unencrypted connection. Checks include UUIDs/properties, forbidden
  reads/writes, offsets, both write opcodes, subscription, ordered TX/RX,
  saturation, second-central rejection, stale tokens and cleanup. Ten focused
  Bluetooth suites and standard-board cross-builds pass. No physical radio or
  existing Windows MODUS application was used.

ABI0.23 adds `CalcBleDataApi`, with copied configuration/data, status and event
polling, notification backpressure, readable value and disconnect/close. All app
manifests now require0.23; rebuild firmware, simulator and packages together.
See [APP_ABI.md](APP_ABI.md#ble-data-peripheral-023) for the app contract.

**Profile decision:** one stable GATT database contains both HID and data
services. They register resident range handlers once, while Manager allows only
one active owner. A data→secure HID→data sequence is tested through the real
pinned ATT/HIDS code without a radio reset. Advertising identifies the active
profile; HID's authenticated selected-host checks do not apply to open MODUS
attributes. Both services can be discovered in the database, so Windows
enumeration/cache behavior still needs counterpart acceptance. No live database
swap or temporary one-profile-per-boot limitation remains. A known malformed
length field in pinned HIDS helper-generated events is handled at a separate
trusted callback; incoming radio packets retain strict length validation.

The stack reserves one physical connection and three dynamic L2CAP channels.
BLE ATT/SM use fixed channels. Public HID app selection/output and ordinary
Bluetooth Settings admission remain software work; this data API does not
pretend to implement them. Exact MODUS advertising identity, framing and burst
behavior await the existing app/protocol. No physical BLE/Windows acceptance
has occurred. See `../proofs/BLUETOOTH_INTEGRATION_2026-11-21.md` for verification.

## Shell candidate and simulator

Build a separate candidate without replacing published output:

```powershell
.\scripts\firmware.ps1 -Configuration Release -Target pico2w -Stage2FixtureHeader firmware/profiles/everyday.hpp -ValidationFeatures storage -ScreenCapture -BluetoothData
```

Only that candidate exposes `CALC_CAPABILITY_BLE_DATA` on an initialized radio.
Other ordinary profiles expose no data service. Rebuilt0.23 packages are required.
The candidate does not automatically advertise or connect: an app must open and
start the service. No PC input is injected by these software tests.

The Windows simulator provides `--ble-fixture <script> --ble-trace <file>`.
Each line is `<milliseconds> <command> [hex]`, timed from first advertising.
Commands: CONNECT, SUBSCRIBE, UNSUBSCRIBE, WRITE (up to20 bytes of hex), READ,
DRAIN, DISCONNECT, RADIO_OFF. At most256 ordered steps within ten minutes;
traces record results and exact TX bytes. It never uses the host Bluetooth radio
or guesses MODUS commands. Simulation steps advance when the app pumps OS events
or sleeps; independent real-radio scheduling is separately covered by adapter
tests, not claimed from this time-stepped fixture. See
`tests/host/ble_peer.fixture` and `apps/ble-data-check` for an end-to-end example.
BLE Data Check is a Diagnostics app: it advertises `PicoOS Data Lab`, echoes
received chunks only while subscribed, and exposes that chunk through TX Read.
It is explicitly a transport fixture, not a MODUS protocol implementation.
F1 advertises again after disconnect; F2 disconnects; Escape/F10 closes it.
Only changed status/number/hex text is repainted. Bundle routing keeps it out
of the normal user app list. No package has been transferred to the Calc.

## Diagnostic command route

Build only with `scripts/bluetooth-lab.ps1 build -Target pico2w`. This is a separate
lab UF2, not the everyday Calc firmware. No automatic flashing or PC app changes.
Select `MANAGER` during the initial USB command window, wait for radio ready,
then use these explicit commands:

| Command | Effect |
|---|---|
| `DATAOPEN` | Acquire data profile with fixture identity; return session token |
| `DATAADV <hex>` / `DATASCAN <hex>` | Replace raw AD packet / scan response; maximum31 bytes, validated TLV |
| `DATANAME <text>` | Replace GAP Device Name,1–31 bytes; does not rewrite raw AD packets |
| `DATAINTERVAL 160` | Set interval in0.625ms units while idle/advertising |
| `DATASTART` / `DATASTOP` | Explicitly start/stop advertising |
| `DATASTATUS` | State, session, current link token and subscription |
| `DATAPOLL` | Pop one event, exact length and hex bytes; no automatic echo |
| `DATASEND <hex>` | Queue one notification, maximum20 bytes |
| `DATAVALUE <hex>` | Replace readable TX snapshot without queuing a notification |
| `DATADISCONNECT` | Close current connection, retaining the server session |
| `DATACLOSE` | Revoke session and clean up; no automatic advertising restart |

Result values follow private `data::Result`:0 ok,1 invalid,2 stale,3 busy,
4 disconnected,5 unsubscribed,6 overflow,7 fault. Queue acceptance is not remote
application acknowledgement. A fault invalidates the stream and requires close
and reopen. Raw hexadecimal is contiguous, without spaces; an empty payload is
represented by a command ending with its separating space. Keep polling events
in the eventual app; bounded buffering cannot absorb an unlimited sender.

## Required wire behavior

PicoCalc is a BLE peripheral/GATT server with one connected central. Use legacy
connectable, scannable undirected advertising (ADV_IND), including a configurable
100 ms interval (160 units of 0.625 ms, plus BLE's normal advertising delay).
Applications can configure advertising and scan-response bytes, device name,
128-bit service UUID and manufacturer-specific data, and update/start/stop at
runtime. Validate length and AD structures; reject oversized data instead of
silently shortening names or dropping fields. Legacy advertising and scan
response each have a 31-byte limit. A 128-bit UUID field occupies 18 bytes, flags
normally 3; name/manufacturer fields must be arranged within the two packets.
The exact name, manufacturer identifier/bytes and packet placement must match
the existing app's discovery expectations rather than be guessed.

| Attribute | UUID | Required behavior |
|---|---|---|
| Service | `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` | Primary service |
| RX: PC to PicoCalc | `6E400002-B5A3-F393-E0A9-E50E24DCCA9E` | Write and Write Without Response; deliver exact bytes and length |
| TX: PicoCalc to PC | `6E400003-B5A3-F393-E0A9-E50E24DCCA9E` | Read and Notify |
| TX CCCD | `0x2902` | Standard notification subscription control |

Default ATT MTU23 must work, giving 20-byte ordinary write/notification payloads.
Long application messages are carried in ordered chunks, with framing left to
the existing MODUS protocol. No large MTU, BLE5 feature or second connection is
required. TX Read semantics (which value is readable, and whether reading affects
an application queue) need to match the existing application; do not silently
assume Read consumes a message or delivers the entire application response.
No mandatory pairing/bonding, central scanning, Classic/RFCOMM/SPP, HID, audio or
Wi-Fi requirement is imposed by this app. Other OS features remain separate.

## PicoOS integration direction

This concrete request supersedes the previous blanket deferral of app-controlled
peripheral GATT/advertising in BLUETOOTH.md. Start with a bounded reusable BLE
data-server profile: one service, RX and TX, configurable identity/advertising,
explicit security policy and one central. It does not authorize arbitrary HCI,
unlimited dynamic attribute databases or app-owned radio drivers.

- The resident OS owns BTstack, ATT/GATT storage, callback registrations,
  connections, advertising and buffer lifetimes. The foreground app explicitly
  opens/closes a server session and owns the MODUS command/data interpretation.
- Use an unpaired/open profile for MODUS. Do not route it through HID's mandatory
  authenticated bond, saved-host picker, alias prompt or pairing window. An
  unpaired central has a connection-scoped token, not a fabricated saved peer.
  Keep the existing selected-host/security behavior for HID.
- Only one app profile owns the peripheral role at a time. Refuse competing
  HID/data-server acquisition, disable advertising while connected, and reject
  a second central. Restart advertising only under the active app's explicit
  configured policy; never reconnect or replay queued data silently.
- Define versioned C API operations for open/configure, start/stop advertising,
  status/events, receive, set/readable TX value, notify and disconnect/close.
  Preserve application-visible RX write boundaries and lengths, even when the
  application later assembles messages across several writes.
- Copy radio callback payloads immediately into bounded OS-owned queues. Dispatch
  app RX/connection/subscription notifications on the foreground event owner,
  never call arbitrary app code on the radio callback/task. A queued event/poll
  interface can provide equivalent delivery without requiring an app callback.
- Service BLE asynchronously from display painting. No LCD drawing, FAT I/O,
  sleeps or application parsing in BTstack callbacks. Serialize radio requests
  through the existing CYW43/BTstack context. A long display update may delay app
  consumption, but must not stop radio processing or overwrite queued writes.
- Notification enqueue is all-or-nothing. Reject oversized chunks and return
  explicit busy/not-subscribed/disconnected/stale-session results. Copy accepted
  bytes, preserve FIFO order, and use BTstack's can-send-now mechanism. Never
  rely on a lower-layer function that may truncate to MTU-3. Local acceptance
  is not an acknowledgement that the remote application processed the data.
- Readable TX data and outgoing notification queues have distinct semantics;
  CCCD state is connection-scoped, validated and reported to the app. Fresh
  unpaired connections start unsubscribed. Do not leak prior-session TX data.
- Disconnect, F10, app return/fault, radio-off and shutdown revoke session tokens,
  stop advertising, detach callbacks from app memory, close the link and clear
  queued work. Retain resident ownership until asynchronous cleanup finishes.

## Finite-buffer limitation: do not promise silent losslessness

Write Requests can receive an ATT error when the receiver cannot accept the
whole value. Write Commands (Write Without Response) cannot receive that error;
the pinned BTstack write callback's return value is ignored for commands.
An arbitrarily fast sender cannot be made lossless with finite Pico RAM alone.

Preserve all accepted packets in order. Never overwrite an unread packet or
silently truncate it. If capacity is exceeded, latch an explicit overflow
condition outside the full data queue, invalidate the affected message stream,
and disconnect/report failure rather than let an incomplete command look valid.
Ensure the terminal error remains observable even when event queues are full.
Because the pinned callback does not identify Request versus Command, a uniform
overflow/disconnect policy may be necessary unless the actual adapter can safely
distinguish them. Test that distinction instead of assuming callbacks provide it.
Use existing MODUS pacing/acknowledgements if present; do not require rebuilding
the existing PC program merely to introduce a new flow-control protocol.

## Existing foundation and identified gaps

Pinned SDK already includes `nordic_spp_service.gatt` and its server/example with
exactly these UUIDs. Despite the file's SPP name, this is BLE GATT, not Classic
SPP. The bundled TX is NOTIFY-only and its read handler supplies CCCD only:
importing it unchanged does not meet TX Read. Its helper events conflate CCCD
enablement with a service-connected signal; PicoOS must separately expose actual
link connection/disconnection and subscription state. A small resident adapter
and reviewed GATT table are required; changing upstream dependencies is not.

The data-service implementation above supplies the missing transport and app
contract. HID's public app binding remains separate. Measure the combined
resident footprint against the hard flash boundary; do not assume space or
weaken cleanup/security rules to fit. Physical integration is still pending.

## Implementation and acceptance sequence

1. Review the existing PicoCalc MODUS source/protocol when supplied: exact
   advertising/scan response, name/manufacturer bytes, TX Read semantics,
   message framing, burst size/rate and any existing pacing. Do not develop PC UI.
2. Implement bounded shared service policy, resident BTstack adapter and GATT
   table; preserve the UUIDs/properties above and open-access profile policy.
3. Add matching app ABI and deterministic simulator with captured bytes/events;
   rebuild affected in-repository artifacts together if the ABI changes.
4. Automated checks: exact database/properties, 31-byte advertising boundaries,
   100ms parameter encoding, runtime updates, 0/1/20-byte payloads and oversize
   refusal, ordered multi-chunk traffic, subscription changes, TX Read offsets,
   queue exhaustion, slow-render periods, second central, stale callback/handle,
   disconnect/reconnect and F10/fault/shutdown cleanup. No real host input injected.
5. One grouped physical session with the existing PC application: discover,
   connect unpaired, subscribe, command/response, representative longer transfer,
   slow display and reconnect/exit. No repeated accepted OS storage/app matrix.

Primary reference: [BTstack GATT/ATT server documentation](https://bluekitchen-gmbh.com/btstack/profiles/).
Local pinned source is the implementation authority; the requirements above
come from the user, and the ownership/queue rules are PicoOS design decisions.
