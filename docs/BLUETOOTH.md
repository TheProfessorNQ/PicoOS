# PicoOS Bluetooth Architecture

Current overall development continues beyond the preserved Monday candidate.
Source ABI0.26 implements app-defined BLE server, BLE central/GATT client,
BLE/Classic external HID input, RFCOMM client, and BLE/Classic composite HID
output including gamepad. See [client contracts](BLUETOOTH_CLIENT_SERVICES.md),
[HID output](BLUETOOTH_HID_API.md) and [active development](ACTIVE_DEVELOPMENT.md).
One explicit target/profile owns the radio at a time. Physical counterpart and
runtime-memory acceptance remain open; host tests do not close them.


The preserved earlier coordinated candidate is ABI0.25: [public HID host output](BLUETOOTH_HID_API.md),
Keyboard app USB/Bluetooth choice, ordinary Settings on/off/pair/alias and generic
app-defined GATT are implemented. Software checks are distinct from Monday
physical acceptance. Earlier checkpoints below describe history; their public
HID/Settings deferrals are closed by the coordinated candidate.

**2026-11-21 correction:** the fixed MODUS service described in historical
checkpoints below is superseded by app-defined GATT in ABI0.24. The OS contains
no MODUS UUIDs; the diagnostic app supplies that example. Bluetooth starts on
demand and sleeps when idle. See [current contract](APP_DEFINED_BLUETOOTH.md)
and [radio ownership](RADIO_DEMAND.md). Earlier fixed-table descriptions below
record development history, not the current app contract.

2026-11-21 app-integration checkpoint: MODUS/Nordic-UART has a real adapter,
provisional0.23 data API, deterministic simulator peer, and opt-in shell candidate
with return/F10 cleanup. A stable combined GATT database permits data/HID profile
switching without callback replacement or a radio reset. The real ATT/HIDS
helpers are tested; physical Windows interoperability remains pending. Public
HID app selection/output and ordinary Settings admission are still software
work. See [MODUS implementation](MODUS_BLUETOOTH.md) and
[verification](../proofs/BLUETOOTH_INTEGRATION_2026-11-21.md).

## MODUS Control requirement — 2026-11-21

The user's brother needs an app-owned BLE data-server session using the Nordic
UART UUIDs, configurable legacy advertising/scan response, one unpaired central,
RX Write/Write Without Response and TX Read/Notify. This concrete use case
supersedes the blanket GATT-server/advertising deferral below for a bounded
data-server profile. It must not inherit HID's mandatory bond/host-selection
policy. See [MODUS requirements and implementation plan](MODUS_BLUETOOTH.md),
including finite-buffer overflow behavior and the missing TX Read support in
the upstream example. Windows application work is explicitly out of scope.
The data service is implemented as above; it is not physically accepted.

## Wired keyboard app request — 2026-11-19

User wants a PicoOS app making the Calc a computer keyboard now over USB.
Later scope: joystick accessory as mouse input, combined mouse/keyboard, then
Bluetooth as an optional transport. Wired development must not wait for BLE
production admission. USB implementation is now under ABI0.22 verification;
see [BOOTP and USB keyboard](BOOTP_AND_USB_KEYBOARD.md) for the current gates.

Use a transport-independent app-scoped HID output contract. Reuse audited
report encoding from the private HID engine where suitable; do not make USB
pretend to have a BLE peer/bond/subscription. Keep transport lifecycle separate.
USB composite device must preserve CDC file transfer/logging and reset/recovery.
Reports start only after explicit app activation; no input replay on reconnect.
F10 remains resident exit, and return/fault/cancel/disconnect must clear keys.
Host typematic owns held-key repetition; do not forward PicoOS repeat events
as additional presses. Resolve sticky modifiers/printable mapping and host
Caps Lock feedback, and provide a deliberate route for host keys reserved by
the Calc itself. Simulator tests capture reports without typing into Windows.

Pico's own USB port is the initial data connection; the documented battery
removal rule applies. Mainboard USB-C is not automatically a Pico HID path.
Actual host typing should be tested in an explicitly prepared empty editor,
not by injecting keys into whichever shop/CMM application has focus.

## Current Bluetooth implementation

