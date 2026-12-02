# PicoOS Application ABI — Version 0.28

The App Repo uses the optional `CalcStoreFiles` extension. The resident exposes the larger files table only to its enrolled store application UUID. Ordinary apps continue to receive `CalcFilesApi`. The extension inventories app UUIDs and commits an already downloaded package from the store’s private directory. See [App Repo](APP_STORE.md).

2026-11-24 ABI0.28 appends `pointer(context, handle, buttons, x, y, wheel)`
to `CalcKeyboardOutputApi`. It shares the explicitly opened keyboard-output
session, ordered bounded queue, backpressure, remote-wake and cleanup rules.
Buttons are bits0–4; relative deltas are -127 through127. Invalid values fail
without enqueueing. Close/OS sleep releases both keyboard and pointer state;
GET_REPORT never replays relative motion. The availability helper requires
ABI0.28 and the complete callback table. Rebuild firmware, simulator, tools
and all in-repository app packages together. No flash-layout/controller change.
See [USB output](BOOTP_AND_USB_KEYBOARD.md). Older version notes below are history.

2026-11-21 GPIO update: ABI0.27 adds app-scoped digital input/output and GP28
analog input through the accessory service. The explicit saved GPIO header
boot mode excludes W5500/PSRAM and restores leased pins to inputs on exit.
See [App GPIO](APP_GPIO.md) for the current contract, mapping and acceptance;
older statements below about no physical accessory endpoint predate this work.


ABI0.26 adds asynchronous `tcp_stream.open_hostname`, a Bluetooth HID gamepad
report (16 buttons, four signed axes), and `ble_client`, `bluetooth_serial`,
`bluetooth_input` service tables. HID output supports BLE and Classic selected
hosts. See [hostname lookup](HOSTNAME_LOOKUP.md), [HID output](BLUETOOTH_HID_API.md)
and [Bluetooth clients](BLUETOOTH_CLIENT_SERVICES.md). All 27 in-repository manifests now target
0.26; rebuild firmware and packages together. The preserved Monday candidate
is still the coherent 0.25 baseline, not the current working source.

ABI0.25 adds `CalcApi::bluetooth_hid` and `CALC_CAPABILITY_BLUETOOTH_HID`.
See [the complete host-output contract](BLUETOOTH_HID_API.md): named peer
selection, asynchronous secure connection, keyboard/pointer/consumer reports,
bounded backpressure, subscriptions and app-exit cleanup. App-defined GATT from
0.24 remains available separately. That earlier candidate targeted0.25;
rebuild the firmware and apps together. This remains a provisional ABI.



Status: **Implemented host candidate, not frozen.** Physical RP2350 launch and

return must pass before the version 0 ABI is declared stable.



Until the user declares the initial final revision, PicoOS deliberately gives

clean design priority over backward compatibility. Any provisional ABI field,

layout, enum value, version rule, or service may be replaced; all in-repository

applications and packages are rebuilt together. Version checks still reject

incompatible binaries rather than silently misinterpreting them.



## Boundary and compatibility



ABI 0.24 replaces the provisional fixed BLE service with app-defined GATT

profiles and changes the flash layout. All current app manifests require 0.24;

rebuild packages and the simulator together. Do not mix old prepared kits with

these builds. See [flash upgrade gate](FLASH_LAYOUT_UPGRADE.md).



## BLE data peripheral (0.24)



Use `calc_ble_data_is_available(api)` before accessing `CalcApi.ble_data`.

The simulator and opt-in `-BluetoothData` standard-board candidate expose it;

ordinary firmware retains its physical-admission gate. Enabled Bluetooth starts

asleep. `open` may return WOULD_BLOCK during asynchronous startup or while

another owner is disconnecting. Retry while yielding; allocation failure is

reported as OUT_OF_MEMORY rather than an indefinite busy result.



Pass a zero-initialized `CalcBleDataConfig` and `CalcBleGattProfile`, with their

`struct_size` fields, to `open`. The profile specifies service UUIDs,

characteristics/properties/initial values and optional read-only descriptors.

The OS copies them; no callbacks or app memory are retained. There is no fixed

MODUS service in the OS. See [the complete contract](APP_DEFINED_BLUETOOTH.md)

for limits, UUID encoding, security scope and cache identity behavior.



Advertising/scan response accept up to 31 bytes each; the GAP name is 1–31 bytes.

The interval is in 0.625 ms units (160 = 100 ms). `configure` changes only

advertising/name while idle or advertising. Close/reopen to change a schema.

`advertise` starts/stops legacy connectable/scannable advertising.



`status` exposes connection state, link token and a subscription bitmask.

`poll_event` delivers connection, disconnection, RX, subscription and fault

