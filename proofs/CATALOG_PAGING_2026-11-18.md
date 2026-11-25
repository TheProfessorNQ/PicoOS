# Resident catalog paging — 2026-11-18

Fixes the physical failure where Memory Check was uploaded correctly but was
the thirteenth package in a twelve-entry directory buffer. See
`docs/LAUNCHER_CATALOG.md` for algorithm and remaining safety bounds.

## Implemented behavior

- Sorted cursor pages hold six grid/eight list entries. The navigation model
  stores the whole count independently from its loaded row mappings. Unloaded
  selections map to none, never a stale app/folder.
- Case-insensitive ASCII name ordering, path tie-breaks, full-directory search,
  next/previous pages, selection preservation across view changes and parent
  return. Favorites/Recents retain their eight saved IDs and global identity audit.
- Invalid packages remain visible and do not hide later packages. I/O/path/scan
  ceiling failures are explicit and prevent native launches. Root Settings
  remains reachable without SD. Failed child scans can still navigate back.
- Restricted automated fixtures resolve their exact path independently from
  the displayed page; identity audit and executable seal checks still apply.
- Adjacent pages redraw row/tile footprints and erase only empty trailing slots;
  grid/list layout changes clear the listing region, not the header. Within-page
  movement still redraws only old/new selection footprints. No framebuffer added.
- Catalog and audit progress feed the existing watchdog. No dependency, public
  app ABI, package format or managed-flash layout changes.

## Verification

All130 host tests PASS137.01s (`build/catalog-paging-host.log`). Tests exercise
54 mixed entries, >12 apps and folders, corrupt files, duplicate display names,
both page sizes/directions, aliasing cursor input, short last pages, full-folder
search, row/summary mapping, missing and mid-read-error directories, scan ceiling
and watchdog progress. Virtual navigation tests cover unloaded-window safety,
cross-page movement and transition back to saved views.

Final no-SD Settings case passed after the broad run using the rebuilt actual
catalog test (`build/catalog-paging-host-final-build.log`; executable reports
Saved catalog tests passed). Only the affected catalog test was repeated.

Both final standard Pico2W Release and restricted PSRAM builds pass stack,
flash-safety and memory-budget gates. No Plus build performed.

| Image | BIN bytes | libc headroom | Shell stack | SHA256 |
|---|---:|---:|---:|---|
| Standard | 1,039,480 | 52,500 | 1064/2048 | CF43111CACD1B876B0D7CC8E535BE693F326A47D2297C0E85DAE7CE2A12EE4D3 |
| Restricted PSRAM | 1,068,736 | 52,432 | 1248/2048 | E429033A2B0A8CD07F88233F34648A67A2014221FE38A5DFD0CBE5EB676284CE |

Logs: `build/catalog-paging-final-standard.log`, `build/catalog-paging-final-kit.log`.
New enforced Arm frames: scan_page3216/4096, load_page184/256; recursive audit
remains656/768. Reducing app/folder summary buffers from12 to8 each more than
pays for page keys/model state: libc headroom improves2736 bytes on both images.
The app arena remains unchanged; runtime high-water/visual checks follow below.

## Hardware deployment

Calc COM11/chipidD386A372154FB6FE, batteries out and both USB cables connected.
PFT1 listing confirmed launcher maintenance responsiveness before the update.
Uploaded and remotely verified matching ABI0.21 C ABI Check at its former path:
2188 bytes, SHA256 `6a10f6fac8661d7dd35db8f7086a5690d7986ad97fb9d67724ee9e57e411d885`.
This restores the directory to13 apps. The original ABI0.20 copy remains in
the pre-test local backup. C ABI Check is discoverable but not launch-authorized
by this exact-fixture restricted image.

Restricted E429033A loaded and verified (`build/catalog-paging-flash.log`).
Fresh startup reports display/keyboard/radio/SD ready, no fault/safe mode,
PSRAM profile unknown. Visual paging check pending; capture
`build/catalog-paging-visual.log`. No accessory or PSRAM test was automatically
activated by the catalog update. Original demo/restore and flash backup preserved.

