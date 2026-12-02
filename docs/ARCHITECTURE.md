# PicoOS Architecture

2026-12-01 - Dedicated receiver input layouts belong to PicoOS apps. The paired receiver accepts bounded HID field descriptions over the existing BLE client ABI, rebuilds the USB report descriptor on commit, and forwards report IDs and payloads. Default keyboard, pointer and media operation uses the built-in layout. Profile changes use a USB detach/attach; a matching profile skips it. Layouts are volatile and supplied on connection.

2026-11-24 release decision: the user promotes the installed everyday standard
Pico 2 W build to beta without executable changes. See BETA_STATUS.md for current
scope. Apps remain unrestricted by fixture identity; Bluetooth and other services
use saved permission/demand and resource ownership. Beta does not remove integrity,
recovery or electrical checks. ABI0.28/layout4/controller53540111 are installed;
older candidate/pending paragraphs below are historical. The initial-final rule
and provisional ABI remain in force.

2026-11-24 mouse-output candidate: ABI0.28 extends the resident USB HID service
with relative pointer reports. One owner and an eight-report ordered queue span
the existing boot-keyboard interface and a separate mouse interface; exit/sleep
release both. Compact queue storage funds the second TinyUSB interface without
reducing the libc headroom gate. Keyboard0.3.0 owns Ctrl+] mode selection and
arrow acceleration, routing through USB or the existing Bluetooth HID API.
Controller53540111 is unchanged. Device installation/physical acceptance pending;
see ../proofs/MOUSE_MODE_2026-11-24.md.

2026-11-24 standby candidate adds LCD sleep, radio/PHY shutdown and bounded
dual-core hardware SLEEP while retaining the foreground app and all SRAM.
Network connections may close; they are not silently replayed after wake.
USB/DMA/quiescence guards retain lighter servicing when exclusive sleep is
unsafe. Controller53540110 uses WFI between scans, without STOP or a loader
change. See SUSPEND_SERVICE.md and ../proofs/STANDBY_2026-11-24.md for limits and
pending power acceptance. No app ABI, flash-layout or dependency-version change.

2026-11-23 power policy: short Power suspends/resumes the same foreground app;
that behavior is physically accepted on controller0E with the Pico wake fix.
Explicit Settings shutdown remains a separate checked close/sync/power-off
transaction. Controller0F enables the verified RTC and ordinary soft-off service
permissions at boot, retaining actual hardware readiness gates. No host test
command is needed; unaccepted STOP mode remains off. This0F policy is built and
installed; read-only normal-startup RTC/OS-clock/power-ready observation passed.
Historical operator-only admission
and short-Power shutdown-confirmation descriptions below are superseded.

2026-11-21 GPIO update: ABI0.27 adds app-scoped digital input/output and GP28
analog input through the accessory service. The explicit saved GPIO header
boot mode excludes W5500/PSRAM and restores leased pins to inputs on exit.
See [App GPIO](APP_GPIO.md) for the current contract, mapping and acceptance;
older statements below about no physical accessory endpoint predate this work.


2026-11-21 coordinated-candidate decisions: controller protocol1.3 has a separate
read-only power-request counter (not a key code). PicoOS owns app-exit handoff,
confirmation, worker cancellation/join, save/close/sync/unmount and guarded power
commit. The stock long-press emergency path remains unchanged. ABI0.25 exposes
standard composite HID through one resident owner; arbitrary GATT stays app-defined.
Saved Bluetooth permission is separate from controller awake/asleep state.
See [Monday installation](MONDAY_INSTALLATION.md), [shutdown](SHUTDOWN_SERVICE.md)
and [HID](BLUETOOTH_HID_API.md). These are software candidates, not physical acceptance.

Status: everyday native execution, storage, Wi-Fi/W5500 and print/SMB services
are enabled on the standard Pico 2 W with factory keyboard firmware. Optional
Bluetooth/shared-PSRAM/controller work retains separate gates. See the current
[readiness checklist](FIRMWARE_READINESS.md), not historical gate statements.

Active compute module: **standard Raspberry Pi Pico 2 W only**. As of
2026-11-15, Pimoroni Pico Plus 2 W development is deferred until the user
resumes it. The Plus profile and optional-memory design below are retained
architecture, not a requirement to build, maintain or validate a second target.
Standard-board progress and readiness do not depend on completing Plus gates.