2026-11-21 continuation: the real Manager now supports a bounded incoming
computer/TV pairing window once the resident HID ATT profile is registered.
In the separate Bluetooth lab, `HIDPAIR` starts it, numeric comparison uses the
existing explicit confirmation, and the existing alias prompt follows a saved
authenticated Secure Connections bond. The window expires after 60 seconds;
cancel/timeout/shutdown stop advertising and bonding. Pairing owns no HID output.
The connection is closed after pairing; `HIDHOST` separately selects one saved
identity for later reports. Manager/HID event ownership handles either callback
order. Actual Manager host tests use pinned BTstack event decoders and simulated
radio I/O; the complete lab cross-build also passes. This is not physical pairing
acceptance or a completed Settings/app/simulator flow. Evidence:
`../proofs/POWER_BLUETOOTH_2026-11-21.md`.

Status: **Implementation active. Dormant production manager, target/alias UI,
LE pairing/bond metadata, fixed-memory host model, and a reusable HID report
engine with a composite BLE lab are implemented. Production HID integration,
the app ABI, remaining profiles and physical validation are unfinished.**

The standard Pico 2 W is the only active target. Plus work is deferred under
tracker D-128; retained dual-target measurements are historical evidence.

Bluetooth is a resident PicoOS service over the CYW43439 already fitted to both
supported compute modules. Applications never own the controller, HCI transport,
BTstack run loop, link keys, pairing UI, or radio coexistence policy. The first
implementation uses the BTstack revision already pinned as a Pico SDK submodule;
it does not import an Arduino Bluetooth layer or a second radio stack.

## Goals

- Support Bluetooth Classic and Bluetooth Low Energy from one radio manager.
- Keep discovery, pairing, bonding, permissions, and saved-device management in
  PicoOS Settings.
- Give foreground applications bounded profile-level services rather than raw
  HCI, L2CAP, controller memory, or BTstack pointers.
- Support both roles that are useful on a handheld computer:
  - PicoOS acting as a keyboard, consumer-control remote, mouse, or gamepad;
  - PicoOS consuming an external keyboard, gamepad, sensor, or serial device.
- Preserve Wi-Fi operation and make Bluetooth/Wi-Fi coexistence measurable and
  explicit rather than assuming the shared 2.4 GHz radio has unlimited airtime.
- Make every session app-scoped and recoverable. F10, app return, faults, sleep,
  radio disable, and link loss must release connections and queued buffers.
- Keep the same public contract on standard Pico 2 W and Pico Plus 2 W.

Bluetooth is not a Google-TV-specific subsystem. A TV remote is one possible HID
application layered over the generic service.

## Hardware and dependency foundation

Both supported boards use the Infineon CYW43439 and expose Bluetooth Classic
plus Bluetooth LE through the Pico SDK CYW43 transport. Wi-Fi and Bluetooth
share the same chip, antenna, and host transport. Pico SDK 2.3.1 already pins
BTstack commit `eb0bb8b5ea6d234ccb940313b47f7a5c3b4e20ec` and supplies:

- `pico_btstack_cyw43` for HCI transport and async-run-loop integration;
- `pico_btstack_ble` and `pico_btstack_classic`;
- BLE GATT, security-manager, HID-over-GATT, Classic HID, RFCOMM/SPP, and
  persistent link-key support;
- a Raspberry Pi supplemental BTstack license that permits its use and
  distribution on Pico W/Pico 2 W products.

The dependency remains a Pico SDK submodule and is checked by bootstrap against
the explicit lock-file commit. Bluetooth does not add a hosted runtime, Python,
or Arduino dependency.

## Ownership model

```text
Applications
  |  bounded profile requests, opaque peer/session handles
  v
PicoOS Bluetooth service
  |- device picker and permission checks
  |- HID device / HID host profiles
  |- BLE GATT client
  |- RFCOMM serial stream
  |- pairing and bond manager
  |- fixed queues, timeouts, cancellation, lifecycle cleanup
  v
BTstack (resident, private)
  v
Pico SDK CYW43 HCI transport
  v
CYW43439 shared Wi-Fi/Bluetooth radio
```

Names, MAC addresses, BLE random addresses, attribute handles, and BTstack
connection handles are not durable application identities. PicoOS resolves
private controller identities and gives apps opaque peer IDs and generation-
checked session handles. BLE privacy-address rotation must not create duplicate
saved devices.