Published restricted PSRAM outputs now match the installed E429033A firmware.
ZIP SHA256 `AC2751FD7A4433B7D8C78D4B47C1771AA9A7AB8538F2B6273FF577FC22A77AB5`;
all 21 archived manifest entries verified, including the new launcher catalog
guide. No production/shared accessory activation. Passive startup telemetry:
shell minimum free 7992 bytes, heap free/minimum 24024, keyboard minimum 2736,
maintenance minimum 2792. These are startup margins, not completed paging-load
measurements.

## Physical visual checks

User confirmed the list navigation check: `time` reachable on page 2/2,
Memory Check present, and repeated movement across the page boundary preserves
correct rows/selection and a steady header. This is physical acceptance of
list paging on the 13-package Diagnostics directory.

User then confirmed searching `memory` shows Memory Check, Tab details identify
the correct app, Backspace clears the search, F2 switches views, and launching
Memory Check shows ISOLATED TEST PROFILE REQUIRED before Escape returns to the
launcher, with no reported wrong selection, missing entry or flicker. The short
passive capture contains idle resource telemetry only; this result is human
visual evidence, not a recorded app-execution trace. Saved-view integration
remains pending. These checks do not establish physical folder-overflow or
scan-error acceptance.

The subsequent Favorites/Recent check found two issues: user added Memory Check
to Favorites and could open the correct profile-required screen, but F4 cleared
the whole screen and the app was absent from Recent. Source inspection found
the resident history-recording method had no callers in the device launch path;
this was not caused by Memory Check's denied PSRAM profile.

Corrections in progress: F4 paints only the star in All/Recent, or repaints the
changed Favorites list without clearing the header. The restricted/demo launch
path now returns a typed message/returned result and records history after a
normal runner return with successful shell restoration, regardless of the app's
business result. Rejected/blocked launches and automated USB tests remain out
of history. Recent view mappings refresh after a launch changes ordering.
Firmware builds and physical retest pending. Existing catalog/model/settings
host tests passed (3/3, build/catalog-favorites-host.log); these do not exercise
the device drawing/launch integration itself.

Both corrected firmware builds pass their stack, flash-safety and memory gates:
standard BIN 1,039,736 / libc headroom 52,500 / shell frame 1064;
restricted BIN 1,069,696 / libc headroom 52,432 / shell frame 1248.
Standard UF2 SHA256 FC07F5631D89A94E16CFC84355A394CA027CD2A014AB39D1D066195D23E98793.
Restricted UF2 SHA256 76BA2C995FB149C68393C25B770DBD75D09D6F59A46290C39E82FFDAB7323710.
Logs: build/catalog-favorites-standard.log and build/catalog-favorites-kit.log.
Compared with the first paging image, flash increases by 256 bytes standard /
960 bytes restricted; resident RAM headroom and enforced stack frames unchanged.

Corrected restricted 76BA2C99 firmware loaded and flash-verified successfully
(build/catalog-favorites-flash.log). Fresh startup reports display, keyboard,
radio and SD ready, settings sequence 116, boot_fault=0 and safe_mode=no.
PSRAM remains unadmitted. Capture: build/catalog-favorites-retest.log.
User retest pending for grid/list star-only toggling and Recent population.
Separate PSRAM outputs updated to the installed image; ZIP SHA256
B1A060A7DE16D5DE90E09D0DC066F727521DA231411AD40D9D5A24ED6D43D695.
All 21 archived manifest entries verified. Original recovery/demo and complete
flash backups preserved; no SD package or application ABI changes.

User confirmed the corrected image: F4 star removal/restoration is flicker-free
in both grid and list, Memory Check opens the expected profile-required screen,
returns normally, and now appears in Recent. The timed capture above covers
startup/idle only, so this acceptance is the user's visual report, not a captured
key/app trace. Next check removes the newly added test favorite from Favorites,
checks row cleanup and that Recent retains it, then verifies both states across
a restart. No restart performed while that user action remains pending.

