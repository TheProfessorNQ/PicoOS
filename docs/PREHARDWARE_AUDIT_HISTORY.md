> Historical snapshot archived 2026-11-20. Earlier pending/current statements may be superseded; use [PREHARDWARE_AUDIT.md](PREHARDWARE_AUDIT.md) for the current state.

# Pre-hardware implementation audit — 2026-11-16

**2026-11-20 DHCP follow-up:** corrected lease timing from request transmission
rather than delayed ACK arrival. Actual resident backend lifecycle host tests
now cover TCP/UDP preservation on unchanged renewal, DNS changes, address
changes, expiry/NAK, link loss/reacquisition and app cleanup. Four focused suites
and standard build gates pass. Installed everydayFF0AB3EA boots cleanly and
passes CLOCK, with app flash unchanged. This does not close physical router
DHCP acceptance. See [evidence](../proofs/DHCP_LIFECYCLE_2026-11-20.md).

**2026-11-20 SMB/printing enabled:** bounded raw enumeration plus sequential
continuation pass focused host tests and the complete physical combined matrix
with independent server verification. EverydayF959C76A is installed/promoted,
enabling both Wi-Fi services alongside Ethernet; native picker export/import
and captured reference printing pass. App flash is unchanged. The initial
panic/paging blockers are closed for this server; unrelated acceptance remains.
User authorizes enlarging total OS allocation beyond 1.25 MiB as needed.
See [current evidence](../proofs/SMB_BOUNDED_2026-11-20.md); older panic/flash-budget
entries below are historical, not the current implementation/authorization.

**2026-11-19 BOOTP/USB keyboard update:** app-facing Ethernet UDP and USB HID
keyboard services plus BOOTP Assign and USB Keyboard apps are implemented,
host-tested and standard-board cross-built under ABI0.22. Windows HID/CDC/reset
enumeration and USB package transfers pass on the Calc. Remaining feature
acceptance is actual selected-target BOOTP assignment and prepared-editor
physical keyboard/release testing, not missing service/app implementation.
See [feature checklist](BOOTP_AND_USB_KEYBOARD.md). No new runtime dependency.

**2026-11-19 address-settings update:** DHCP/static editors are implemented in
Settings: Wi-Fi options belong to each of eight saved networks; Ethernet has
its own persistent configuration. W5500 DHCP includes acquisition, renewal,
rebinding and expiry, with focused host packet/UDP tests. Standard firmware and
emulator builds pass; actual saved Wi-Fi DHCP reconnection and both editors
are verified. Wi-Fi static local connectivity/persistence and restoring DHCP now pass;
physical Ethernet DHCP-server, second-network and static DNS/routing checks remain
pending. This supersedes older statements below that DHCP is unimplemented.
See [Network addressing](NETWORK_ADDRESSING.md). Other release gates are unchanged.


**2026-11-19 everyday handoff:** the explicit `scripts/everyday-firmware.ps1`
profile now enables W5500 and saved Wi-Fi together. It selects linked Ethernet
or Wi-Fi once per app launch, retaining that provider until exit. Static shop
IP is 192.168.2.237; shared PSRAM remains deferred. Installed/readback
and startup checks pass, Wi-Fi SSH app admission is observed; the user's prior
wired SSH/CEC success is accepted without repetition. This supersedes older
statements below that all ordinary wired activation remains locked, but does
not close unrelated release gates. See [Everyday firmware](EVERYDAY_FIRMWARE.md).

2026-11-19 resident wired route: restricted actual-shell `wired` validation is
implemented and cross-built, retaining exact app admission and disabling Wi-Fi
and PSRAM access. Its GP28 startup reset and lifecycle have host coverage.
User confirms successful shop-LAN SSH and CEC TV power-on through the Raspberry
Pi: wired SSH human acceptance passes for this image. Ordinary wired admission,
DHCP, recovery/soak and shared-PSRAM acceptance remain separate.
See `W5500_RESIDENT_TEST.md`.