events; RX/subscription events include the characteristic index. Output structs

require `struct_size`. Notifications require session, current link token and

characteristic index. They copy one 0–20-byte chunk; WOULD_BLOCK means retry

without advancing the message offset. CALC_OK means queued, not application

acknowledgment by the peer. `set_read_value` independently replaces a readable

characteristic's value (0–128 bytes), which persists across reconnections within

that session and is destroyed on close. Chunk longer application messages.



The OS retains 32 RX events and 16 TX chunks. RX overflow or uncertain transport

failure reports an explicit fault and disconnects; it never silently truncates

or overwrites. `disconnect` retains the session; `close`, return and F10 revoke

it immediately and finish cleanup in resident context. Old tokens are rejected.

The radio runs independently of GUI work, while the app polls events normally.



Wi-Fi APIs now wake on demand; keep normal asynchronous connect polling and

timeout/cancel handling. Apps do not manipulate radio power. See

[radio ownership](RADIO_DEMAND.md).



The provisional 0.20 input enum additionally exposes `CALC_KEY_HOME`,

`CALC_KEY_END`, `CALC_KEY_DELETE` and `CALC_KEY_BREAK` (22–25). This additive

extension changes no service layout or existing key value. All in-repository

apps and simulator are rebuilt with it; physical test images bind exact updated

package seals. Home/End are editing positions, Delete is forward deletion, and

Break is a distinct app-visible action rather than Escape or global F10 exit.

See `KEYBOARD.md` for sticky green-label mapping and press/release identity.



Applications export exactly one C symbol:



```cpp

extern "C" CalcResult calc_main(

    const CalcApi* api,

    const CalcLaunchInfo* launch_info);

```



ABI 0.20 appends a fail-closed OS-owned secure-random service. ABI 0.19 appends

OS-owned file import from Shared or SMB into app-private storage. ABI 0.18 appends typed synchronous I2C and SPI transactions to the existing

accessory table. ABI 0.17 appends a package-scoped read-only resource service. ABI 0.16 gives physical Backspace its own editing-only

`CALC_KEY_BACKSPACE` value while retaining `CALC_KEY_BACK` for physical Escape

and back/cancel navigation. ABI 0.15 standardized the resident keyboard policy:

accelerated typematic repeat, one-shot sticky Shift/Alt, and printable key

identity are consistent between firmware and simulator. ABI

0.14 appended an OS-owned semantic print-job service. ABI 0.13 added an

OS-owned streamed document service. ABI 0.12 added an

optional bounded TCP client-stream service. ABI 0.11 added

accessory-I/O and infrared service pointers, and ABI 0.10 defined display strings

as UTF-8 and added the resident extended 5×7 character collection documented in

`CHARACTER_SET.md`. These revisions happened to be append-only, but that history

is not a compatibility promise during the pre-final period. Firmware may leave

optional service pointers null when no validated network or accessory backend

is configured.



`CALC_ABI_VERSION` currently packs a 16-bit major and minor version. An

application accepts the table when the major equals the major it was compiled

for and the supplied minor is at least its required minor. This negotiation is

useful for detecting mismatches, but its pre-final major/minor policy may itself

change. Every public table begins with `struct_size`; consumers must check that

a field is present before reading it. Reserved service pointers are null until

their contracts are defined.



The ABI uses fixed-width integers, byte spans expressed as pointer plus length,

and explicit result values. C++ types, exceptions, containers, allocation, and

name mangling never cross the boundary. Applications must not retain any API,

launch-info, event, or string pointer after `calc_main` returns.



## Lifecycle



1. The shell validates the package, ABI range, identity, memory requests, and

   executable integrity before calling application code.

2. The runtime initializes the application's mutable data, BSS, stack, heap,

   and C/C++ static constructors.

3. The shell calls `calc_main` once with immutable API and launch tables.

4. The application owns the foreground loop. Input polling is nonblocking; an

   empty queue returns `CALC_ERROR_WOULD_BLOCK`.

5. Escape/back-navigation or exit requests cause the application to finish its

   work and return. Physical Backspace is not a lifecycle request. F10 is the

   resident global exit shortcut: PicoOS consumes it and returns

   `CALC_ERROR_EXIT_REQUESTED` from input polling or frame presentation. A

   normal return is `CALC_OK`; negative `CalcResult` values report failure.

6. The runtime runs C/C++ destructors, reclaims app resources, restores shell

   display/input state, records faults when necessary, and resumes the launcher.



The initial trust model runs one application at a time. Device firmware

invokes `calc_main` on an OS-managed FreeRTOS task backed by the package's

validated app stack. PicoOS controls scheduling and core affinity. Apps call