The initial implementation allows one foreground-app-owned Bluetooth session at
a time. PicoOS may additionally retain the controller and one OS-owned input
connection when measured memory and coexistence behavior permit it. Increasing
those limits requires measurements; it is not an ABI promise.

## Pairing, bonds, and user consent

Pairing is always an OS-owned foreground interaction. Applications may ask the
user to choose a compatible device, but may not silently pair, make PicoOS
permanently discoverable, accept a passkey, or approve numeric comparison.
Settings supplies:

- Bluetooth on/off;
- bounded Classic/LE scan with visible progress and cancellation;
- pairing with Just Works, passkey display/entry, or numeric comparison as the
  remote device and PicoCalc input/output capabilities require;
- saved-device name, transport, supported profiles, connection state, and last
  error;
- user alias, reconnect permission, test, and Forget;
- an explicit time-limited **Make discoverable** action for incoming profiles.

### Target selection and local aliases

Enabling Bluetooth does not connect every bonded host. A foreground app asks
PicoOS to open the OS-owned target picker with a required role/profile filter,
and the user selects exactly one saved peer. The initial one-session policy then
arms an accept list for only that peer. A different paired computer, TV, or
phone that attempts to reconnect is refused while it is not the selected
target. App exit, F10, radio disable, or explicit Disconnect disarms the target.
Auto-reconnect is a separate per-peer permission and defaults off.

Remote advertised names are not reliable user-facing identities: two homes or
workplaces can contain devices that both call themselves `Google TV`, and hosts
may later rename themselves. Every saved peer therefore has an optional PicoOS-
local alias that never changes the radio name, address, keys, or identity used
on the remote host. Pickers and connection status show the alias when present,
otherwise the most recently observed remote name. Settings can rename or clear
an alias at any time.

Immediately after a new peer pairs successfully and its bond is committed,
PicoOS presents a focused **Assign Alias?** Yes/No prompt. Yes opens a normal
focused single-line text box that accepts typing immediately, with visible Save
and Cancel actions; No leaves the advertised name as the display name. Physical
Backspace edits only, Escape cancels, and F10 retains its global app-exit role.
The prompt is OS-owned and cannot be suppressed or populated by the requesting
app. Pairing remains successful if the user declines or cancels alias entry.

The shared allocation-free UI controller and resident Settings rendering now
implement this target picker and prompt. The picker is opened with a required
profile filter and returns one opaque `PeerHandle`; it never returns an address.
The question defaults to Yes, Escape declines, and its alias field accepts text
immediately. The resident manager starts a bounded Classic inquiry and LE scan.
Pairing currently supports outbound LE Secure Connections with matching
numeric codes and a full-length authenticated key. The saved name and alias
use the reserved BTstack flash store. PicoOS checks the identity address and
address type against the committed LE bond before restoring the metadata.
The Settings page offers rename and confirmed forget actions. The production
activation gate stays locked pending hardware tests.

An app may remember an OS-owned preferred-peer association through the future
Bluetooth service, but it never stores raw addresses or bond identifiers. The
selected target remains visible before connection and can always be changed.

Discoverability and general connectability default off after their bounded
window. A saved-device auto-reconnect permission is separate from pairing.
Sensitive device classes may require confirmation on every connection.

Link keys, LE long-term keys, identity-resolution keys, and peer metadata are
OS state. BTstack's default “last two flash sectors” location is forbidden
because it overlaps PicoOS-managed application storage on at least one target.
The selected first implementation reserves two explicit 4 KiB sectors at
flash offsets `0x00130000..0x00131FFF`, above the 64 KiB app-allocation journal
at `0x00120000` and below application XIP at `0x00140000`. The store uses BTstack's two-bank commit
model and is erased only by pairing changes or an explicit reset/Forget action.

These keys are integrity-sensitive secrets but the board has no established
user secret or tamper-resistant root. PicoOS must not claim encryption at rest
merely by deriving a key from a public chip identifier. Physical possession or
a complete flash image can recover bonds. Settings and documentation disclose
this limitation and provide a complete Bluetooth reset.

## Public application services

Bluetooth should advance the provisional ABI only when the corresponding host
model, simulator service, and lifecycle tests exist. The service family is
split by semantics instead of exposing a generic packet tunnel.

### Core Bluetooth service

