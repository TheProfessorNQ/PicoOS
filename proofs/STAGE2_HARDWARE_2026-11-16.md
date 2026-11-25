# Restricted native execution — in progress

Standard Pico 2 W in the user's PicoCalc; factory STM32. Batteries removed,
mainboard USB-C supplies the Calc and direct Pico USB provides COM11 logging.
SanDisk Ultra 32 GB FAT32 card, preserved user settings/data. Stage 1 evidence
and outstanding limitations are in `STAGE1_HARDWARE_2026-11-16.md`.

After reviewing the successful USB-powered shell tests, flashed only the
restricted two-fixture image. General apps, pin mutations, printing, SMB and
accessory/Bluetooth activation remain disabled. This is not whole-firmware
readiness or acceptance of battery/charging behavior.

Initial Stage 2 UF2 SHA-256 (superseded after the heap failure):
`63314B870A8099BC9C3B499D8ED53FCA25C664EC1D25FAA37320517FE934D519`.
BIN=1,009,424 bytes; libc headroom=59,432; Arm frame checks pass.
Recovery Stage 1 UF2 SHA-256:
`FA09DD0005010C62E84DA897B4E9B2B4C93622A3F66D478EA2F32BCACCFD5064`.

Only these exact complete package seals and placements are admitted:

- `/apps/PicoOS/Diagnostics/display-input.capp`: SRAM.
- `/apps/loader-check.capp`: managed XIP.

The capture started during Stage 1 and continues across the flash at
`build/stage1-wake-delivery-COM11.log`. New startup explicitly reports
`native_launch=stage2-validation-only`, display/keyboard/radio/storage ready,
settings sequence 104, watchdog reboot no, no boot fault and no safe mode.

| Check | Result |
|---|---|
| Display + Input SRAM launch, display/events, F10 return | User confirms title/colors/event display and Shift+F5/F10 return. USB records placement=SRAM cache=2, then returned status=0 app=0. |
| Loader Check XIP install and clean return | Initial image failed before entry; corrected image installed successfully and returned status=0 app=0, followed by two cache-reused clean runs. User confirms all three. |
| Repeated SRAM/XIP alternation and cache reuse | Two subsequent Display + Input / Loader Check cycles pass user inspection and USB clean-return checks; XIP cache reused. After deliberate USB restart, boot cache=1, no fault/safe mode, and another XIP cache-reused run returns cleanly. |
| Application repeat/modifiers/Backspace semantics | User confirms held Right gives RPT then UP and stops; sticky Shift produces A then b; Backspace twice does not exit; Escape exits. Alt applies to the first key only, double-tap cancels, and held Enter gives DOWN/UP without repeat. Held Shift/Control/other function-key and active-network checks remain. |
| Wi-Fi coexistence | Network time acquired; two SRAM/XIP reuse/input cycles pass. Recovery image then installs updated Loader Check with wifi=up/time_state=3 before and after, clean return; second run reuses cache and also passes. |
| Recovery/fault/watchdog fixtures | Original/update/original installation, deliberate UsageFault and stalled-app watchdog recovery all pass. Both faults identify the expected app, restart into safe mode, and block Loader Check; USB and user confirmation agree. |

Known keyboard API gap: Delete/Home/End/Break are not mapped to public app keys
yet. Preserve this distinction from the physically verified raw keyboard stream.

After the first SRAM return, shell stack free=5,312 bytes; heap/minimum=27,232;
keyboard stack free=2,736. The shell's max_key_dispatch_us=26,333,404 includes
the synchronous native app run from the launch key until return; it is not a
26-second keyboard latency measurement. No heap loss or boot fault observed
during that first SRAM run.

## First XIP install failure and candidate correction

The same capture subsequently records `*** PANIC ***` and `PicoOS FreeRTOS heap
exhauste...`, followed by reboot, `boot_fault=1 app=no pc=0x10037ea4` and safe
mode. No `stage2 launch=Loader Check` was printed: the failure is in preparation,
before app entry. The user saw APP NOT STARTED on the second attempt. The fault
PC resolves to the panic breakpoint, not an app fault.

Pinned SDK flash.c dynamically creates/self-deletes a lockout task for each
flash_safe_execute call. A burst of 256-byte metadata/program writes can exhaust
the 48 KiB RTOS heap before the idle task reclaims those tasks. The project now
overrides the SDK helper with one static persistent task; the SDK dependency is
unchanged. Reserved stack=2,048 bytes, TCB=120 bytes. Both cores still participate:
the shell writer is restricted to core 0, and the core-1 helper parks in SRAM
with IRQs disabled before a write is permitted. Canceled handshakes cannot be
reused until the helper acknowledges completion.

Offline candidate verification: 100/100 Release host tests, including 20,000
cross-thread reuse/cancellation cycles; Stage 2 BIN=1,009,072, libc headroom=
57,244 bytes. All Arm frame gates pass. Disassembly confirms the helper at
0x20000120 uses inline atomics/event instructions with no flash calls between
IRQ disable and restore. Its only scheduler call precedes that interval.
The build also enforces the SRAM disassembly audit through
`scripts/check-flash-safety.ps1`; the worker source is optimized in every build
configuration so Debug cannot introduce out-of-line atomic calls in the lockout.