the service tables from their foreground execution context and use the same

ABI in the simulator. They receive an

application-scoped data path and a fixed 16-byte identity copied from the

package. The path is shell-owned and is not necessarily a native filesystem

path on every backend. Direct hardware access and app-created threads are

outside the app contract.



## Implemented services



- Core: structured log level, monotonic microseconds, and cooperative sleep.

- Display: dimensions, clear, clipped filled rectangle, shared 5x7 bitmap-font

  text (6-pixel character and 8-pixel line advance at scale 1), and explicit

  present. Simulator and firmware consume the same glyph definition.

- Input: nonblocking key-down/key-up/text event polling with timestamps,

  modifier bits, accelerated repeat, one-shot sticky Shift/Alt, and printable

  key identity suitable for frame-driven games. See `KEYBOARD.md`.

- Files (added in 0.2): application-scoped open/close/read/write/seek/flush,

  metadata, directory creation, rename/remove, and recoverable whole-file

  replacement. A failed close is not proof that buffered data reached the card.

  The resident retains unresolved file ownership for cleanup/retry and rejects

  a new app session while those closes still fail; exit cannot report successful

  restoration in that condition. App code must check write/flush/close results.

- Wall clock (added in 0.3): UTC Unix time, nanoseconds, a fixed current UTC

  offset in minutes, and explicit known/manual/network/host source flags.

- Capability bits (added in 0.4): an append-only 64-bit availability mask for

  core, display, input, files, wall clock, audio, and network services.

- Audio (added in 0.5): one bounded square-wave tone at a time, explicit stop,

  and nonblocking playback-state query.

- Indexed drawing (added in 0.6): clipped 4-bit indexed sprites and bitmaps with

  a caller-provided palette and optional transparent palette index.

- Shared files (added in 0.7): bounded whole-record reads and recoverable

  replacement in a durable application-ID namespace for explicitly published

  inter-application data.

- External memory (added in 0.8): one optional, bounded, volatile data-memory

  lease for the foreground application, with automatic reclamation on return

  or fault.

- Network export (added provisionally in 0.9): OS-owned destination selection

  and an asynchronous, progress-reporting export of a completed private file.

- Network import (added provisionally in 0.19): OS-owned remote file selection

  and an asynchronous, progress-reporting download into a caller-selected

  private local directory.

- Accessory I/O (added provisionally in 0.11): approved logical endpoint

  discovery, exclusive OS-owned leases, bounded copied requests, asynchronous

  jobs, cancellation, and deterministic cleanup. Descriptors expose logical

  IDs, profiles, conflict groups, and limits—not physical pin numbers.

- Typed accessory buses (added provisionally in 0.18): endpoint-specific I2C

  and SPI limit queries plus bounded synchronous transactions. I2C is 7-bit and

  supports write, read, and combined write/read with a repeated start. SPI is

  full duplex with OS-owned chip select. Apps select only advertised clocks,

  modes, and bit order; they never select pins, controllers, or chip-select GPIO.

- Infrared (added provisionally in 0.11): a higher-level bounded service layered

  over hidden broker endpoints for carrier-modulated transmit and demodulated

  capture. Transmit requests are copied before returning, capture results are

  copied only by `read_capture`, and every terminal handle must be released.

- TCP stream (added provisionally in 0.12): one OS-owned foreground IPv4 client

  stream with explicit open/status/read/write/close, a bounded connect timeout,

  nonblocking state, 1,024-byte calls, byte counters, and automatic cleanup.

- Documents (added provisionally in 0.13): one OS-owned foreground paged

  document. Version 0.13 streams PDF 1.4 into an app-private file with bounded

  rectangle, line, and UTF-8 text drawing; Cancel or app cleanup removes a

  partial file. Future print targets append to this semantic drawing contract

  rather than exposing printer languages to applications.

- Printing (added provisionally in 0.14): one OS-owned foreground semantic

  document and asynchronous job for the saved default printer. PicoOS selects

  PDF, PostScript, PCL5e, or plain text from the durable profile, stages output

  outside app-private storage, reports byte progress, and owns cancellation and

  cleanup. The Windows simulator advertises this service; device firmware

  leaves it absent until the Wi-Fi discovery/transport gates pass.

- Packaged resources (added provisionally in 0.17): up to four opaque handles

  into the exact validated format-0.5 `.capp`, with open-by-name, exact size,

  bounded offset reads, close, and unconditional cleanup. Resource bytes stay

  on SD and are not executable or writable through this service.

- Secure random (added provisionally in 0.20): up to 48 bytes per call from an

  OS-owned cryptographic entropy source. The RP2350 implementation uses the

  hardware TRNG with startup/continuous health checks and fails closed; the

  simulator uses Windows `BCryptGenRandom`. Applications must never substitute

  predictable data when this optional service is absent or returns an error.