User confirmed removing Memory Check from Favorites clears its row/icon without
whole-screen flicker or stale content, while the app remains in Recent. The test
favorite has now been removed. PFT1 confirmed the installed Memory Check package
is still 23204 bytes / SHA256 6350a3c9217f4011900f5a4b139fa4d2f28625e8ad9f7ca05896e24d8ebc8c86.
Restarted the same firmware through BOOTSEL and application reboot (no flash
load). Fresh startup: settings sequence126, display/keyboard/radio/SD ready,
boot_fault=0 and safe_mode=no. Evidence: build/catalog-favorites-persistence.log.
Post-restart visual confirmation of both saved states and launch from Recent
is pending. No isolated PSRAM admission or memory test activated.

Post-restart persistence PASS: user confirmed Memory Check absent from Favorites,
retained in Recent, and correctly opens its profile-required screen from Recent.
USB capture confirms SRAM launch, runner status0/app0, settings_save=ok sequence127,
and return without fault/reset. Post-launch shell minimum free5856 bytes,
heap free/minimum24024, keyboard minimum2736, maintenance minimum2792. The
reported max_key_dispatch_us includes the synchronous app lifetime and is not
an input-latency measurement. Next is two-app Recent ordering/deduplication with
Display + Input and Memory Check; no firmware changes or PSRAM admission.

Two-app Recent ordering/deduplication PASS. User reported "good" under the
explicit convention that it means the entire requested check behaved as stated:
Display + Input runs/exits via F10 and is first; reopening Memory Check moves
it above Display + Input without duplicating either app. USB independently
records both SRAM runs, runner/app0, settings saves128/129, and stable free heap.
The bounded persistence capture has closed. This completes the requested
paging/search/view/Favorites/Recent integration sequence on this 13-app card;
physical folder-overflow/scan-failure cases remain distinct from the host proof.
Next is a full power-off startup with mainboard USB-C alone before reconnecting
Pico USB. No firmware changes or extra launches while the user follows it.

Full power-off startup on mainboard USB-C alone PASS visually. User followed
both-cables-off/10-second wait/mainboard-only power sequence and confirmed the
home screen, folders and arrows work before reconnecting Pico USB. Passive
capture build/catalog-cold-start-visual.log contains post-connect resources
only (shell7992, heap24024, keyboard2744, maintenance2800 minimum free); no
startup banner was captured, so do not claim cold-boot flags from that log.
Capture deliberately stopped and COM11 closed before the battery-only check.
This is one successful cold start, not proof that every earlier intermittent
startup condition is resolved. Battery-only acceptance is the next user check.

Battery-only check partial report: user reports 95%. BAT/CHG label and explicit
confirmation of startup/navigation, Display + Input A entry and F10 return
remain pending. Do not count those steps as passed from a percentage-only
answer. Both USB cables remain disconnected by instruction; treat batteries as
installed. No device access attempted.

Battery-only startup/app check PASS by explicit user confirmation. With both
USB cables disconnected, home/folders/arrows worked, Display + Input accepted A,
and Shift+F5/F10 returned normally. Exact resident Diagnostics line:
"BATTERY 95 PCT BAT". This is functional battery operation and status reporting,
not a calibrated state-of-charge/runtime or charging-safety measurement.
Next user check connects only mainboard USB-C, leaving Pico USB disconnected,
to observe the status label and responsiveness after ten seconds. Batteries
remain installed; no direct Pico USB access/reflash until power-off removal
is explicitly confirmed.

Mainboard USB-C connection status transition PASS: user reports exact line
"BATTERY 95 PCT CHG" after previously observing 95 PCT BAT, with responsiveness
maintained. Pico USB remains disconnected and batteries installed. Next check
unplugs mainboard USB-C and observes CHG-to-BAT and uninterrupted operation.
No direct USB logging or device commands performed. This is indicator/function
acceptance only, not validation of charger regulation or percentage accuracy.

CHG-to-BAT unplug transition PASS: user confirms return to BAT without restart
or lost responsiveness. Battery-only and both-direction mainboard-power status
checks are complete. User subsequently confirmed powered-off battery removal,
mainboard USB-C first/Pico USB afterward, and launcher idle for the next tests.
Batteries are now OUT; COM11 is available again. Moving to controls acceptance
on a matching storage-validation kit; PSRAM test artifacts remain preserved.
