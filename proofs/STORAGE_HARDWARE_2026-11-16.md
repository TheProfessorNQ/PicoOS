# Restricted controls and storage hardware validation — in progress

Standard Pico 2 W in the user's PicoCalc, factory STM32, SanDisk Ultra 32 GB
FAT32 SD. Batteries removed; mainboard USB-C power plus direct Pico USB COM11.
Core native execution and both deliberate recovery fixtures are documented in
`STAGE2_HARDWARE_2026-11-16.md`; they are not general firmware acceptance.

## Cleanup and recovery-image restoration

After watchdog acceptance, verified the card against the full backup
`build/hardware-card-backups/20261116-125843-before-watchdog-test`. All files
other than the deliberate test fixture were unchanged. Watchdog Check matched
its generated source, then was removed. Neither Fault Check nor Watchdog Check
remains on SD. Original Loader Check remains. Display + Input, Controls Demo,
Resource Check and Files already match the storage kit exactly; none needed
replacement. Settings and local Wi-Fi config preserved, no credentials packaged.

Restored Stage 1 through confirmed RP2350 BOOTSEL. SHA-256:
`5795C4ED99203EDDA3590D50180859324A2E4ACEFA048E221DF15421EC7F302D`.
USB reports native_launch=locked, all four core devices ready, settings=0
sequence=105, boot_fault=0/safe_mode=no/watchdog_reboot=no. This verifies the
documented firmware recovery route after the deliberate failure tests.

## Storage test image

Then flashed the exact restricted storage image through BOOTSEL. SHA-256:
`8DABE1723B8B5D9DD73957B13E31F87F5F1025DF2C555BE7BEF9FD1B458F032D`.
BIN=1,009,792 bytes; libc headroom=57,244; shell frame=1,560. All frame,
SRAM-worker and firmware memory checks pass. USB reports
native_launch=feature-storage-validation-only, storage=1/printing=0/file_exchange=0,
all four devices ready, sequence=105, no fault/safe mode/watchdog reset.

Evidence currently continues in `build/recovery-watchdog-COM11.log` across the
two firmware changes. A subsequent storage capture will be identified here.
The seven test ZIPs were rebuilt and verified with the before/after-network
logging; see `build/recovery-complete-package.log`. No Plus or STM32 changes.

## Pending checks

- Controls Demo immediate typing, held Backspace at empty field, rendering:
  user confirms immediate typing and Backspace staying in app, but reports
  whole-screen flicker. Correction below; physical retest pending.
- ListBox/ComboBox/progress/image/DataGrid and native editing/focus behavior.
- Resource Check and Files, including repeated exit/return and memory usage.
- Pin/launch/reuse/refresh/unpin/defrag and persistence with exact test fixtures.
- Larger/edge allocations and power-interruption tests are separate; do not
  infer them from small-fixture results or interrupt writes on this user card.

The intermittent cold-start issue and live UTC-offset bug remain open. General
app launch and unrelated feature gates remain locked.

## Controls redraw correction in progress

The demo cleared the full screen and drew the whole form after every accepted
edit. Changed it to repaint the event source, old/new focus and model-dependent
controls only. Status is opaque to erase old text. ComboBox closing restores
its old footprint (empty solid panel area in this specific layout); only page
changes clear the screen. Added app-linked `Form::draw_control` and
`ComboBox::popup_bounds`, with explicit background/overlap responsibilities in
UI_CONTROLS and the no-full-clear editing rule in UX_GUIDELINES. No ABI or
package-format change. Controls Demo version is 0.3.1.