2026-11-19 W5500 TCP follow-up: the isolated actual-PicoCalc proof now passes
two consecutive 65,537-byte independently verified exchanges through the aligned
PIO HAL. The diagnostic's source-port reuse was corrected; slow reset/link
settling and prior link-down remain recorded. Load voltage and integrated
resident PSRAM/W5500 acceptance are still open; ordinary admission is unchanged.
See `../proofs/W5500_PICOCALC_TCP_2026-11-19.md`.

2026-11-19 accessory follow-up: the aligned W5500 transport now has a reproducible
PicoCalc USB-only probe and passes actual J703 chip identification, repeated
reads, register roundtrip and GP28 reset at 100 kHz and about 987 kHz. This
isolates W5500 with PSRAM deselected and Ethernet unplugged. The later TCP
checkpoint above extends it; load voltage, resident coexistence and ordinary
activation are still pending; see
`../proofs/w5500-picocalc/README.md`.

2026-11-19 combined-service follow-up: an actual SMB enumeration panic now
blocks combined acceptance. Eight transfer cases through 2 MiB passed hashes,
but listing the populated 86-entry test folder crashed. `smb2_opendir_async`
caches every entry before our bounded page selection; replace that unbounded
layer and test memory failures/large directories. The precise panic cause is
not captured. Printing to a PC, transport failure/recovery, Shared and Wi-Fi
recovery pass independently. Full current-app combined image also exceeds the
engineering flash budget by 2244 B; only a smaller diagnostic table was tested.
No ordinary feature unlock. See ../proofs/COMBINED_SERVICES_2026-11-19.md.

**The project is not feature-complete.** Testing the basic PicoOS shell with the
factory keyboard firmware is the next useful hardware step. That statement
does not mean the replacement keyboard firmware, Bluetooth or accessories are
implemented and merely waiting for a test.

This inventory separates missing software from untested software. It supersedes
broad earlier statements that everything possible without hardware was finished.
It does not promise that testing will uncover no defects.

2026-11-19 Wi-Fi setup: resident eight-profile editor, preferred startup network,
automatic fallback, connect, enable/off and confirmed forget are implemented.
Host140/140 plus actual Calc profile persistence, dummy-network fallback and
off/on pass; work credentials retained. Add scans strongest16 unique nearby
SSIDs, pre-fills the editor and offers Save + connect; Hidden/name is retained.
Actual scan, saved-network reuse/reconnect and early scan exit pass. Seven
affected host suites pass after extension. User accepted masked-editor redraw
and the physical scan/selection UI; a successful second-location join remains pending. See
WIFI_SETUP.md and ../proofs/WIFI_PROFILES_2026-11-19.md; this is implementation
and bounded hardware evidence, not general firmware readiness.

2026-11-17 inventory correction: mainboard U301 serial PSRAM shares the J703
signals. Earlier accessory ownership omitted it. `MAINBOARD_PSRAM_PLAN.md`
records the required deselection/physical-profile/arbiter work, a new buffered
memory service, exclusive-use fallback and revised shared-SPI candidate. This
is newly identified implementation work, not a completed driver awaiting tests.
The later same-day foundation adds the coordinator, explicit GP20 deselection,
guarded legacy HALs and an internal buffered bank; it does not finish the chip
driver, physical-profile UI or app service/lifecycle integration at that date.
2026-11-18 adds the dormant serial/PIO driver with source-interpreted timing
and actual-HAL fake-peripheral tests. The later lifecycle checkpoint binds
driver/bank to foreground start/cleanup. Public API, emulator and profile
admission still need software work; this is not hardware-only waiting.

## Current implementation and test route

2026-11-19 launcher organization: everyday app folders are optional; existing
ID-based data/pin ownership supports moving packages to /apps without a core
change. Restricted storage4503143D/F95ED650 additionally admits those exact root
locations. PDF Maker is a diagnostic fixture, not a required PDF service app.
No on-device Move UI was added. See LAUNCHER_LAYOUT.md. Release gates unchanged.