The document service uses integer PostScript points (1/72 inch) and a top-left

origin. `begin_file` currently accepts `CALC_DOCUMENT_FORMAT_PDF`; the app then

begins and ends one or more pages before `finish`. Text is rendered using the

resident PicoOS 5×7 character collection, including every symbol in

`CHARACTER_SET.md`. The writer does not retain a full page or document in RAM.

See `PRINTING.md` and `apps/pdf-maker`.



The print service uses the same integer-point, top-left semantic drawing model.

`begin_default` returns `CALC_ERROR_NOT_FOUND` when no default profile exists.

After the app ends its pages, `submit` returns an opaque job handle. Status is

`CONNECTING`, `SENDING`, `COMPLETED`, `FAILED`, or `CANCELLED` and includes sent

and total byte counts. Apps may cancel an active job and must release every

terminal job. In device firmware the submitted spool advances independently

of status calls. If another file exchange or print job owns the network

worker, `submit` can return `CALC_ERROR_RESOURCE_BUSY` with the prepared

document still open for retry or cancellation. Returning or faulting reclaims the document, socket, and OS

staging file. Apps never receive printer addresses, languages, credentials,

discovery records, or sockets. See `PRINTING.md`.



The resource service is present only for a launched package that contains a

validated resource directory. `open` accepts one known package-relative UTF-8

name and returns `CALC_ERROR_NOT_FOUND` when absent. `size` reports the exact

stored byte count. `read_at` accepts at most 4,096 bytes, returns a short count

at the end, returns zero bytes exactly at end-of-resource, and rejects an offset

past the end. Four handles may be open simultaneously; a fifth returns

`CALC_ERROR_OUT_OF_MEMORY`. Apps receive neither an SD path nor enumeration,

seek state, decompression, or access to another package. Every handle becomes

invalid when closed or when the app returns/faults. See `../resource handling.md`

and `apps/resource-check`.



The TCP service accepts an explicit four-byte IPv4 address and host-order port.

`open` never blocks through connection establishment: status reports

`CONNECTING`, `CONNECTED`, `PEER_CLOSED`, or `FAILED`. Successful reads and

writes return the exact transferred byte count; temporary unavailability is

`CALC_ERROR_WOULD_BLOCK`. An application closes its handle explicitly, and the

OS closes any remaining stream on app exit or fault. The service is a bounded

diagnostic byte stream—not W5500 register access, a hardware-socket lease, DNS,

TLS, UDP, a server/listener, or a general remote-filesystem API. See

`TCP_TERMINAL.md`.



Everyday firmware routes each new TCP open according to F5 → TCP ROUTE.

Automatic tries Ethernet, then Wi-Fi on initial connection failure within the

original requested timeout. The app retains the same handle and keeps polling

CONNECTING. Once established it stays on that provider; authentication failures,

peer close and broken sessions never trigger command replay or route switching.

Explicit Ethernet-only/Wi-Fi-only choices are resident settings. ABI0.22 layout,

request flags (zero) and package compatibility are unchanged. See

`NETWORK_ADDRESSING.md#tcp-route-selection` for exact timeout and cleanup rules.



The simulator advertises both 0.11 services with virtual endpoints, deterministic

capture fixtures, and a fail-dark trace. Device firmware currently advertises

neither service: compiling the common state machines for Arm does not establish

that GP0, any other pin, a connector, or an accessory circuit is electrically

available. The user's planned profile is transmit-only and does not reserve GP28.

See `ACCESSORY_IO.md` and `IR_REMOTE.md`. The simulator also advertises ABI

0.12's real host TCP stream. Firmware can supply the same API through

configured Wi-Fi. The cross-built W5500 backend has its own physical

activation gate.



The ABI 0.9 networking pointer is deliberately a `CalcNetworkExportApi`, not a

general networking interface. An app closes a file in its private data scope,

then calls `request` with that relative local path and a proposed filename.

PicoOS owns the text destination picker and may keep `request` inside that modal

OS interaction until the user confirms a folder or cancels. Once accepted, the

app receives an opaque nonzero handle for the asynchronous transfer, queries

`status`, may `cancel` an active job, and must `release` a terminal job. Version

0 supports one file exchange job. Device file exchange shares its worker with

printing. A busy worker can cause `request` to return

`CALC_ERROR_RESOURCE_BUSY` without issuing a handle. OS-owned picker

cancellation can return `CALC_ERROR_EXIT_REQUESTED` before a job is accepted.

Returning or faulting cancels and reclaims outstanding jobs.