All 101 Release host tests pass, including a new test driving the actual app
through text/empty Backspace, focus, checkbox/list, dropdown cancel/commit,
Apply/Reset and grid transitions. It verifies that typing paints only the
profile box, ordinary events never clear the page, popup pixels are restored,
and only initial/page-change paints clear. All native app packages rebuilt and
passed budgets; Controls Demo is 66,518 package bytes, 31,024 SRAM code bytes,
17,424 mutable/heap/stack bytes including the unchanged 16 KiB app stack.
App package SHA-256:
`56BFCBAC4586F35506329320CFC1199460DC9E87D055A1C1C41DF3B6A7E31982`.
Updated matching storage UF2 SHA-256:
`4FF804D938BEC3CA815C1088ABAE2CB0D851C986EA74744E9F87180E738B11E9`.
Firmware remains 1,009,792 BIN bytes with 57,244 libc headroom; all firmware
gates pass. User is asked to exit and return powered-off SD for package update.
Existing device image/app predate this correction. Emulator and all seven test
ZIPs are refreshed and verified (`build/controls-incremental-package.log`,
`build/controls-incremental-emulator.log`). Emulator ZIP SHA-256:
`77EDB7331908B3BDEE79F4228755B7EC36CCE2B4D988298CD415A2093DB4612B`.
Physical redraw retest remains pending. User returned SD; G: reidentified as
the expected FAT32 card, full 30-file backup SHA-256 verified at
`build/hardware-card-backups/20261116-132847-before-controls-update`. Replaced
only Controls Demo with version 0.3.1 and verified its hash above; all other 29
files unchanged. Display + Input, Resource Check and Files still exactly match
the current storage kit. User asked to reinsert/power up and leave home for
matching firmware flash. Old USB capture closed; new capture is
`build/storage-controls-retest-COM11.log` on COM11.

## Updated Controls firmware deployed

User reinserted the updated card and connected both USB cables. Confirmed
RP2350 BOOTSEL identity, then flashed storage UF2 4FF804D9...38B11E9 above.
Startup confirms restricted storage validation, display/keyboard/radio/storage
ready, settings sequence 105, no watchdog reset, fault or safe mode. Evidence:
`build/storage-controls-retest2-COM11.log`. The prior capture expired without
opening COM11 and contains no evidence. User has been asked to repeat direct
text entry, held empty Backspace and Tab focus changes; visible redraw outcome
and subsequent dropdown checks remain pending.

## Controls 0.3.1 physical result and DataGrid follow-up

User confirms the whole-screen flicker is gone during editing/focus tests.
User observed that DataGrid still repainted its large region and requested
cell-level drawing. Controls returned status=0/app=0 with Wi-Fi up and time
synced in build/storage-controls-retest2-COM11.log. This closes the reported
whole-screen redraw defect, not the remaining controls/storage matrix.

Shared DataGrid now has draw_updates(), explicit external-model cell/full
invalidation and bounded damage storage. Controls Demo 0.3.2 opts into this
path; draw() remains a complete repaint for page/overlay restoration. Changes
are app-linked, not a new resident ABI. Hardware retest is pending deployment.

Card inspection at the user's request found disk 2, 31,914,983,424 bytes,
MBR: G: FAT32 partition (31,879,856,128 bytes at offset 1,048,576), and H:
unrecognized type 0x83 partition (33,554,432 bytes at offset 31,880,904,704).
Windows prompts to format H:. No partitions or drive letters were changed.
Full G: file backup verified (30 files):
build/hardware-card-backups/20261116-141451-before-grid-update.
The raw H: partition is not included in this file backup and remains untouched.

Controls 0.3.2 native package: 77,926 bytes; SHA256
96AB536CD4434B9932B720BBF380DB1FA9ACB17C790124980C7355451AB41A31.
Copied to the card and hash verified; all other 29 files match the backup.
New matching storage UF2 SHA256:
B523D8891E2F5764C8A3E3C2978CB647354B2EFEDE14C6CB795AE9FE48A1829A.
Resident size/headroom unchanged at 1,009,792/57,244 bytes. All 102 host tests
pass; final compiler type adjustment rechecked with UI/grid/Controls tests.
All native packages and stack/size gates pass. Logs: grid-incremental-host,
grid-incremental-apps and grid-incremental-storage under build/.
User asked to reinsert and reconnect for matching firmware flash; not flashed
or physically grid-tested yet.

All seven test ZIPs are now verified/repackaged with coherent fixtures and
allowlists (build/grid-incremental-package.log). Stage 1/Stage 2/recovery
firmware did not need code changes; feature allowlists were rebuilt for the
new app seal. Standard target only. Awaiting user reconnect for deployment.

## DataGrid retest firmware deployed

User reconnected the Calc. Confirmed bus 3/address 2 RP2350, entered BOOTSEL,
verified INFO_UF2.TXT and copied matching B523D889...8A1829A storage UF2.
Startup reports all four devices ready, settings sequence 105, no fault,
safe mode or watchdog reset. Evidence: build/storage-grid-retest-COM11.log.
Requested typing/cancel, selection within visible rows and scrolling tests.
Physical cell-level rendering confirmation remains pending.