2026-11-19 TCP0.2.2 fixes a demonstrated packet-dependent transcript rendering
bug; no transport change. Host split/chunk regressions and actual Calc controlled
Wi-Fi response/EOF/reconnect pass. Restricted remote5FA2A012/nonremoteE660EB78,
same resident budgets. User-reported intermittent delayed M0 reply remains open;
original wait/status detail pending. See ../proofs/TCP_DELAY_2026-11-19.md.

2026-11-19 SD startup recovery implemented: three startup attempts, five-second
idle-only retries before first admission, restoration of dependent services,
no-SD catalog isolation and bounded first-catalog rescans. Host139/139 passes.
Actual Calc forced five failed probes then recovered settings/apps/USB/files/
resources and Wi-Fi TCP M0 without restart. Non-injected remote529F8519 and
nonremote2E1D68F6 built; ordinary295FC6DB passes gates. User passed normal-image
cold USB startup, batteries out/mainboard first, with folders and arrows working
before Pico USB reconnection. Startup-recovery checkpoint accepted; original
electrical cause not established. Other feature gates remain open.
See SD_STARTUP_RECOVERY.md and ../proofs/SD_STARTUP_RECOVERY_2026-11-19.md.

2026-11-19 Thermal human-test correction:0.4.0 fixes draft loss on focus change,
uses measured rather than nominal length for correction, and displays deviation
from nominal. Host model/UI/native gates pass. Installed restricted storage
remote11A292EC, matching nonremote77AB47B6; unchanged resident budgets, clean
startup and preserved user settings/app flash. User passed physical nominal
preservation, numerical results/deviation and redraw recheck. See
../proofs/THERMAL_CORRECTION_2026-11-19.md. Grind Quick Points human check passed.

2026-11-19 follow-up: Grinding Tracker 0.6.0 corrects theoretical corner
generation/average default projection and adds separate actual Quick Points
with corner or edge-midpoint insets. Host model/UI, native package/stack and
recorded actual-Calc workflows pass; existing user block data preserved.
Installed restricted storage remote14E4C7BD, same resident memory budgets.
See ../proofs/GRIND_QUICK_2026-11-19.md; physical redraw review remains separate.

2026-11-19 app migration, latest: Thermal Adjust 0.3.0, Gage Worksheet 0.3.0 and
Grinding Tracker 0.5.0 use retained forms and partial row/cell/status/map updates.
Host model/UI tests, all 138 host suites and standard native stack/package gates
pass. All three are exact-admitted on restricted storage remote E65BCB7F and
pass the recorded actual-Calc local UI workflows. Temporary Gage/Grinding records
were deleted and empty collections reloaded; Thermal settings remained identical.
Physical flicker acceptance remains pending, as does live Gage export-progress
acceptance on a matching network-enabled route. No ordinary release gate is closed.
Universal Remote is excluded by the user's instruction, not declared complete.

2026-11-19 morning: remote file-exchange870F33A7 is implemented, built within
unchanged budgets and tested on Calc. Its named USB mask now admits file/clock/
Wi-Fi diagnostics while keeping printing/accessories locked. Picker-driven
SD/SMB paths, large import, F10 cleanup/reuse and Wi-Fi/NTP recovery pass.
Storage-remote7516449A remains preserved. Reported black/frozen screen around
the firmware transition remains an unresolved observation; subsequent device
diagnostics show no fault/safe mode. See the morning proof section.

2026-11-19 follow-up supersedes the unresolved SSH-stress status below: the
fixture's packet sizing and libssh2 nonblocking keepalive retry/ownership are
corrected with locked patch provenance. Host stress and actual Calc Wi-Fi SSH
login/reconnect/exit pass. Large transient app installation now services the
watchdog only after completed work; its previous reset is fixed and regression
tested. Character Map0.3.0 and shared SymbolGrid now draw changed cells/text,
with actual Calc and pixel-oracle evidence. Remote capture decoder malformed
frames and actual PUI/PFT exclusion pass. Current remote image7516449A,
host135/135; see `../proofs/UNATTENDED_2026-11-19.md`. Production screenshot
retention and a Windows capture utility are planned, not enabled/released.
The unattended queue identifies remaining software/feature-build work separately
from human gates; this update does not close the controller backlog below.