Status reports `CONNECTING`, `TRANSFERRING`, `PUBLISHING`, `COMPLETED`, `FAILED`,

or `CANCELLED`, plus transferred and total byte counts and the terminal

`CalcResult`. A successful status query returns `CALC_OK` even when the job's

terminal result is a failure; the failure is in `status.result`. The app never

receives a server name, share path, credentials, socket, SMB handle, or remote

filesystem API. The local source is retained, final publication does not

silently overwrite an existing destination, and incomplete output uses an

OS-owned temporary name. See `docs/NETWORK_EXPORT.md`.



ABI 0.19 adds the separate `CalcNetworkImportApi`. An app supplies only an

existing relative directory inside its private data root. PicoOS presents an

OS-owned location and file browser containing directories and regular files

beneath either the public SD `/shared` root or one selected saved SMB root.

After the user chooses one file, `request` returns an

opaque handle and the app polls the same connecting/transferring/publishing/

terminal lifecycle. Status additionally returns the bounded relative local

path selected by PicoOS, which preserves the remote basename.



Import downloads to an OS-owned temporary file in the requested directory,

flushes it, and renames it to the reported final path only after all bytes have

arrived. An existing local file is never replaced implicitly. Cancellation,

failure, app exit, or fault removes the incomplete local temporary; the source

is read-only and remains untouched. Apps receive neither provider path nor

credentials. The provisional C table retains its `CalcNetworkImportApi` name,

but provider selection belongs entirely to PicoOS. C++ applications may use

`calc::sdk::NetworkImport`.



For an accepted file exchange or print job, successful cancellation means the

service accepted the request. Continue processing input and querying status

until the job reaches `COMPLETED`, `FAILED`, or `CANCELLED`, then release its

handle. A concurrent completion can win the race with cancellation. During

foreground exit, the app can return so PicoOS can finish cancellation and

cleanup.

The current input key enum assigns values to the PicoCalc function row without

turning a physical key into a text character. `F1` currently uses

`CALC_KEY_MENU`; `F2` through `F10` use `CALC_KEY_FUNCTION_2` through

`CALC_KEY_FUNCTION_10`. These provisional numeric assignments may be cleaned up

before the initial final revision. While an app is

active, however, PicoOS reserves and consumes F10 as the global foreground exit

shortcut. Apps do not receive its key-down or key-up event and must treat

`CALC_ERROR_EXIT_REQUESTED` from both `poll_event` and display `present` as a

request to leave their loop and return normally. The request remains latched

until return, so a modal screen cannot swallow it accidentally. F1-F9 are

optional shortcuts rather than a capability promise: core workflows remain

reachable with navigation and Confirm/Escape. The Windows simulator applies the

same F10 policy.



ABI 0.15 normalizes the STM32 controller's press/HOLD/release reports. Arrows,

physical backspace, and printable keys repeat after 350 ms, initially every

60 ms and then every 30 ms after 1.2 seconds. Confirm, Escape, Tab, modifiers,

and function keys do not repeat. Shift and Alt remain latched after a tap until

the next ordinary key; holding either modifier still applies it conventionally

to multiple keys, and a second tap cancels a latch. Control is not sticky.



ABI 0.16 separates the two previously conflated physical keys. Backspace emits

`CALC_KEY_BACKSPACE`, repeats, deletes only editable content, and is a no-op

when there is nothing to delete. Escape emits the historically named

`CALC_KEY_BACK`, does not repeat, and performs back/cancel navigation. Apps

must never interpret `CALC_KEY_BACKSPACE` as navigation, cancellation, screen

closure, or app exit. F10 remains the OS-owned global exit action.



Printable input produces KEY_DOWN and KEY_UP events with `key` set to

`CALC_KEY_NONE` and `codepoint` carrying the character, plus the ordinary TEXT

event on each press/repeat. GUI controls consume TEXT. Games track KEY_DOWN and

KEY_UP, ignore duplicate down events for a key already held, and update motion

once per frame. Exact semantics and timing are in `KEYBOARD.md`.



File paths are UTF-8, relative, and use `/` separators. Empty components,

`.`/`..`, absolute paths, drive prefixes, backslashes, controls, malformed UTF-8,

and paths over 240 bytes are rejected. The OS maps them beneath the calling

application's identity-owned data directory; applications cannot select another

application's root. Handles are opaque and cease to be valid when closed or when

`calc_main` returns. `replace` is the preferred settings/save operation: it

synchronizes a temporary file and uses a recoverable old/new transaction so a

subsequent access resolves an interrupted update to one complete version.



Wall-clock reads return `CALC_ERROR_WOULD_BLOCK` while device time is unknown;

applications must not substitute the monotonic boot timer as a calendar date.