## Corrected physical runs

Running Stage 2 SHA-256:
`FAFA6C517B517653AA9331F6E4723C1F2EB9168C91C708E3316EAB6584152BD6`.
Evidence: `build/stage2-flash-safety-COM11.log`. Initial startup has no fault,
safe mode or watchdog reset. First Loader Check is `placement=XIP cache=0`,
then status=0 app=0. Two repeat runs are cache=1 with clean return. The fixture
is deliberately only `movs r0,#0; bx lr`: no app screen is expected.

Two SRAM/XIP alternation cycles subsequently return status=0 app=0 for each
app; user confirms correct display/input/exit and launcher return. RTOS free
and minimum heap plateau at 27,224 bytes (8 bytes below initial 27,232), with
no accumulating per-write/per-launch loss. Shell minimum stack free=2,208;
keyboard minimum=2,736. This is a bounded fixture run, not worst-case load proof.

A deliberate picotool BOOTSEL/application restart (no reflash) reports
watchdog_reboot=yes from that requested reset, but boot_fault=0, safe_mode=no
and cache=1. Loader Check then runs with cache=1 and clean return; user confirms.
The interrupted original install was recovered without erasing the managed
store or changing SD data. General apps and feature activation remain locked.

All seven standard-board ZIPs were subsequently rebuilt and verified with the
correction (`build/flash-safety-package.log`). BIN sizes: Stage 1=999,992;
Stage 2=1,009,072; recovery=1,009,320; storage=1,009,552; printing=1,011,584;
file exchange=1,009,528; combined=1,011,704. Initial libc headroom is 57,244
except printing/combined at 57,240. All frame, SRAM-worker and memory gates pass.
The earlier physically tested Stage 1 UF2 is preserved separately at
`build/hardware-known-good/stage1-before-flash-safety.uf2`; the standalone
outputs Stage 1 UF2 is refreshed too. No Plus, STM32, dependency or app-package
change. The final Stage 2 hash is unchanged from the physically tested image.

## Wi-Fi coexistence preparation

User disconnected all power and inserted the SD in the PC. No spare card is
available. Re-identified G: as the 31,864,274,944-byte FAT32 removable card, not
a BOOTSEL volume. Full file/directory backup (29 files, 1,225,376 file bytes)
is `build/hardware-card-backups/20261116-122404-before-wifi`, including a SHA-256
manifest. Every copied file was compared to its source.

Added only `/picoos/wifi.cfg`, using the previously authorized desktop Wi-Fi
credentials and pool.ntp.org; no SMB profile or deliberate-crash fixture added.
The config matches the prepared local file, and all 29 original files remain
hash-identical. Keep credentials out of logs and packaged kits. Current Stage 2
firmware is unchanged. Awaiting card reinsertion and mainboard-USB-C-first
power-on, with batteries out. USB capture is
`build/stage2-wifi-coexistence-COM11.log`; Wi-Fi acceptance is still pending.

The user then confirms home screen after reconnecting. USB attached late, so a
deliberate BOOTSEL/application restart captured `network_time=connecting
config=none`, all core devices ready, no fault/safe mode and cache=1. User
reports home time 17:26, matching current UTC at 17:26:57, rather than the saved
manual baseline 11:24. The backed-up settings have UTC offset 0. This confirms
network-time acquisition over Wi-Fi; local time-zone adjustment is separate.
Two active-Wi-Fi SRAM/XIP/input cycles subsequently pass user inspection, with
matching clean USB returns and heap/minimum=27,224; shell low-water=5,312 and
keyboard=2,736. No fault or reset. User changed UTC offset to -05:00 and confirms
correct local time; USB save sequence=105. This does not yet test flash mutation
while connected because these XIP runs reused installed code.

## Updated-code installation preparation

Powered-off SD returned to PC, full 30-file backup verified at
`build/hardware-card-backups/20261116-123100-before-loader-update`. Saved UTC
offset is -300 minutes. Replaced only `/apps/loader-check.capp` with the recovery
kit's verified 0.0.1 update; all other files remain identical. No Fault Check or
Watchdog Check is on the card yet. The original Loader Check is preserved in
both full backups and the generated kit.

Added restricted-image USB Wi-Fi/time-state reporting before and after native
runs, so active connection is verified directly for the next installation.
Recovery candidate BIN=1,009,544, libc headroom=57,244; shell frame=1,560 and all
frame/SRAM-worker/memory gates pass. Candidate SHA-256:
`7C6388DCBDFB8452A6BB7C0E762ED9A111248C1F38C7EB68D756730BA95791F4`.
After reconnect troubleshooting below, flashed this matching recovery image.
Startup reports recovery-validation-only; display/keyboard/radio/storage ready,
settings sequence 105, boot_fault=0, safe_mode=no, watchdog_reboot=no. User ran
Loader Check twice. USB confirms wifi=up/time_state=3 (synchronized) before and
after both runs. First run installs updated code (cache=0), second reuses it
(cache=1); both return status=0 app=0 and user confirms normal behavior.
Free/minimum RTOS heap remains 27,224; shell low-water free=2,104 and keyboard=
2,760. This establishes small-fixture flash mutation while Wi-Fi is connected;
not arbitrary large-app or sustained-network-load acceptance. This diagnostic
image has not yet been repackaged into distribution ZIPs.