- Query fixed limits and available transports/profiles.
- Open the OS device picker with required profile and role filters.
- Return an opaque selected-peer token; never return a durable raw address.
- Query connection status and bounded human-readable error state.
- Cancel selection or connection and close a session.
- Report whether Wi-Fi coexistence or power policy currently prevents work.

Scanning results remain inside OS UI. A later specialized diagnostic API may
expose bounded advertisement records, but ordinary apps do not receive an
unfiltered ambient-device scanner.

### HID device service

PicoOS may present a fixed, reviewed composite descriptor containing keyboard,
consumer control, relative pointer, and gamepad reports. Apps send semantic
state through bounded calls; they do not upload arbitrary HID descriptors.

- Keyboard reports use explicit usage/modifier state and always send a release
  during cleanup.
- Consumer reports cover media, volume, navigation, and standard application
  controls supported by the paired host.
- Pointer movement and buttons are bounded signed deltas/state.
- Gamepad reports use a stable PicoOS logical layout, not a target-specific
  vendor descriptor.
- No local PicoCalc key is forwarded automatically. An app deliberately maps
  normalized PicoOS input to outbound HID, preventing feedback loops.

Classic HID and HID-over-GATT are private backend choices. The peer profile and
interoperability evidence decide which is used; application source does not.

### HID host service

External keyboard/gamepad support is OS-owned because it can affect global
input. PicoOS parses only bounded, validated report descriptors and maps known
usages into normalized input/game-control state. Unknown/vendor reports remain
unavailable unless a later explicit raw-HID diagnostic contract is approved.
External input must carry source identity internally so it cannot be reflected
back through an outbound HID session by accident.

### BLE GATT client service

The generic sensor/accessory path supports one central connection with:

- service and characteristic discovery filtered by 16-bit or 128-bit UUID;
- bounded characteristic and descriptor reads/writes;
- explicit write-with-response versus write-without-response;
- one bounded notification/indication queue with overflow reporting;
- MTU and payload limits reported at runtime;
- security-level requirements and cancellation;
- no cached numeric attribute handles across reconnects.

Apps receive UUIDs and opaque discovery/session handles, not BTstack objects.
Arbitrary app-defined peripheral databases remain deferred. The requested
bounded BLE data-server profile is now planned alongside HID; its configuration,
advertising ownership and memory bounds are specified in MODUS_BLUETOOTH.md.

### Bluetooth serial service

Classic RFCOMM/SPP uses a stream-shaped, nonblocking API with bounded reads,
writes, connection status, backpressure, and close. It is distinct from the
IPv4 `CalcTcpStreamApi`; neither service pretends the other transport is TCP.
BLE “UART” services are vendor-specific GATT profiles. MODUS requires PicoOS
to implement their peripheral/server role through the planned bounded adapter;
the GATT client role alone cannot satisfy it.

## Fixed limits and lifecycle

The first implementation targets:

- at most 8 saved peers;
- at most 16 visible scan rows retained at once, with bounded replacement;
- at most 1 app-owned live session;
- at most 1 OS-owned HID-host session after measured validation;
- bounded names of 48 UTF-8 bytes;
- fixed queues with explicit overflow state, never silent loss;
- no allocation from the foreground application's 192 KiB arena or Plus PSRAM.

Every public operation is nonblocking or has a documented short upper bound.
Long discovery, pairing, connection, and GATT work uses request/status/cancel/
release handles. App exit revokes permissions, stops advertising initiated for
that app, cancels discovery, disconnects app sessions, clears queues, releases
every pressed outbound HID usage, and removes transient passkeys.

## Wi-Fi coexistence and power

Bluetooth and Wi-Fi may be enabled together, but “the SDK supports both” is not
a throughput or latency guarantee. Physical acceptance must measure:

- Wi-Fi association, TCP, printing, SMB, and SSH behavior while BLE scans,
  advertises, connects, and transfers;
- HID key/report latency during sustained Wi-Fi traffic;
- BLE notification loss and GATT latency during sustained TCP traffic;
- reconnect behavior after either transport drops;
- complete-board current for radio off, Bluetooth idle/advertising/connected,
  Wi-Fi only, and coexistence;
- sleep, soft-off, wake, and radio-state restoration.