Once time is set manually or synchronized, firmware advances it with the RP2350

always-on timer while powered. The offset is the current local offset, including

any daylight-saving adjustment already chosen by the OS; it is not a timezone

rule database. The simulator marks its operating-system-provided clock as known.

Changing the OS offset preserves the UTC instant and source-quality flags.

Later network synchronization retains the current offset. Simulator launcher

apps receive that launcher's saved offset; standalone app runs use Windows'

local offset. Neither route changes the Windows system clock.



Audio accepts 20–20,000 Hz, duration from 0 through 600,000 milliseconds, and

volume from 0 through 255. Duration zero means continuous playback until

`stop`; volume zero is valid silence. Starting a tone replaces the previous

one. PicoOS stops audio unconditionally when `calc_main` returns or faults, so

an app cannot leave the speaker active. The host simulator models duration and

status without producing host-computer sound; the device backend uses the two

PicoCalc PWM audio pins. Waveform/sample playback may be appended in a later

minor ABI.



Capability bits report whether a service exists in this launch; they are not a

security permission or a promise that an operation will succeed. An app must

check both its required ABI minor and the relevant bit/table pointer. Unknown

bits are ignored. The simulator advertises export and import when its confined

Shared and simulated-SMB providers are initialized. Ordinary device firmware

contains the confined `/shared` and SMB providers and both implementations;

one explicit activation gate leaves both capability bits absent and both table

pointers null while physical SD/radio/NAS and resilience tests remain pending.

Apps must therefore handle unavailable transfer services.



Secure random is advertised only when the platform source initialized and both

`CALC_CAPABILITY_SECURE_RANDOM` and `api->secure_random` are present. Calls with

a null destination, zero size, or more than 48 bytes are rejected. A protocol

library may request several bounded fills to seed its own reviewed DRBG; it must

propagate failures and must not fall back to wall time, monotonic counters, MAC

addresses, or an ordinary application PRNG. PicoOS disables the SDK's competing

TRNG seeding path so the resident provider is the sole hardware-entropy owner.



External memory is advertised only when both

`CALC_CAPABILITY_EXTERNAL_MEMORY` and `api->memory` are present. The standard

Pico 2 W advertises neither. The Plus target exposes the portion of its detected

PSRAM that remains after any statically reserved firmware PSRAM. Applications

query capacity, availability, alignment, and properties before requesting a

region. Version 0.8 permits one region at a time; `preferred_bytes` is

best-effort, zero requests all available bytes, and the granted size is never

less than `minimum_bytes`. The address is OS-selected and must never be assumed

to be a board-specific constant.



The first contract guarantees readable, writable, volatile external data

memory with 16-byte alignment. It does not guarantee executable storage, DMA

suitability, preservation after release, zero-filled contents, or equal speed

to internal SRAM. The application may suballocate its one region. It may release

the exact returned pointer early; PicoOS releases any outstanding region

unconditionally during application cleanup. Portable `.capp` v0 initialized

data, BSS, heap, and stack remain in the fixed 192 KiB internal-SRAM arena, so

external memory is an optional application-managed workspace rather than a

silent change to executable placement.



The above pointer contract does not cover the PicoCalc mainboard's separate

8 MiB GPIO-connected PSRAM. ABI 0.21 supplies `CalcBufferedMemoryApi` instead.

Never return a serial-memory offset in `CalcMemoryRegion.data` or advertise the

old pointer capability merely because U301 exists.



### Optional buffered memory (0.21)



Use `calc_buffered_memory_is_available` or `calc::sdk::BufferedMemory::valid`

before calling. Service presence is not evidence that the physical bank has

been tested or admitted. `query` performs no device I/O and reports capacity,

available bytes, maximum transfer (4096), and an explicit state: unavailable,

profile required, available, in use, unhealthy, cleanup pending, resource busy.

Capacity is the configured maximum, not a successful probe result. Only a

successful `acquire` confirms provider initialization. Busy can still occur

after a successful query. Do not spin without polling input.



- Initialize output `struct_size` in C; the C++ wrapper does this. Reserved

  fields are zero on output. Handles are opaque, nonzero 64-bit identities.

- `acquire(minimum, preferred)` accepts a positive minimum and either zero

  preferred (all available) or preferred >= minimum. Grant is at least minimum

  and no greater than preferred/bank capacity. One live allocation per app;

  a second acquire reports resource busy. Insufficient capacity is no space.

- Read/write use a byte offset and 1–4096 bytes. Entire ranges must fit the

  granted allocation without overflow. Calls are synchronous and copy data;

  no CPU pointers, DMA targets or executable storage are supplied. Initialize

  data before reading it: allocation contents are unspecified.