2026-11-18 remote UI follow-up: test-only LCD RAMRD screenshot streaming and
normalized key taps are implemented, cross-built and installed on standard Calc
as restricted storage7E318550. Actual captures verify Slider layouts/limits and
native TCP Wi-Fi M0/twelve-value exchange with the authorized emulator. Both
apps exit normally; ordinary firmware excludes the hooks. This removes manual
layout/state checks, not physical flicker/input/power/accessory acceptance.
Extended SSH stress has newly reproduced rekey/bulk-transfer stalls; baseline
passes but the stress failure is unresolved. See
`../proofs/REMOTE_UI_2026-11-18.md` and `REMOTE_UI_TEST.md`.

2026-11-18 slider/deployment follow-up: Controls Demo0.4.0 includes the new
allocation-free Slider with configurable integer range/step, tick count and
Left/Right/None readout. Pixel-oracle and damage/overlay checks pass; focused
host suite5/5, native stack/package gates and portable module builds pass.
SSH0.3.1, TCP0.2.1 and Controls0.4.0 were uploaded and hash-verified on COM11.
Restricted storageC581FFDF admits these exact packages; verified flash/readback
preserved every byte beyond0x120000, including Calculator's Slot2 pin. Startup
reports display/keyboard/radio/SD ready, fault0/no safe mode. Slider visual and
integrated Calc terminal network/memory acceptance remain pending. This does
not enable Bluetooth/accessories or establish general firmware readiness.
See `../proofs/SLIDER_TERMINALS_2026-11-18.md`.

2026-11-18 terminal redraw follow-up: SSH0.3.1 and TCP0.2.1 implement current
control damage, local status/password/terminal painting and stable chrome.
Host pixel regressions, actual SSH auth/vault/rekey fixture, standard native
budgets and Windows builds pass. Actual Windows TCP app reaches the user's
Keyence emulator and reads twelve M0 values. Matching emulator assets are
updated; current connected storage image remains unchanged. Integrated Calc
SSH/TCP admission, LCD acceptance and physical memory/network measurements are
still pending, not established by the host evidence. See
`../proofs/TERMINAL_REDRAWS_2026-11-18.md`.

2026-11-18 evening: fixed the one-shot keyboard startup failure path; bounded
probe/worker retries and non-consuming probing are implemented. Three injected
failures recover to a live worker on the standard Calc without human input.
Ordinary storage134DA325 is restored; physical keypress/USB-footer visual checks
remain for the user. Host132/132 pass, including414 torn pin/journal mutation and
102 interrupted actual-Loader compaction recovery cases. Named FILES/RESOURCES/
LOADER diagnostics now work in the restricted storage image, retaining exact
seals and fixed paths; ordinary firmware remains locked. Thirty-three hardware
returns pass with steady heap. USB client interruption and cleanup checks pass.
Controlled physical flash power-loss acceptance remains separate. Full evidence:
`../proofs/UNATTENDED_HARDWARE_2026-11-18.md`.

2026-11-18 managed-flash correction: large pin installation lacked the completed-
work watchdog servicing already used by defragmentation. The real Loader pin
path now carries progress through validation, relocation, hashing and writes;
maintenance erases are bounded to64 KiB. Four-unit host install/reuse/failure
tests pass. On standard Pico2W with factory keyboard and storage043B9A88,
Calculator pin completes in12544ms without restarting (PIN INSTALLED;
shell minimum free stack2800 bytes). Large pinned execution, same-version reuse,
and persistence/execution after controlled restart now pass physically and in
USB logs. Four-unit removal and fallback XIP launch also pass. Four-unit
overlapping relocation0x101d0000->0x101c0000 and subsequent PINNED-XIP
arithmetic/F10 return also pass; logical Slot2 is preserved. Changed-package
edge placement
and interrupted-write acceptance remain separate. The later evening startup
correction and injected-failure proof are recorded above.