Unbounded continuous scanning is forbidden. Foreground scanning uses bounded
intervals and stops on exit. Advertising intervals and connection parameters
favor interactive latency only while an active profile requires it.

## Resident-size policy

The current 1,088 KiB engineering budget and 1.25 MiB protected OS allocation
result from the first explicit map expansion. Continue to measure:

1. dual-mode GAP/security/bond baseline;
2. HID device;
3. HID host;
4. BLE GATT client;
5. RFCOMM serial;
6. all selected profiles together with Wi-Fi coexistence.

Dead profiles must remain link-time removable. Large optional application
protocols still belong in managed app XIP, but the shared radio manager,
pairing, bond database, and profile engines that must survive app cleanup are
resident. If the clean verified resident set exceeds its current budget, change the flash
map explicitly for both targets, preserve recovery and allocation-journal
separation, recalculate standard-board app capacity, and rebuild every package.
Do not weaken security, cleanup, or fixed-memory bounds merely to preserve the
old size.

The first standalone Release lab cross-build measures 440,660 text bytes and
56,156 BSS bytes for standard Pico 2 W, and 441,260 text bytes and 56,164 BSS
bytes for Plus. This is a complete laboratory image containing its own runtime,
USB stdio, CYW43 transport, lwIP, and dual-mode BTstack baseline. It is not an
additive production-shell cost.

The first dormant production integration links the OS manager, fixed BTstack
memory configuration, safe two-bank store location, peer/session model, and
target/alias Settings controller while keeping HCI power, pairing, advertising,
scanning, sessions, and every app capability disabled behind an explicit false
activation gate. With FreeRTOS, socket-mode lwIP, and libsmb2 promoted into the
ordinary image, Release resident binaries now measure 1,018,200 bytes on
standard and 1,019,080 bytes on Plus. Their ELF measurements are 1,022,296 text /
234,160 BSS and 1,023,176 text / 234,168 BSS respectively. Both remain below the
1,088 KiB engineering limit and 1,152 KiB allocation-journal boundary. These
are cross-build measurements, not runtime headroom or coexistence proof.
Profile-by-profile integration measurements are still required.

## Simulator and tests

Implemented host tests cover peer/session identity, target/alias UI and the HID
report engine's encoding, selected-peer checks, backpressure, stale handles and
bounded cleanup. There is no app-facing Bluetooth ABI or complete simulator
Bluetooth service yet. The full simulator service is planned to cover:

- successful and cancelled scan/pair flows;
- passkey and numeric-comparison approval/rejection;
- address rotation resolving to one saved peer;
- HID press/release and forced cleanup;
- external HID report parsing and malformed descriptor rejection;
- GATT discovery/read/write/notify, MTU boundaries, overflow, disconnect, and
  stale-handle rejection;
- RFCOMM backpressure, partial I/O, remote close, and reconnect;
- F10/app-fault cleanup and radio-disable behavior;
- corrupt/torn bond-store recovery without silently reinterpreting data.

Windows Bluetooth hardware is not required for deterministic host tests. A
separate opt-in hardware laboratory may exercise the host's real adapter, but
it cannot replace Pico 2 W or integrated PicoCalc validation.

## Implementation order

1. Build a recoverable loose-Pico dual-mode radio laboratory and measure the
   BTstack baseline on the standard Pico 2 W.
2. Implement the fixed-memory peer/bond/session model and deterministic host
   tests without changing the public ABI.
3. Add Settings radio/device/pair/forget UI and the explicit two-sector bond
   store; prove power-loss-safe updates with host fixtures.
4. Add HID device first, because it enables keyboards, remotes, gamepads, and
   pointer applications with one reviewed descriptor.
5. Add HID host, BLE GATT client, and RFCOMM serial in that order, measuring the
   incremental flash/static-RAM cost of each.
6. Add the smallest coherent public ABI revision and simulator services; rebuild
   every in-repository app/package under the pre-final compatibility rule.
7. On loose Pico 2 W, validate pairing, bond persistence, reconnect, HID and
   Wi-Fi coexistence. Do not call this PicoCalc validation.
8. On the user's PicoCalc, complete display/keyboard/SD/power/sleep/coexistence
   gates on the standard Pico 2 W before advertising Bluetooth as ready.