- Device I/O failure can change part of the destination or stored data and

  quarantines the allocation. Release it; a fresh acquire explicitly retries

  provider initialization. Invalid arguments/busy do not corrupt a healthy bank.

- Release invalidates the handle. App return/cooperative F10 reclaims it too;

  failed cleanup retains ownership and prevents unsafe reuse. Prior-app handles

  cannot access a later allocation. A hard fault/watchdog uses reboot recovery.

- Calls are serialized by the one foreground app. Do not call from interrupts

  or concurrently; the internal bus lock arbitrates other devices, not app

  threads. Poll input between chunks so cancellation and watchdog service work.



Ordinary hardware firmware omits this capability. The restricted PSRAM image

exposes it but defaults to profile required until operator admission. The host

simulator exposes an 8 MiB logical provider; its virtual accessory devices use

a separate model and do not prove simultaneous physical pin compatibility.

See `apps/buffered-memory` for a full-bank fixture and `PSRAM_TEST.md` for the

physical gate. The older Plus pointer-memory service remains separate/deferred.



Shared-file paths follow the same relative UTF-8 validation rules as private

files. Both operations receive the 16-byte publisher application ID. Records

map beneath private OS state at `/picoos/records/<publisher-id>/` on FAT;

applications must not construct

that path. A read reports the complete required size and returns

`CALC_ERROR_NO_SPACE` when the supplied buffer is too small. Replacement uses

the same recoverable old/new transaction as private `replace`. ABI 0.x runs

trusted applications, so any app that knows a publisher ID and record name may

read or replace it; record formats therefore require their own version and

integrity validation. Calculator's first such contract is documented in

`docs/CALCULATOR_VARIABLES.md`.



`draw_indexed4` consumes row-major packed pixels with the left/even pixel in the

high nibble and the right/odd pixel in the low nibble. Width and height must be

nonzero and at most 1024, the palette must contain 1 through 16 entries, and the

packed byte span must contain at least `ceil(width * height / 2)` bytes. A

transparent index of `-1` disables transparency; otherwise it must name an

entry in the supplied palette. Drawing is clipped to the display, including

negative origins, without requiring an application-sized temporary buffer.



## Identity and data ownership



The 16-byte application ID is the durable owner of application data. A new

version of the same app keeps the same ID and therefore sees the same data;

forks, clones, and unrelated apps must receive new IDs. Display name, package

filename, and `/apps` folder placement may change without changing identity.

PicoOS rejects an all-zero ID and blocks all installed packages that claim a

duplicate ID. It audits the whole `/apps` tree rather than only the visible

folder; if the bounded audit cannot complete, launch is disabled instead of

assuming the catalog is safe. The shell alone maps the ID to `/data/<32 lowercase hex

digits>` on FAT; apps use relative paths through `CalcFilesApi` and must not

construct or open that physical directory. Uninstalling a package does not

silently delete identity-owned data; a later user-facing removal policy must

offer that as a separate explicit choice.



## Current results



The current numeric assignments are listed below. They may be renumbered or

replaced before the initial final revision; the repository must rebuild every

consumer and reject incompatible packages when that happens.



| Result | Value | Meaning |

|---|---:|---|

| `CALC_OK` | 0 | Operation completed. |

| `CALC_ERROR_INVALID_ARGUMENT` | -1 | Bad pointer, size, flags, handle, path, or value. |

| `CALC_ERROR_UNSUPPORTED` | -2 | Valid request is not implemented by this service. |

| `CALC_ERROR_IO` | -3 | Device, filesystem, or transport failure. |

| `CALC_ERROR_OUT_OF_MEMORY` | -4 | RAM or bounded resource/handle pool exhausted. |

| `CALC_ERROR_INCOMPATIBLE_ABI` | -5 | Required ABI or table is unavailable. |

| `CALC_ERROR_WOULD_BLOCK` | -6 | Nonblocking operation has no result yet, or wall time is unknown. |

| `CALC_ERROR_EXIT_REQUESTED` | -7 | Shell asks the foreground app to return. |

| `CALC_ERROR_NOT_FOUND` | -8 | Requested object does not exist. |

| `CALC_ERROR_ALREADY_EXISTS` | -9 | Exclusive creation or rename destination already exists. |

| `CALC_ERROR_PERMISSION_DENIED` | -10 | Scope, access mode, or media policy forbids the operation. |

| `CALC_ERROR_NO_SPACE` | -11 | Storage or a bounded memory region cannot satisfy the complete request. |

| `CALC_ERROR_INVALID_STATE` | -12 | Service is inactive or already has an incompatible outstanding operation. |

| `CALC_ERROR_RESOURCE_BUSY` | -13 | A lease, endpoint, conflict group, or exclusive service is already occupied. |