Changed-package pin refresh now has a reproducible storage-kit test route:
Pin Update Check 0.1.0/0.2.0 share an identity but change executable bytes and
grow from one unit to two. Only one version is staged on SD; the update remains
optional, with both exact seals/placements admitted. Actual Loader host checks
cover stale-pin avoidance, explicit growth, relocated revision data and intact
neighboring pins. Physical stale-pin avoidance, growth/refresh, updated pinned
execution and intact neighboring Calculator now pass on storage822D3945.
The test exposed a tight transient-install stack margin (1304 bytes spare).
Installation and final journal/payload verification now run in separate
non-inline frames, with explicit stack gates. Host checks and both standard
ordinary/storage builds pass. Corrected storage D93FA1A3 physically installs
Loader Check into the transient cache (XIP/cache0), returns status0/app0 and
reports4536 bytes minimum free shell stack with unchanged24024-byte heap.
User confirms normal return; fixture differs from the initial margin observation.

The remaining last-unit placement gate has a concrete optional storage-kit route
(A897DCDC): 31-unit filler plus one-unit final-page executable, preserving the
four-unit Calculator pin. Exact fixtures pass real Loader host checks including
full persistent-area rejection with no mutation. Device startup is verified;
physical pin placement/readback and final-page execution now pass. The Edge
fixture runs at0x103ffff1 and returns status0/app0, reading marker77 from the final
word; Calculator bytes remain intact. Full-area rejection now passes without
restart, followed by successful Edge/Calculator pinned returns and user-confirmed
arithmetic/F10. Disposable pins/packages are removed after verified backups.
Cleanup exposed a pin-name lookup limited to the current visual page. The
compact whole-tree resolver is implemented with host regressions; corrected
firmware23C937CF passes the physical cross-folder label check from root and
Diagnostics, with empty disposable slots and no flicker/restart. Pin layout and
code remain unchanged by that display fix.
See FEATURE_VALIDATION.md. No uncontrolled power-loss test is bundled here.

First actual Calc test on 2026-11-16 found an LCD transaction timing defect.
A required CS high pause now restores correct RGB readback and visible test
text/colors. Corrected Stage 1 executes on COM11 and reports keyboard/radio/SD
ready; the full acceptance procedure remains in progress. See `LCD_DIAGNOSTIC.md`.