Current progress: step 1 cross-build and footprint measurement are complete for
both targets. The standalone lab passed on a loose standard Pico 2 W on
2026-11-14. USB confirmed HCI radio startup. Windows independently found
the same radio address by Classic inquiry and received the named BLE
advertisement.
The historical Plus lab is retained; its further work is deferred.
Step 2's allocation-free peer/session model and deterministic tests are
complete. It enforces the stated 16/8/1 limits, resolves private-address
rotation to one peer, rejects stale generation handles, and clears transient
state on app exit or radio reset. Step 3 is partial: the dormant resident manager,
safe store geometry, Bluetooth Settings row, profile-filtered target picker, and
post-bond alias question/editor are integrated and cross-build. The spare
standard Pico 2 W passed a live scan with the resident manager, returned to
idle at the end of the scan, rejected an invalid selection, and cancelled a
second scan. Pairing, alias reboot recovery, selected-host reconnect, Classic
bonding, and the interactive PicoCalc flow still require validation or
implementation. Bluetooth remains outside the app ABI.

Step 4 now has a fixed 124-byte composite report descriptor and a 216-byte
Arm-resident HID engine in `sdk/include/calc/bluetooth_hid.hpp` and
`sdk/src/bluetooth_hid.cpp`. It handles six-key keyboard state with separate
modifier bits, five mouse buttons with signed relative X/Y/wheel movement,
and an allowlisted media-control usage. Gamepad and Classic HID remain future
work. Applications will submit semantic states, not arbitrary descriptors or
raw transport packets; these C++ types are private implementation, not the ABI.

The engine requires a selected session/peer, authenticated attachment and a
subscription for each report ID. Its 16-report queue returns explicit full/not-
ready errors; it never silently overwrites press/release transitions. The owner
must serialize operations and perform radio-send plus completion in one lock
scope. Relative movement is not replayed by Get Report. Closing discards queued
input and queues neutral states for every subscribed collection even if the
queue was full. It requests disconnect after transport acceptance or a 250 ms
deadline. Failed sends or lost subscriptions require disconnect. Abrupt link
loss clears the owner and queue. Transport acceptance is not remote delivery;
release-on-host behavior still requires physical acceptance, particularly when
the link fails or the host sleeps.

The shared engine is exercised by the separate BLE lab's three input-report
characteristics. The lab validates descriptor sizes using BTstack's parser and
checks all generated GATT report registrations before enabling HCI. Reports
require authenticated Secure Connections and a 16-byte encryption key. The lab
admits a host only during an explicit 30-second pairing window, stops advertising
after the first connection, and times out pairing after 30 seconds. Its local
tokens represent that operator-approved lab connection; this is **not** the
production saved-host accept-list implementation. Production must connect the
existing target picker and bond-resolved identity to this engine before exposing
any app service. No local Calc key is forwarded automatically.

See `../proofs/BLUETOOTH_HID_2026-11-15.md` for verification and measurements.

Build the recoverable lab from the repository root with:

```powershell
.\scripts\bluetooth-lab.ps1 all -Target pico2w
```

After manually placing the loose standard Pico 2 W in BOOTSEL and copying the
standard lab UF2, its USB command endpoint can be checked without racing boot
output:

```powershell
.\scripts\bluetooth-lab-test.ps1 -Port COM10
```

That proves the controller reached Classic discoverable plus BLE advertising
state. It does not by itself prove PC discovery, pairing, bond persistence, HID,
Wi-Fi coexistence, or PicoCalc integration.

For the resident-manager lab on the spare Pico, send `MANAGER` over USB serial
in the first five seconds of startup, then use `SCAN` and `STATUS`.
`PAIR <row> <generation>` selects the exact scan result. Use `YES` only when
the displayed code matches the device's code, or use `CANCEL`. After
pairing, `ALIAS <name>` saves the alias for the pending peer.

For the separate Windows composite HID test, send `KEYBOARD` during the same
startup window. Once ready, `ADVERTISE` opens a 30-second connection window.
Choose **PicoOS HID Lab** on the test host and complete its keyboard pairing
prompt with the code reported over serial. Remove the old keyboard-only lab bond
on the test host first: this provisional descriptor/GATT database intentionally
changed, and host caches must not reinterpret the old one.