## DataGrid visual redraw accepted

User reports Controls 0.3.2 is acting as hoped on the physical display, while
noting that the prescribed exact input sequence was not followed. Record this
as acceptance of the requested cell-level redraw behavior, not proof of exact
saved values or every navigation case. USB confirms a clean SRAM launch with
Wi-Fi up/time synced; it does not expose cell contents. Requested a separate
42/save, 99/cancel and Tab-to-return-button check for editing/focus acceptance.

## DataGrid edit/focus acceptance

User explicitly confirms the separate save-42, replace-with-99/cancel-to-42,
Tab to Back to controls and Enter return sequence all worked, with no leftover
text or selection borders. This closes these edit/cancel/focus cases on the
standard Pico 2 W/factory STM32. Requested ComboBox cancel/commit cleanup and
ListBox scrolling/highlight/progress checks next. No firmware change.

## Dropdown/list behavior and remaining local flicker

User reports dropdown cancel/commit, list highlight/scrolling and dependent
progress behavior seem solid. User notices flicker within ListBox while other
areas update. Source confirms ListBox::draw fills its complete control bounds;
Controls Demo also redraws dependent progress/status, not the entire screen.
Record functional pass with row-level ListBox painting still a refinement,
not flicker-free ListBox acceptance. No code changes in this step.

Previous capture expired; new capture is build/storage-resources-files-COM11.log.
Requested Resource Check twice, expected packaged greeting and OPEN + READ +
CLOSE message, first exit with Escape and second with F10. Awaiting user result.

## Resource Check failure: missing per-app service activation

User reported STAGE 2 APP ERROR. USB recorded two clean runner returns with
application_result=-5 (INCOMPATIBLE_ABI), not an application crash/reset:
build/storage-resources-files-COM11.log. Inspection found that the restricted
launcher never called Services::begin_package_resources or Files::begin.
The optional Controls Image was consequently hidden; its resource rendering
must be retested. Files had not yet been run and has no physical pass claim.

Added app::ApplicationSession, used by the real launcher after exact fixture
validation and before Runner entry. It binds the private owner and resource
package, blocks entry on any setup error, unwinds partial/early failures, and
runs service cleanup before Files::end and before app arena clearing. The
existing validated resource service still owns seal verification and bounded
handles. No app ABI/package/dependency change and no SD package update.

All 103 host tests pass, including session ordering, distinct identities,
partial file/resource failures, early return, idempotent cleanup and cleanup
failure propagation. Storage firmware passes stack/flash-safety/memory gates:
BIN 1,011,992 bytes (+2,200), libc headroom 57,244, shell frame 1,584 (+24).
Logs: build/service-session-host.log, build/service-session-storage.log.

Flashed corrected storage UF2 SHA256
EDC79F3FEA733B3A75F6EABBDFFCAC2AC3E277F0994237EC9A6690B5A08E6E33
through confirmed RP2350 BOOTSEL. Startup all four devices ready, settings
sequence 105, no fault/safe mode/watchdog reboot. Capture:
build/storage-service-session-COM11.log. User asked to repeat Resource Check
twice with greeting verification and Escape/F10 exits. Result pending.

## Corrected Resource Check physically passes twice

User confirms both runs displayed correctly and returned normally, using
Escape then F10 as requested. USB corroborates services=0/resources=1 and
runner status=0/application_result=0 twice. Heap free/min remains 27,224;
shell stack low-water free 5,296. Wi-Fi reports down/time_state=4 during these
runs: these are local SD resource passes, not radio coexistence acceptance.
The failure reason for this boot's network connection is not yet established.
Requested Files twice for private SD write/sync/read checks next.

## Files Check physically passes twice

User ran Files Check (clarified the exact displayed name). USB shows services=0,
resources=0, SRAM placement and status=0/app=0 on both runs. The unchanged
fixture creates its private conformance directory, replaces an eight-byte
save.bin with PICOFILE, flushes, checks size and reads/compares all bytes before
returning success. Both calls exercise actual SD storage. No claim of cold-boot
persistence: the fixture overwrites the file on every launch. Wi-Fi remains
down/time_state=4; no coexistence claim. Requested Controls Image visibility
and retention during edits/focus, then F10 exit, as the resource binding fix
now enables the previously hidden packaged graphic.