| Area | Implemented evidence | Remaining work and appropriate next test |
|---|---|---|
| Basic launcher, LCD, stock keyboard, SD, battery, backlight and watchdog | Real RP2350 drivers in `firmware/src/hal`, resident shell and Stage 1 UF2 | Stage 1 on the Calc. No missing implementation prerequisite was found for this first test. |
| Native SRAM/XIP launch, F10, faults and recovery | Real loader/runner/trampoline; exact-package Stage 2 and recovery modes | Stage 2 and deliberate recovery tests. Production native invocation remains locked. |
| Persistent pin/unpin/refresh/defrag | Real journal, allocator and launcher actions | Restricted `storage` build now enables testing without editing production constants. Small fixtures do not replace edge, multi-unit and interrupted-write coverage. |
| Controls, scoped files, immutable resources | Shared implementations, host tests and native conformance packages | Restricted feature builds now admit their exact Controls, Files and Resource Check packages. Check physical input, storage and cleanup. |
| Wi-Fi, NTP, TCP and app-owned SSH | Real Wi-Fi/TCP/entropy path; authenticated loose-Pico SSH proof and native terminal app | Integrated runtime, long sessions, keyboard and failure acceptance. Broader app launch needs an expanded exact allowlist or later production enablement after core gates; it is not enabled by the basic Stage 2 image. |
| PDF creation and printing | Actual SD document backend, scanner, profiles, spooler, worker and Wi-Fi port 9100 route | Restricted `printing` build now enables this integrated route. Run the physical matrix in `PRINTING.md`; the earlier loose-board print was not this full service. |
| Shared/SMB import and export | Actual libsmb2/FreeRTOS runtime, providers, catalog, Settings, pickers, transfer engine and lifecycle | Restricted `file-exchange` build now enables the route. Run `NETWORK_EXPORT.md` with disposable data. `combined` subsequently tests coexistence with printing. |
| FreeRTOS, worker, display batching and input sampling | Actual tasks, queues, volume locking and resource reports | Real stack/heap low-water, latency, cancellation and simultaneous-I/O tests. Linker headroom is not runtime headroom. |
| Replacement STM32 firmware | Portable codec/model/server/client, restricted diagnostic scaffold and actual backlight adapter | **Substantial software still missing.** See the full list below. No integrated custom image exists. Factory recovery is the next hardware step for this separate project. |
| Generic Bluetooth | Actual discovery/pairing manager, bond/alias code, host model, HID engine and separate BLE lab | **Software remains:** production HID admission/reconnect/lifecycle integration, app ABI and simulator service; Classic profiles, HID host, gamepad, GATT client and RFCOMM. Pairing/HID labs can be tested independently. No production app Bluetooth service exists. |
| Generic I2C/SPI and W5500 | Broker contract, simulator endpoints, real dormant I2C/PIO-SPI HALs and W5500 TCP driver; loose RP2040 W5500 proof | U301 deselection/coordinator are implemented; finish accessory profile admission and device integration; review revised SCK21/MOSI2/MISO3/CS5/reset28 wiring. Verify connector/module/rail, integrate approved endpoints and test J703/SD/PSRAM coexistence. Old loose-board hardware SPI is not this route. |
| Mainboard 8 MiB serial PSRAM | Resident coordinator/GP20 safety, guarded HALs, buffered-bank core, private serial/PIO driver and foreground lifecycle; host integrity/concurrency/timing/FIFO/failure/cleanup tests | Public ABI 0.21/SDK, emulator provider, conformance package and restricted isolated admission are implemented (host/native/firmware verified). Private aligned-W5500 HAL/handoff has host coverage; backend/runtime integration and physical acceptance remain pending. Host simulations are not a physical test. Optional feature; no ordinary pointer/heap/execution claim. |
| IR transmitter | Host encoder/service and Universal Remote app foundation | **Software remains:** physical fail-dark waveform backend, approved endpoint wiring, reviewed code database/content route. Requires the actual accessory design and physical range/current proof; not testing-only. |
| RS-232 accessory | Recorded SC16IS750/760 + MAX3243 direction | Future hardware/driver/service project, not implemented and not a prerequisite for base Calc testing. |

## Replacement STM32: exhaustive known integration backlog

The portable state machines do not substitute for these board adapters:

1. **Factory recovery tooling and evidence.** A pinned upstream baseline builds,
   but neither `STM32_Programmer_CLI` nor `stm32flash` was found on PATH, and
   CubeProgrammer was absent from its two checked standard installation paths.
   Select/install and record a suitable tool before controller first contact.
   Then identify the actual board, read the factory image twice, preserve copies
   and prove restoration as specified in `STM32_RECOVERY.md`.
2. **Keyboard matrix.** Implement actual row/column scanning, stable physical-ID
   mapping, scan/debounce scheduling, ghosting/rollover policy and diagnosis.
   The current model receives supplied key samples, not real matrix pins.
3. **Slave I2C endpoint.** Connect the bounded protocol endpoint to STM32 Wire/
   interrupts with request/response buffering, coherent handoff and bus-error
   recovery. The diagnostic sketch currently supplies requests in software.
4. **PMU and button/safety handling.** Integrate the pinned XPowers path without
   weakening factory charging, battery and forced/safety shutdown behavior;
   sample truthful telemetry and process PC9 interrupts. Stock source compiling
   separately is not integration with the PicoOS controller model.