## Product model

BLE ownership (2026-11-21 correction): apps supply bounded GATT definitions
through provisional ABI0.24. The OS validates/copies the schema, constructs its
database and owns connections, CCCDs, queues and radio callbacks. MODUS/Nordic
UART is a diagnostic app definition, not an OS profile. Tables change only
without a live connection; schema-derived unbonded identities separate caches.
The existing secured HID lab helper remains separate. See
[app-defined Bluetooth](APP_DEFINED_BLUETOOTH.md).

Enabled radios are demand-owned, with a 15-second idle grace period. Wi-Fi gets
bounded startup/periodic time-sync demand and service leases for TCP, printing,
SMB and discovery. Bluetooth starts on profile/scan/pairing demand. Neither
side deinitializes the shared chip underneath the other. See
[radio policy](RADIO_DEMAND.md). The resident flash reservation is now 1.5 MiB;
[layout4 installation](FLASH_LAYOUT_UPGRADE.md) uses a coordinated firmware/app
replacement and clean storage initialization. The user has authorized discarding
development test data and pins; backup/migration is not a prerequisite.

PicoOS is a resident native application launcher for the PicoCalc. It is
intentionally closer to a TI calculator shell than to a general-purpose desktop
operating system. One trusted foreground application runs at a time and accesses
hardware through a versioned, currently provisional shell API.

## High-level components

ABI0.22 adds app-scoped Ethernet UDP (W5500 socket6) independently of the TCP
route and socket7 OS DHCP. USB keyboard output is an explicitly armed bounded
report service; the USB composite retains CDC maintenance and vendor recovery.
The shared queue is serviced only in TinyUSB callback context. App exit revokes
both services. See [BOOTP and USB keyboard](BOOTP_AND_USB_KEYBOARD.md) for limits
and pending physical acceptance; no Bluetooth production claim is implied.

Resident [Wi-Fi setup](WIFI_SETUP.md) stores eight profiles with a preferred
startup network and asynchronous fallback. The shell owns durable changes;
network maintenance consumes a single atomic request and owns its working
catalog/radio state. No app ABI change or per-app credentials are introduced.
Each profile owns its DHCP/static IPv4 settings. Ethernet has a separate saved
configuration and bounded DHCP client, polled on the shell/foreground owner
through existing yield points. It does not share SPI work with the Wi-Fi task.
See [Network addressing](NETWORK_ADDRESSING.md) for persistence, lease lifecycle,
W5500 socket allocation and remaining hardware acceptance.