Standard firmware and all seven kit ZIPs refreshed and verified successfully;
see build/service-session-package.log. Plus and STM32 unchanged.

## Packaged Image hardware pass

User confirms the Controls Demo image appears and remains correct while typing
and changing focus, with F10 exit. USB shows resources=1, SRAM launch and
status=0/app=0; heap remains 27,224 free/min and shell low-water free 5,296.
This exercises the actual packaged indexed image on SD after resource binding.
Wi-Fi remains down this boot; network coexistence is not claimed.

Requested first persistent pin: highlight Resource Check, F6 opens App Storage,
select an EMPTY slot, Enter then Enter confirmation. User will report slot
number and PIN INSTALLED; no existing pin is authorized to be overwritten.
No deliberate power interruption planned on this user's backed-up card.

## Slot 1 reported; pinned execution pending

User replied SLOT 1 to pin-install instructions. The response identifies the
chosen slot but does not explicitly confirm PIN INSTALLED. Requested Slot 1
listing confirmation followed by two Resource Check greeting/exit runs. The
prior capture expired; fresh capture is build/storage-pin-slot1-COM11.log.
Require PINNED-XIP placement and clean returns before claiming pinned execution.

## Slot 1 pinned execution confirmed; restart test underway

User reports both runs looked correct. USB independently confirms Resource
Check placement=PINNED-XIP/cache=2 twice, resources=1/services=0 and clean
status=0/app=0 returns. These exercise relocated native code and resources
remaining on SD. Heap free/min 27,224; shell stack low-water free 2,600 after
pin activity. Wi-Fi down/time_state=4 during these two runs.

Performed controlled picotool BOOTSEL/return reboot without reflashing or
altering card contents. Startup all devices ready, settings sequence 105,
boot_fault=0 and safe_mode=no. watchdog_reboot=yes follows the commanded reset;
no spontaneous stall/reset was observed. Same evidence file:
build/storage-pin-slot1-COM11.log. Requested Slot 1 listing check and another
Resource Check launch/exit after restart; persistence acceptance pending.

## Slot 1 restart persistence passes

User confirms saved Slot 1 and Resource Check behavior after the controlled
restart. USB independently confirms PINNED-XIP/cache=2, resources=1, services=0,
and status=0/app=0. Wi-Fi is up/time_state=3 both before and after this run,
so this particular pinned resource launch also has live-network coexistence
evidence. The earlier failed Wi-Fi connection remains an unexplained transient;
one successful restart is not a reconnect-policy acceptance.

Requested unchanged Resource Check pin into Slot 1 (expect ALREADY CURRENT),
then F2 unpin confirmation canceled with Escape, checking the pin remains.
This is a reuse/cancel test, not refresh with changed app bytes. Results pending.

## Unchanged pin and canceled removal pass

User confirms the ALREADY CURRENT / F2 then Escape cancellation sequence
looked good, retaining Resource Check in Slot 1. This confirms visible reuse
and cancellation behavior; no physical flash-write count was instrumented.
Requested Files Check installation into EMPTY Slot 2 and one launch/return,
while preserving Slot 1. Stop if Slot 2 is occupied. The planned later removal
of Slot 1 will create a gap for a real compaction/relocation test; neither
compaction nor changed-package refresh is yet accepted.

## Slot 2 Files Check pinned launch passes

User confirms only Slots 1 and 2 are occupied and installation/launch looked
correct. USB confirms Files Check PINNED-XIP/cache=2, services=0/resources=0,
status=0/app=0, Wi-Fi up/time_state=3 before/after. Thus private SD write/sync/
read works from the second pinned native image. Heap free/min 27,224; shell
stack low-water free 2,600. Evidence remains storage-pin-slot1-COM11.log.

Requested actual Resource Check Slot 1 removal via F2/Enter, checking EMPTY
and retention of Files Check Slot 2, then launching Resource Check from its
unchanged SD package. Verify SRAM fallback before proceeding to compaction.

## Actual unpin and SRAM fallback pass