5. **RTC/backup domain and timebase.** Implement LSE startup/failure, real RTC
   read/set/invalidate, retained validity/reset nonce and reset/wrap handling.
   The existing RTC is a behavioral model. No retention claim is proven.
6. **Headphone input.** Bind the existing debounce model to the actual pin and
   verify polarity/boot-inserted behavior.
7. **Power/Stop/wake.** Bind `PICO_EN`, qualified rail sequencing, PC9 wake,
   Stop entry/exit and clock restoration. Preserve independent forced and PMU
   safety true-off. Physical rail/current measurements determine which proposed
   sleep actions are acceptable; they cannot be guessed in software.
8. **Backlight integration.** The PA8/PC8 driver now exists and cross-links, but
   it must be connected to the full board context, with exclusive TIM1/TIM3
   ownership and real current/flicker/off/wake acceptance.
9. **RP2350 integration.** The private exchange/client exists but is dormant.
   Add controller identity/version selection, sequenced-key recovery and mapping
   into the shared input policy, RTC/telemetry consumption and coordinated
   app/storage/network shutdown before protected power commit. The running shell
   still uses the stock key/backlight/battery register protocol.
10. **Combined image and diagnostics.** Integrate the above under a bounded
    main loop, watchdog/reset diagnostics and explicit capability discovery;
    prove whole-image flash/RAM/stack budgets, then package build identity,
    backup/restore instructions and exact hashes. Separate proof sizes cannot
    be added together to claim the combined image fits.
11. **Optional GPIO.** Only after physical inventory, implement reviewed spare
    channels and broker mapping. An empty allowlist is correct until then;
    model support does not mean spare pins have been found or enabled.

Offline design, implementation and compile checks remain possible for several
of these items. They are **not prerequisites for testing the stock-controller
PicoOS shell**, and they are not being relabeled as hardware-only work. The
project's controller sequence calls for proven factory recovery before enabling
or building the integrated custom device image. Isolated disabled adapter
proofs remain permitted.

## Changes made in this audit

- Added explicit restricted build modes for storage, printing, file exchange
  and combined network acceptance, with current exact-package allowlists.
- Storage validation allows the exact hybrid fixtures both in SRAM and after
  pinning, and USB logs distinguish `PINNED-XIP` from transient XIP.
- Added `FEATURE_VALIDATION.md` with enablement, prerequisites, evidence and
  cleanup requirements. No feature was enabled in the ordinary firmware.
- Rebuilt the host suite, all app packages, ordinary standard firmware,
  upstream controller baseline, controller proofs, SD bundle and emulator.
- Added a repository rule requiring readiness statements to name their test
  stage and identify missing implementation separately from physical tests.

The dated tracker entry records final verification and artifact measurements.
No board was flashed, no printer job sent, and no credentials or network targets
were changed during this audit.

## Build evidence

All four restricted feature modes cross-built and passed the existing stack,
48 KiB initial allocation-headroom and resident-flash checks:

| Standard Pico 2 W image | BIN bytes | Initial libc headroom |
|---|---:|---:|
| Ordinary Stage 1 | 996,688 | 59,852 |
| Stage 2 | 1,006,200 | 59,852 |
| Recovery validation | 1,006,408 | 59,852 |
| Storage validation | 1,006,648 | 59,852 |
| Printing validation | 1,008,680 | 59,848 |
| File-exchange validation | 1,006,624 | 59,852 |
| Combined validation | 1,008,784 | 59,848 |

The full ordinary verification passed 97 host tests and rebuilt all 22 native
packages and the emulator. Direct configuration tests rejected missing
allowlists, unknown CMake modes, mixed recovery/feature requests and the deferred
Plus target. The production CMake cache retains `none` and no fixture header.

Controller proofs also rebuilt: untouched baseline 40,660 BIN bytes, portable
logic 18,008, restricted diagnostic 15,476 and backlight adapter 15,168. These
are separate images/proofs, not a combined keyboard firmware. No newly verified
physical gate is implied by any of these numbers.