On that reconnect the user saw only Settings and no F1 response. Late USB
capture (`build/stage2-sd-reconnect-COM11.log`) shows no keyboard task (stack
watermark=0, RTOS free=31,104), but missed the original boot diagnostics. A
deliberate restart of the same Stage 2 image with both cables attached restored
display/keyboard/radio/storage ready, settings sequence 105, SD READY 3 ITEMS,
no fault/safe mode. F1 events arrived after restart and opened Diagnostics;
these appear to be queued prior presses, not an automatic fault-screen entry.
This is a reproducible recovery, not proof of the original cause. Power/startup
ordering is suspected; investigate bounded peripheral initialization retries
and repeat cold-boot acceptance before closing the startup gate. No evidence of
card data loss, and no SD/keyboard firmware alteration was needed to recover.

## Original fixture restore and fault-test preparation

Latest 30-file card state backed up and hash-verified at
`build/hardware-card-backups/20261116-124514-before-fault-test`. Verified it held
the expected updated Loader Check before replacing it with the original from
the recovery kit. Added only `/apps/fault-check.capp`; verified both packages
and all other original files unchanged. Watchdog Check is not on the card.

Recovery firmware remains hash 7C6388DC...95791F4. User is asked to eject/reinsert
while fully off, connect mainboard USB-C only, check app listing and arrow input
after five seconds, then attach Pico USB. This distinguishes pre-Pico-USB startup
behavior. User confirms app icons and arrow response worked on mainboard USB-C
alone before attaching Pico USB. Late USB capture shows keyboard task present
(minimum free=2,776), shell free=7,752 and RTOS free/minimum=27,224. This cold
boot passed; the prior intermittent failure's cause remains unproven.
New capture is `build/recovery-fault-COM11.log`.
Restored Loader Check passed: USB records wifi=up/time_state=3 before/after,
placement=XIP/cache=0 (original executable reinstalled), returned status=0 app=0.
User confirms ordinary return. Heap/minimum=27,224, shell minimum free=2,104,
keyboard=2,736. This completes the original -> update -> original fixture
installation sequence with real hardware evidence.

User has now been instructed to launch Fault Check exactly once, wait up to
30 seconds for automatic restart, then try Loader Check (expected blocked)
and open F1 Diagnostics. USB then confirms Fault Check installed/launched from
XIP with Wi-Fi up, followed by automatic restart and:
`boot_fault=4 app=yes pc=0x10140000 status=0x00000000
fingerprint=0x6bd51e70 cache=1 safe_mode=yes`.
All four core devices are ready and settings sequence remains 105. Attribution,
PC, fault reason and safe-mode entry match the fixture. User confirms safe mode
shown at lower left and Loader Check blocked with "Safe mode blocked cached
code". No native launch follows that attempted Loader Check in the USB capture.
The boot record was already captured directly; no additional F1 confirmation
is required to establish attribution. User is now asked to power off/return SD
so Fault Check can be removed and Watchdog Check staged separately.

## Watchdog test preparation

G: reidentified as the expected 32 GB FAT32 removable card. Full latest 31-file
tree backed up and SHA-256 verified at
`build/hardware-card-backups/20261116-125843-before-watchdog-test`. Removed only
the verified, backed-up Fault Check and added the validated Watchdog Check at
`/apps/watchdog-check.capp`. All other files remain hash-identical, including
original Loader Check, settings and Wi-Fi configuration. Firmware is unchanged.

User asked to safely eject/reinsert while off, boot mainboard-USB-C-first,
attach Pico USB, and confirm app icons/arrows/no safe-mode label. User confirms
normal behavior on this cold boot, with safe mode cleared. Fresh capture
`build/recovery-watchdog-COM11.log` is now active after the earlier capture
closed. User has been asked to launch Watchdog Check exactly once and test
Loader Check blocking after restart. Expect one stalled-app reset,
boot_fault=6 app=yes fingerprint=0x6bd51e71 and safe mode.

USB confirms `stage2 launch=Watchdog Check placement=XIP cache=0` with Wi-Fi
up/time_state=3, followed by automatic restart and
`boot_fault=6 app=yes pc=0x00000000 status=0x00000000
fingerprint=0x6bd51e71 cache=1 safe_mode=yes`. All four core devices are ready
and settings sequence is still 105. User confirms the expected stall/restart
and subsequent Loader Check blocking. This closes this bounded watchdog
fixture check; it does not prove every possible hung driver/application state.

User has been asked to power off and return SD to remove Watchdog Check. Next
verify other files/packages and restore Stage 1 through the known BOOTSEL route
before moving to restricted controls/storage validation. General firmware
readiness, the intermittent cold-start issue and live UTC-offset behavior remain
open. The diagnostic-enabled recovery image is still not in the older ZIPs.