User confirms removal of Resource Check Slot 1, EMPTY listing, retention of
Files Check Slot 2, and successful Resource Check greeting/exit. USB confirms
Resource Check placement=SRAM/cache=2, services=0/resources=1, status=0/app=0,
Wi-Fi up/time_state=3 before and after. Heap free/min remains 27,224; shell
stack low-water free 2,600. Removing the pin preserved the source SD package.

Requested F3 Defrag and Enter confirmation with continuous power. Report exact
result and retain logical Slot 2 for Files Check; logical numbering must not
change when its physical extent moves. Compaction and post-move execution are
not yet accepted. Evidence capture remains storage-pin-slot1-COM11.log.

## Physical Defrag FAILED: watchdog reset

User reports apparent freeze followed by restart, with Files Check still in
Slot 2. USB corroborates watchdog_reboot=yes, boot_fault=0/app=no and safe_mode=no;
all devices ready afterward. No success message or completed compaction proof.
Evidence: build/storage-pin-slot1-COM11.log. Do not infer intact executable or
successful relocation just from the visible slot. Requested Files Check once
before updating firmware to verify survival; result pending.

Inspection found synchronous full-package preflight scans with no watchdog
service. Added optional completed-work observer to PackageFile and a wrapped
flash backend used only by compaction. Successful bounded reads, directory
entries and flash operations invoke progress; failures do not. The launcher
feeds its unchanged eight-second watchdog and draws a throttled 250 ms busy
indicator outside storage operations/flash lockout. No independent keepalive
thread, no disabled/extended watchdog, no application API change.

Host tests compile actual Loader and PackageFile against FAT/NOR fakes and
verify long simulated scan/heartbeat spacing, slot-2 physical relocation with
payload verification, already-compact without writes, missing/duplicate-source
preflight and failure heartbeat suppression. All 104 host tests pass; logs:
build/defrag-progress-host.log and build/defrag-progress-storage.log.
Corrected storage image hash:
F4CFE9EEF1F8C88C839F906D84A8418DC02470995E05BB8C66F9F443BACE97F9.
BIN 1,013,056; libc headroom 57,236; shell frame 1,584; compaction frame 1,160.
All cross-build gates pass. Not yet flashed; physical acceptance pending.
Fresh capture build/storage-defrag-retest-COM11.log.

## Surviving pin verified; corrected defrag deployed

User reports no Files Check error after the failed defrag. USB confirms
PINNED-XIP/cache=2, services=0/resources=0, status=0/app=0 with Wi-Fi up/time=3
before/after. This establishes usable surviving pinned code and its private-file
write/read behavior, not successful earlier compaction.

Flashed corrected F4CFE9EE...BACE97F9 storage UF2 through identified RP2350
BOOTSEL. Startup all four devices ready, settings 105, no fault/safe mode or
watchdog reboot. Same log: build/storage-defrag-retest-COM11.log. User asked to
retry Defrag with continuous power and report working indicator/final message/
no restart. Physical corrected compaction remains pending.

All seven test ZIPs refreshed/verified and standalone Stage 1 UF2 updated;
build/defrag-progress-package.log completed successfully. No app package or
SD card changes were needed for this firmware correction.

## Corrected physical gap compaction completes

User confirms DEFRAGMENT COMPLETE and no restart. USB records:
- defrag sources checked entries=33 pins=1
- defrag relocate slot=2 from=0x101d0000 to=0x101c0000
- defrag result=0 completed=1 total=1 failed_slot=4294967295

This is an actual 64 KiB physical relocation retaining logical Slot 2, not an
already-compact no-op. The dispatch duration is about 14.4 seconds, exceeding
the unchanged eight-second watchdog; completed-work reporting allows it to
finish. Heap free/min remains 27,224; shell stack low-water free 2,464.
Requested Files Check twice to verify execution/read-write after relocation,
then another Defrag expecting ALREADY COMPACT. Those checks and post-compaction
restart persistence remain pending. No power interruption was deliberately
introduced. This small fixture does not close larger/multi-unit/power-loss gates.

## Relocated execution and already-compact retry pass