| Serial command | Explicit test action |
|---|---|
| `STATUS` | Show radio/security state, subscription mask, queue count and engine state. |
| `KEY` | F24 press then release; requires report 1 subscription. |
| `HOLD` | Hold F24 until cancellation, to test release/cleanup. |
| `MOVE` | Move pointer eight relative units right; requires report 2 subscription. |
| `CLICK` | Left mouse button press then release. |
| `MOUSEDOWN` | Hold left mouse button until cancellation. |
| `MEDIA` | Media play/pause press then release; requires report 3 subscription. |
| `CANCEL` | Stop advertising; attempt neutral reports and disconnect within the release deadline. |

Use a test host with no sensitive foreground work. These commands deliberately
generate input only when an operator requests them. `QUEUED_TO_RADIO` means
BTstack accepted the notification; confirm the action on the host independently.
Verify each report, held-key/button cancellation, repeated reconnect, pairing
timeout, subscription loss, host sleep/disconnect and stale-session isolation.
The lab is report-mode BLE only; boot protocol, keyboard LED output, Classic
HID, gamepad, production peer selection/aliases and app calls are not provided
by this lab. The existing discovery/manager lab modes remain separate.

## Explicit non-goals for the first Bluetooth release

2026-11-21 integration checkpoint: `bluetooth_hid_owner` now binds the existing
saved-peer model to the HID engine. Selection fixes a single LE bond identity;
only resolved authenticated Secure Connections with16-byte keys may send reports.
Other hosts, stale sessions and a second link are rejected. Advertising/unauthenticated
waits are bounded30s; F10 revokes input immediately but preserves neutral-report
cleanup until acknowledgement/disconnect or250ms timeout. No automatic reconnect
or target switch, and no retry of uncertain relative movement. Alias/bond records
survive app exit. Local HID-device selection no longer requires a computer to
advertise a remote keyboard UUID. Host integration checks pass. This is private
shared policy. A real BTstack HID adapter now binds it to the resident Manager
in the dedicated lab build: selected-identity whitelist, existing-bond
re-encryption, exact resolved identity/security checks, authenticated report
characteristics, explicit session tokens and bounded neutral-release cleanup.
Manager profile ownership blocks scan/pair/forget until the link is released,
even after app-token revocation. The adapter has resident lifetime; never put it
on a foreground app stack. It does not initialize a second radio or security
manager, start advertising automatically, or pair a new computer implicitly.

The adapter's HCI Encryption Change routing is checked separately from SM
events: HCI carries the connection handle at byte3, SM at byte2. The original
shared-offset condition could miss loss of encryption; it now immediately
revokes reports for the exact affected connection. Focused tests cover enabled,
disabled, error, unrelated-handle and truncated/malformed events.

In the existing MANAGER lab mode, `HIDINIT` installs the GATT service after the
radio is ready; `STATUS` lists saved-peer indices and generations. Explicit
`HIDHOST index generation` opens reconnect advertising for that saved identity.
`HIDKEY` requests F24 press/release, and `HIDCLOSE` requests neutral release and
disconnect. Nothing is transmitted by these commands during a build. The older
KEYBOARD lab mode remains the separate first-pairing test and must not run
alongside MANAGER. The two modes share the reserved bond database region.

This is **not yet an enabled everyday/app feature**. Application ABI, host-picker
UI, new-computer peripheral pairing flow, simulator integration and physical
counterpart checks remain. In particular, privacy-address reconnect through the
controller filter, report subscriptions, release on F10/radio loss and Wi-Fi
coexistence must be checked. A successful Arm build is not proof of reconnecting
to a computer, and secure transport ownership is not a complete pairing UI.

- Raw HCI, L2CAP, SDP, ATT handles, or arbitrary controller commands to apps.
- A2DP/LE Audio, headset/hands-free audio, PBAP/contact access, OBEX file
  transfer, PAN networking, Bluetooth Mesh, or beacon tracking.
- Arbitrary/unbounded GATT databases. Validated app-configured legacy advertising
  and the bounded MODUS-compatible data-server profile are now explicitly planned.
- Background apps or multiple mutually untrusted Bluetooth clients.
- Claiming bond secrecy against physical flash extraction.
- Treating a successful cross-build or PC discovery as PicoCalc validation.

These are deferred rather than permanently forbidden. Each needs a concrete use
case, memory/coexistence measurement, security review, and explicit service
contract before entering resident PicoOS.