The everyday TCP service owns a per-connection router. Settings → TCP ROUTE
selects Ethernet-first/Wi-Fi fallback (default), Ethernet only, or Wi-Fi only.
It samples this preference on each open, uses one opaque app handle, and closes
an unsuccessful wired attempt before trying Wi-Fi within the original timeout.
Established sessions never move or replay. BOOTP UDP, Wi-Fi printing and SMB
retain their separate ownership. No ABI layout change is required. See
[TCP routing](NETWORK_ADDRESSING.md#tcp-route-selection).

SD startup admission and late service restoration are described in
[SD_STARTUP_RECOVERY.md](SD_STARTUP_RECOVERY.md). An unavailable startup volume
is retried only while idle; once admitted, it is never automatically remounted
under application or worker handles. File/resource/document/network bindings
become available together after the first successful mount. This does not add
card hot-swap or bypass existing native-app and physical-feature gates.

UI ownership is split intentionally: the resident OS owns the physical display,
input and drawing ABI; the shared app-linked controls framework owns deferred
control invalidation, clipped partial painting, layering and popup restoration.
Apps set control properties and call Form's update painter once per batch,
instead of keeping per-app dirty/focus/popup lists. Apps own page transitions and
custom graph/game content; custom content that can be covered by controls should
participate as a control so the Form can restore it. This adds no framebuffer,
resident widget service or ABI layout. See `UI_CONTROLS.md`.

The resident app catalog retains one sorted visible page of metadata/icons,
with cursor scans for adjacent pages and full-directory search. Global navigation
counts are independent of the bounded icon buffers. Saved-ID and duplicate-ID
checks remain mandatory; scan limits/errors are explicit. See `LAUNCHER_CATALOG.md`.

```text
Compute-module flash
├── recovery/update mechanism
├── resident PicoOS firmware
│   ├── launcher
│   ├── package loader
│   ├── application ABI
│   ├── display and keyboard services
│   ├── filesystem and settings services
│   ├── audio and networking services
│   ├── optional accessory-I/O broker and device services
│   └── fault handling
└── managed application XIP cache

RP2350 internal SRAM
├── shell state, stacks, and hardware buffers
├── shared service memory
└── application code/data region when RAM execution is selected

Optional board PSRAM
└── one OS-managed, volatile foreground-app data arena

PicoCalc mainboard serial PSRAM (restricted isolated testing; production disabled)
└── optional OS-managed buffered data bank; shared expansion ownership

SD card
├── /apps/*.capp
├── /apps/<user folders>/*.capp
├── /data/<application-id>/
├── /shared/                         public user/app exchange space
└── /picoos/
    ├── /records/<publisher-id>/     structured shared-record backing
    └── /shares.pshr                 saved SMB profiles
```

The firmware has one source tree and two build profiles: standard Raspberry Pi
Pico 2 W and Pimoroni Pico Plus 2 W. The Pico SDK requires a separate UF2 for
each because board flash geometry, PSRAM setup, and wireless pins are compile-time
configuration. This is not an OS fork: launcher, services, loader, application
ABI, and SD-card contents remain common.

The SD card is the authoritative application store. Format 0.2/0.5 packages carry
separately linked SRAM and XIP images plus a bounded installation-time XIP
relocation table built from the same source. PicoOS uses an explicit matching
pin first, otherwise prefers the SRAM image when its fixed 96 KiB code and 96
KiB mutable/heap/stack halves fit, avoiding onboard-flash writes for current
small applications. The XIP image retains the large-app path, and legacy format
0.0/0.1 packages remain accepted. Placement is hidden behind the public ABI;
see `APP_PLACEMENT.md`. Format 0.5 additionally carries up to 32 immutable named
resource payloads. ABI 0.17 binds a read-only, four-handle service to the exact
validated package selected by the launcher. Those bytes remain on SD, are
checked on access against the digest index verified at launch, and do not consume executable flash or
the internal-SRAM app arena. Resource-only updates retain the same executable
digest and reuse byte-identical installed code. See `../resource handling.md`.
Assets that do not require random CPU instruction fetch remain on the SD card.
The portable version 0 application profile is deliberately bounded by the
standard 4 MiB board even when running on a Plus. A unified allocator divides
application flash into a 512 KiB transient head plus 64 KiB allocation units.
Both boards expose twenty-nine logical pin entries, backed by thirty-six physical
units on standard and 228 on Plus; either transient or pinned apps may span
adjacent units. Logical pin numbers do not encode physical addresses. The
transient path retains a 2.75 MiB maximum when the required following
units are free. Format 0.2's installation relocations permit every pinned
extent's ordinary XIP address. Exact geometry and power-loss rules are in
`PERSISTENT_APP_STORE_PLAN.md`. Runtime QMI remapping is unnecessary and remains
outside the first implementation. ABI 0.8 may
explicitly lease the unused portion of the Plus board's PSRAM as volatile,
data-only external memory. The lease is optional, address-independent, and
automatically reclaimed, so it does not change `.capp` v0 placement or make
ordinary packages silently Plus-only.

Managed-flash mutations run from the shell task pinned to core 0. The SDK
`flash_safe_execute` hook uses a persistent static core-1 worker (2 KiB stack),
which parks in SRAM with interrupts disabled before the writer disables its own
interrupts and mutates flash. It does not allocate a temporary task per page:
that SDK default exhausted the RTOS heap during the first physical XIP install.
Cancellation retains the occupied handshake until worker acknowledgement;
overlapping, ISR, pre-scheduler, core-1 and migrating-task writers fail closed.
The linked-worker disassembly is checked by the firmware build, including Debug
builds. This changes no application ABI, managed-store layout or package format.

Launcher folders are ordinary directories under `/apps`. The directory tree is
presentation only: moving a `.capp` between folders does not change the package,
application identity, executable cache, or application-owned data directory.
The shell generates folder icons and never follows filesystem links while
cataloging applications. A bounded whole-tree identity audit runs before app
launch is allowed. Duplicate IDs are blocked because they would otherwise share
the same persistent-data owner; an incomplete audit fails closed.

The root All view also contains a resident Settings system tile. It is generated
by the shell rather than discovered from `/apps`, so it remains available with
an empty or damaged application catalog and cannot collide with an app identity.
F5 opens the same view directly. Device and Windows launchers expose the same
route.

The shell also owns idle power behavior. Its current hardware-independent model
dims the keyboard backlight after a recoverably stored timeout. Dimming never
disables input or consumes a wake key: the first event restores the light and
performs its normal action, including repeats and release. Deep sleep remains a
physical bring-up decision because display, keyboard-controller, radio, and SD
wake/current behavior must be measured on the user's unit.

The planned custom STM32 controller image treats normal shutdown as a
coordinated RTC-retaining soft-off: PicoOS quiesces storage and services before
the controller removes compute-module power, enters Stop mode, and later
restores power on a physical button event. A distinct forced/safety PMU
shutdown remains available and may lose time. Keyboard transport, power, RTC,
telemetry, backlight, headphone, diagnostics, recovery, and optional low-rate
GPIO are one controller project defined by `STM32_FIRMWARE_PLAN.md`; scheduled
wake is intentionally excluded.

As of2026-11-20 the implementation path is a derivative of the pinned stock
controller, preserving its register interface and adding versioned commands.
The candidate exposes physical events/snapshots and coherent Caps state; stock
power/charging remains. Prepared RP firmware selects protocol 1.2 after identity
and capability checks; factory controllers keep stock FIFO input. Recovery
releases stale app-held keys and suppresses uncertain held keys until release.
Neither updated image is installed. RTC-retaining shutdown is still a pending feature,
not behavior of that candidate. See `STM32_STOCK_ROADMAP.md` for staged admission.

2026-11-21 adds a separate real RTC stage: stock-derived F103 LSE/counter/backup
register adapter and RP time synchronization through the same serialized input
session. Manual/NTP authority wins over retained hardware time; startup saved
time is only a fallback. Asynchronous acceptance is confirmed by later valid
readback. No new app ABI, physical power-off behavior or wake capability follows
from the RTC stage. Application file cleanup now reports close failures and
retains failed file ownership for retry; it cannot acknowledge safe quiescence
while those writes remain unresolved.
This extends through Shared SD/network transfer cleanup: dependent services
must release files before the app's file scope ends, and new app admission
retries prior cleanup before rebinding. A private shutdown transaction is now
wire-checked, including ambiguous COMMIT handling, but its whole-OS barrier and
board actions remain unbound. See `SHUTDOWN_SERVICE.md`; no physical soft-off
feature is enabled by this infrastructure.

Private application data remains confined to `/data/<application-id>/`. ABI 0.7
adds an explicit shared-record boundary under `/picoos/records/<application-id>/` for
durable, documented inter-application data such as Calculator variables. Trusted
applications address a publisher by its durable application ID and a validated
relative record name; they never receive an unrestricted SD path. Shared
replacement is power-failure recoverable. The version 0 trusted-app model does
not add per-reader permissions, so publishers must version and validate their
record formats.

ABI 0.8 adds a separate optional external-memory service. The standard board
has no service; the Plus board contributes its detected PSRAM after any
firmware-reserved PSRAM section. One foreground app may lease one aligned arena
and suballocate it internally. PicoOS retains the controller and lifecycle,
reclaims the lease on every exit path, and makes no execution or DMA guarantee.

This pointer-based service refers to module QMI memory, not the 8 MiB U301
serial PSRAM fitted to the PicoCalc mainboard. `MAINBOARD_PSRAM_PLAN.md` defines
the new direction: an optional opaque data-bank handle with
bounded read/write calls and OS-owned GPIO/PIO transactions. It participates
in the accessory resource broker as a hidden built-in service. Initial leases
may exclude all J703 accessories for their lifetime; the user accepts that
tradeoff. A revised PSRAM-aligned SPI profile may later permit W5500 sharing
under a per-transaction lock. Physical profile admission and electrical
presence must be checked in addition to logical leases. No app arena, ordinary
heap, instruction placement or existing memory-pointer semantics change now.
The resident coordinator, internal buffered-bank core and private serial/PIO
driver now have host coverage, including actual HALs with fake peripherals and
a source-interpreted timing/FIFO proof. Driver/bank lifecycle is now connected
to the foreground start/restore path, including initialization rollback and
retained ownership on cleanup failure. Public buffered API, emulator provider,
runtime profile admission and physical shared-bus proof remain
pending; no app can use mainboard PSRAM yet. See proofs referenced by the plan.

File exchange follows a similarly narrow ownership boundary. The first picker
level presents the public SD-card `/shared` directory and every saved SMB2/SMB3
profile. An app may export a completed private SD file to one selected location,
or ask PicoOS to import one user-selected file into an app-private SD folder.
PicoOS confines navigation beneath the selected root and owns credentials,
connections, transfer buffers, cancellation, and error recovery. Only the
selected SMB profile is connected for the operation; the profiles are not
simultaneously mounted. Apps never receive SD roots, SMB paths, or handles. An
imported file becomes an ordinary local private file only after a complete
temporary-file copy and atomic publish. `/shared` is for user/app exchange;
structured shared-record backing storage is private OS state at
`/picoos/records`.
The accepted behavior is in `docs/NETWORK_EXPORT.md`. ABI 0.9 defines export;
ABI 0.19 defines the matching import request/status/cancel/release service. The
simulator implements both against confined Shared and simulated-SMB providers.
Every ordinary firmware image contains the pinned FreeRTOS/socket-lwIP/libsmb2
device route. The explicit everyday profile now enables both capabilities after
the2026-11-20 integrated PicoCalc matrix and native-picker acceptance. Bare
bring-up profiles retain their gates. SMB enumeration uses bounded4096-byte
raw replies and one session/path/filter-scoped sorted continuation entry;
see `SMB_DIRECTORY_ENUMERATION.md` for refresh and concurrent-change behavior.

ABI 0.12 adds a separate bounded TCP client-stream service for interactive
equipment diagnostics. It exposes one opaque foreground handle, nonblocking
connect/status, exact byte reads/writes, and deterministic cleanup; it does not
expose W5500 registers or hardware-socket allocation. The Windows simulator
backs the contract with Winsock so the TCP Terminal workflow can be tested
against real host endpoints. Device firmware provides the same service over
configured Wi-Fi. The wired provider remains gated on production W5500 profile
validation. The application behavior and provider selection are recorded in
`docs/TCP_TERMINAL.md`.

SSH Terminal is an application layered over that
OS-owned stream. PicoOS must provide validated Ethernet transport, secure
entropy, normalized input, and cleanup, but it does not permanently absorb the
SSH protocol or terminal emulator into resident flash. The app owns SSH library
integration, host-key verification, authentication, PTY/channel behavior, and
presentation. See `docs/SSH_TERMINAL.md`.
Format 0.4 lets larger apps such as SSH Terminal keep the same relocation
contract without carrying an SRAM code alternative.

ABI 0.13 adds an OS-owned semantic document service. Applications submit page
geometry and UTF-8 text while PicoOS streams the selected backend; the initial
backend writes PDF 1.4 to the app's private SD scope without retaining a full
page in RAM. ABI 0.14 appends the corresponding asynchronous print-job service.
ABI 0.15 standardizes the resident keyboard policy without adding a second
application input mode: deterministic repeat serves ordinary UI, while complete
down/up identity lets games update held controls per frame. See
`docs/KEYBOARD.md`. ABI 0.16 separates physical Backspace from Escape:
Backspace is editing-only and cannot navigate, cancel, close, or exit.
ABI 0.17 adds package-scoped immutable resource reads without exposing SD paths.
ABI 0.18 appends typed I2C and SPI limit discovery and synchronous transactions
to the logical accessory broker. Chip select, bus pins, controllers, and
recovery remain resident concerns; firmware advertises no physical bus yet.
ABI 0.19 appends OS-owned file import from Shared or SMB into app-private SD
storage without mounting or exposing the selected provider.
ABI 0.20 appends bounded OS-owned secure random bytes. The RP2350 provider owns
the hardware TRNG and fails closed after startup or continuous health failure;
the host provider uses Windows system randomness. Applications receive no raw
entropy peripheral and must not invent a predictable fallback.
Provisional ABI 0.21 appends buffered memory for the
mainboard serial bank: an opaque allocation and bounded copies, with no CPU
pointer or expansion of application SRAM. The public adapter shares the tested
resident ownership/lifecycle core. The host provides a logical 8 MiB bank;
ordinary firmware leaves the capability off, while a separate restricted
PSRAM image requires explicit operator admission after cold power and J703
isolation. See `PSRAM_TEST.md`; physical acceptance and aligned W5500 sharing
remain open. The host virtual accessory model does not prove physical sharing.

Bluetooth Classic and Bluetooth LE are planned as one resident, OS-owned radio
service over the Pico SDK-pinned BTstack/CYW43 integration. PicoOS owns pairing,
bonds, privacy-address resolution, profile engines, Wi-Fi coexistence, and
lifecycle cleanup. Applications receive only bounded profile-level HID, GATT,
or RFCOMM services with opaque peer/session handles; raw HCI/L2CAP and BTstack
objects never cross the ABI. The exact staged contract, explicit bond-storage
region, resident-size policy, and hardware gates are in `BLUETOOTH.md`. The ordinary build keeps Bluetooth admission gated; the optional candidate
exposes the generic peripheral capability.

The generic BLE peripheral is implemented in an opt-in shell candidate and
simulator. The app supplies UUIDs and properties; the shared bounded model
preserves copied writes, notification backpressure and app-exit cleanup.
Public HID output/target binding and ordinary Bluetooth admission remain
separate gates. See `APP_DEFINED_BLUETOOTH.md`.
Printer discovery, profiles, transport, staging, and language selection remain
shell-owned. The resident Windows service binds the durable profile manager,
automatic renderer, bounded spooler, and raw-TCP backend. The everyday device
profile now advertises Wi-Fi printing following physical printer and integrated
coexistence checks; bare bring-up profiles remain gated. See `docs/PRINTING.md`.

## Application boundary

Applications are compiled separately from the firmware. They enter through a
C-compatible function and receive a versioned function table. C++ applications
may use ordinary language features internally, but no C++ ABI is exposed across
the shell boundary.

Entry point:

```cpp
extern "C" CalcResult calc_main(const CalcApi* api, const CalcLaunchInfo* launch);
```

The shell retains hardware ownership. Applications use service interfaces for
display, input, files, time, audio, power, and networking. Direct hardware access
is outside the supported application contract. The exact provisional version 0
contract, including append-only function-table growth and major/minor
compatibility, is documented in `APP_ABI.md`. ABI 0.17 appends packaged resources;
ABI 0.16 separates editing
Backspace from Escape navigation; ABI 0.15 standardized repeat and modifier
behavior; ABI 0.14 appends the optional semantic print-job service; ABI 0.13
appended the streamed document service;
ABI 0.12 appended the optional
bounded TCP stream; ABI 0.11 added accessory-I/O and infrared services; ABI 0.10 defines display strings
as UTF-8 and keeps the shared 5×7 glyph collection resident in PicoOS; the exact
inventory and application use are documented in `CHARACTER_SET.md`.

Future physical accessories use the same ownership rule. The ABI 0.11 host
accessory-I/O broker enumerates OS-approved logical endpoints, arbitrates pin
and peripheral resources, validates bounded operations, and restores safe
states on every exit path. Apps never receive raw board pins, registers, PIO,
DMA, or serial-controller ownership. Device-specific services may layer useful
semantics over the broker; infrared is the first implemented virtual client,
not a special case that defines the platform. The simulator implementation,
pending physical backend, and planned optional recoverable keyboard-controller
wake/GPIO extension are documented in `ACCESSORY_IO.md`. The Windows simulator
exposes deterministic virtual I2C and
SPI devices for app development. The W5500 already uses the same OS-owned PIO
SPI transport internally; its higher-level TCP service remains the app-facing
contract for Ethernet rather than exposing W5500 registers.

## Application lifecycle

The shell blocks for one FreeRTOS foreground task using the app's validated
arena stack. Its same-core handoff lets the shell delete the completed task
before reclaiming the arena. Input sampling and network jobs use resident
tasks with bounded ownership. See `RTOS_PLAN.md` for the current split and
physical checks.
Wi-Fi reconnection and queued network-time updates run on a separate resident
maintenance task, independent of foreground launch and serialized network jobs.
It never feeds the watchdog. A radio disconnect invalidates existing TCP and
printer connections; reconnecting the radio does not replay an interrupted job.

1. Discover and validate package metadata.
2. Confirm package and ABI compatibility.
3. Select RAM or flash/XIP placement.
4. Prepare executable and mutable segments.
5. Establish application stack, heap, and launch information.
6. Run initializers and call the entry point.
7. At input/frame yield points, consume resident shortcuts such as F10 and ask
   the app to return through `CALC_ERROR_EXIT_REQUESTED` rather than unwinding
   its native stack asynchronously.
8. Receive a normal result or capture a fault record.
9. Release application resources and restore shell state.
10. Return to the launcher.

The restricted native launcher uses `app::ApplicationSession` after package
validation and before entry. It binds private files to the validated app ID
and attaches immutable resources to that exact package path/seal. A setup
failure blocks entry and unwinds both owners. On return, service cleanup runs
while private files are still available, then file handles close before the
runner clears the app arena. An early runner rejection also unwinds the scope.
The initial physical Resource Check exposed missing service setup in this
launcher; constructing the resident service alone does not activate it for an
app. Host session tests cover ordering, partial failures and repeated cleanup;
physical resource/file acceptance is recorded separately in the storage proof.

The launcher and app runner share an exclusive lease on the reserved app SRAM.
A foreground app holds the lease through standby and cleanup. If cleanup fails,
only the runner may reclaim the arena to finish cleanup. Settings printer
discovery borrows the idle arena for its packet and record buffers, detaches
network callbacks and clears the scratch bytes before returning it.

## Compatibility principle

Application source and the public ABI must not depend on whether executable code
runs from SRAM or XIP flash. The `.capp` container therefore needs explicit
segments and enough relocation or position-independent information for the
loader's supported placements.

## Initial trust model

Applications are trusted native programs. The first version will focus on API
discipline, memory bounds validation during loading, resource cleanup, and useful
fault recovery rather than pretending to provide strong process isolation on a
microcontroller without an MMU.

## Development without hardware

The Windows host simulator loads a compiled application DLL and supplies the
same C ABI semantics as the firmware. Host DLLs are development artifacts, not
device packages: the same application source is separately linked into the
RP2350 `.capp` executable layout. Hardware drivers remain replaceable backends
behind the service tables.
## Controller-maintenance decision — 2026-11-21

The opt-in standard-board controller-update candidate runs maintenance at boot,
before apps, keyboard polling, radio workers or ordinary filesystem clients.
The shell's existing Storage object is reused; a temporary file cursor remains
alive until checked close or an intentional halt. A queued SD `.pcu` is durable
intent across a controller reset that may also remove Pico power. Full validation
precedes entry, checked close/sync/unmount precede reset, and verified installation
precedes archival and application boot/identity confirmation. This design does
not depend on or complete the unfinished live global shutdown barrier. No app
programming ABI is added. Ordinary builds do not consume update requests.
See [controller update candidate](CONTROLLER_UPDATE.md) for ranges, builds,
failure behavior and remaining physical gates.

## Power and pairing candidate boundaries — 2026-11-21

The controller-maintenance candidate now binds a launcher-only shutdown barrier:
no app/settings dialog is active, USB cleanup is checked, and maintenance workers
acknowledge a pause before settings/file/SD teardown. It does not kill tasks or
remount after an uncertain power commit. General foreground shutdown remains a
separate implementation step. Controller STOP/wake has real board code behind
volatile admission and RTC/PMU readiness; ordinary firmware keeps it disabled.
See [shutdown service](SHUTDOWN_SERVICE.md).

Bluetooth new-host pairing is a separate bounded ownership mode from HID output.
Only a registered HID ATT profile can make the Calc discoverable for first pair;
after secure bonding the host can discover and subscribe to HID for up to one minute. Keyboard can take over that link only after the user selects its saved identity. The transport checks the current encryption before allowing input reports.


### Standard-board network updates

The resident Settings service implements release lookup, authenticated HTTPS, OS and controller staging, and installation confirmation. It uses the exclusive foreground RAM lease for its bounded TLS allocator and worker stack. Transfer files live in `/picoos/updates/`. The firmware dispatches this service directly, including on an SD card with no apps installed. The OS checks the selected signed package again when the user confirms installation. A separate 64 KiB first-stage reservation authenticates the OS release, programs the resident image, installs any explicitly bundled coordinated packages and commits the signed flash receipt. The firmware trust key changes through USB provisioning. See [Recovery and Update](RECOVERY_AND_UPDATE.md).