| `CALC_ERROR_PROFILE_RESTRICTION` | -14 | The active logical profile forbids an otherwise meaningful operation. |

| `CALC_ERROR_TIMEOUT` | -15 | A bounded operation expired before completion. |

| `CALC_ERROR_CANCELLED` | -16 | The caller or OS cancelled an accepted operation. |



An API may document a narrower set of results. Unknown negative values must be

treated as failure and may be logged; applications must not assume all failures

are permanent.



Display colors are packed `0x00RRGGBB`. Coordinates are signed so clipping is

well-defined; sizes and text scales are unsigned. `present` is the service yield

point for a completed frame and may report `CALC_ERROR_EXIT_REQUESTED`. Input

polling is the other standard yield point. The scheduler can pause and resume

a native app, but normal F10 exit still requires the app to observe the request

and return. Keep foreground work bounded and call the yield points regularly.



## Host and device builds



The Windows simulator dynamically loads `calc_main` from an app DLL. This gives

fast compile/run/test cycles without pretending x64 machine code can run on the

Pico. The device toolchain compiles the same source for RP2350 Arm Secure and

links separate XIP and SRAM images into one hybrid `.capp`. PicoOS prefers the

SRAM image so eligible apps do not rewrite onboard flash; the XIP image retains

the large-app and legacy fallback path. Source code and public API calls do not

know which placement or host backend is used.



The simulator defaults to the standard `pico2w` profile; pass

`--board pico-plus2w` to model an 8 MiB external-memory device.



Module mode maps network export and import to a separate host directory. Pass

`--export-root <directory>` to choose it; otherwise the simulator uses a

`sim-network-share` sibling of the module data directory. Interactive runs show

the OS-owned destination folder or source file selection flow. Headless export

selects the share root, while headless import deterministically selects the

lexically first bounded regular file. Both retain confinement, conflict,

progress, temporary-file, and final-rename behavior.



The automated-test launch flag asks a conformance app to render one deterministic

frame and return. It does not change production lifecycle semantics.

## Local interface discovery

The optional tail of `CalcUdpApi` exposes `neighbor`. Check the table size and callback pointer before use. With an open W5500 UDP handle, `CALC_NEIGHBOR_START` temporarily claims socket 0. `REQUEST` issues an ARP request for one eligible address on the configured local subnet. `READ` returns an observed sender IPv4/MAC pair. A zero IPv4 address represents an unaddressed sender. `WOULD_BLOCK` is retryable and `NOT_FOUND` means an unrelated frame was consumed. `STOP` releases socket 0 for foreground TCP. Closing UDP or returning from the app releases the session. The OS owns the frame format and socket registers.

A discovery client can call `neighbor(context, handle, CALC_NEIGHBOR_ENABLE_MDNS, NULL, NULL)` after opening port 67 on either interface. A successful opt-in permits DNS-SD queries to 224.0.0.251 port 5353. Legacy unicast replies from port 5353 arrive alongside BOOTP client requests. Dispatch by source port and reserve 1472 receive bytes for a full Ethernet-MTU reply. Other sends retain the 1024-byte limit. An unsupported operation indicates the original BOOTP/ARP service. Closing the handle clears the opt-in. The ABI table layout is unchanged.

The Wi-Fi interface ID opens a BOOTP listener on port 67 and holds a radio lease. Poll interface status while the station joins. Receive installs the UDP listener on the station netif, and checks link generation. Neighbor requests use lwIP ARP and reads return entries observed in that interface's ARP cache. Close, app exit or standby releases queued packets, socket, and radio lease. Each handle belongs to its selected interface.

Numeric TCP opens may set `CALC_TCP_OPEN_ETHERNET_ONLY` or `CALC_TCP_OPEN_WIFI_ONLY` for interface-scoped diagnostics. An empty flags field retains the normal route selection. A foreground app must end W5500 neighbor collection before making a TCP connection.

### In-app receiver enrollment

The SDK header calc/keyboard_receiver.hpp negotiates input report layouts on the dedicated receiver over the existing BLE client ABI. It can send app-defined HID input fields and matching reports. See accessories/keyboard-receiver/README.md for field limits, wire format and a joystick example.

Check the optional CalcBleClientApi tail and receiver_pairing_version before using pair_begin and pair_state. Scan, select a receiver token and begin pairing while its physical enrollment window is open. WAIT continues asynchronously. SAVED confirms that the bond and receiver metadata were stored. Cancel with scan(context, 0). Peer selector 2 lists button-enrolled receivers and re-encrypts the selected bond with a 16-byte LE Secure Connections key. Selector 1 retains the normal saved-peer list and the ordinary pairing policy.