User confirms Files Check returned normally twice, followed by DEFRAG WORKING
and ALREADY COMPACT without restart. USB corroborates two Files Check launches
with placement=PINNED-XIP/cache=2, services=0/resources=0, status=0/app=0 and
Wi-Fi up/time_state=3 before and after. Retry checked 33 entries and one pin,
then returned result=1/completed=1/total=1/failed_slot=4294967295. Heap free/min
remained 27,224; shell stack low-water free 2,464. This establishes execution
and private-file read/write after the actual relocation. Hardware flash-write
counts were not instrumented; no-write behavior is covered by host tests.

Performed a controlled picotool BOOTSEL/return restart without reflashing,
after confirming the RP2350 bootloader identity. Startup reports display,
keyboard, radio and storage ready, settings sequence 105, boot_fault=0 and
safe_mode=no. watchdog_reboot=yes follows this commanded restart, not another
spontaneous defrag failure. Requested Slot 1 EMPTY / Slot 2 Files Check listing
and one Files Check launch after restart. That result remains pending.
Evidence: build/storage-defrag-retest-COM11.log. Larger/multi-unit and deliberate
power-interruption tests remain unaccepted.

## Relocated pin survives controlled restart

User confirms Files Check remains in Slot 2 and returns without error after
restart. USB confirms placement=PINNED-XIP/cache=2, services=0/resources=0,
status=0/app=0, Wi-Fi up/time_state=3 before/after. Heap free/min remains 27,224;
shell stack low-water free is 5,272 on the new boot. This closes controlled
restart persistence and execution for the small physically relocated fixture
on the standard Pico 2 W. It is not sudden-power-loss or large-app acceptance.
Evidence: build/storage-defrag-retest-COM11.log.

Requested removal of the remaining Slot 2 test pin (F2/Enter), confirmation of
EMPTY, then a normal Files Check launch from its retained SD package. This
checks removal after relocation and leaves no intentional test pins installed.
Result pending; do not assume removal has happened yet.

## Relocated pin removal and SRAM fallback pass

User confirms Slot 2 removal/EMPTY and successful Files Check launch. USB
records placement=SRAM/cache=2, services=0/resources=0, status=0/app=0 and
Wi-Fi up/time_state=3 before/after. Heap free/min stays 27,224; shell stack
low-water free 5,272. Evidence: build/storage-defrag-retest-COM11.log.
The source package remains usable after removing its relocated flash pin.
Both intentional test pins are now removed according to the test sequence.

Next requested Controls Demo pinning into EMPTY Slot 1, followed by interactive
typing/focus, packaged-image visibility and F10 return. This exercises larger,
more varied code from pinned XIP than the minimal file/resource fixtures. Its
36,800 code bytes still fit one 64 KiB allocation unit; multi-unit and physical
end-of-flash gates are not covered. Results pending; stop on pinning error.

## Controls pin test visually passes; capture renewed

User reports no issues with the requested Controls Demo Slot 1 installation,
image/typing/focus and F10 return sequence. The prior 900-second serial capture
(session 89320) ended before this run; its last app event is the Files Check
SRAM fallback. Do not claim recorded Controls PINNED-XIP placement or return
status from that expired log.

Started build/storage-controls-pinned-COM11.log (session 42976, COM11, 900 sec).
Initial resource report shows heap free/min 27,224, shell stack low-water free
2,536, keyboard stack low-water free 2,736. Requested another Controls launch,
DataGrid save 42/cancel 99/scroll and F10 directly from grid. Retain Slot 1.
Await USB placement/return and user behavior confirmation.

## Controls DataGrid execution from pinned flash passes

User confirms save/cancel, scrolling and direct F10 return acted correctly.
Fresh USB capture verifies Controls Demo placement=PINNED-XIP/cache=2,
services=0/resources=1, status=0/app=0, and Wi-Fi up/time_state=3 before/after.
Heap free/min remains 27,224; shell stack low-water free 2,536. The approximately
36.8-second dispatch includes the user's entire interactive app session; it is
not a measured input delay. Evidence: build/storage-controls-pinned-COM11.log.

Requested removal of Controls Slot 1 with EMPTY confirmation, then full power
disconnection and SD transfer to PC for backup and restricted printer-test
staging. Cleanup/card arrival pending. This ends the current basic storage
sequence, not all storage validation: changed-package pin refresh, larger/
multi-unit/edge allocations and deliberate power-loss cases remain open.
No power-loss writes will be tested on the user's only card. Printing work
begins with discovery/profiles and saved PDF; no job is sent merely on boot.
