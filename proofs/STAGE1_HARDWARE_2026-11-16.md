# Stage 1 physical acceptance — in progress

Device: user's PicoCalc, standard Raspberry Pi Pico 2 W, factory STM32
keyboard firmware. Direct Pico USB is COM11. Ordinary app launch remains locked;
restricted Stage 2 subsequently began as recorded in STAGE2_HARDWARE_2026-11-16.md.
During continued testing the user removed both batteries after recalling
reported direct-Pico-USB overcharging. Subsequent USB tests use no batteries.
Earlier 100 PCT BAT observation does not validate safe charging or cell voltage;
no voltage measurement or overcharge diagnosis was made for this unit.
SD card: user reports SanDisk Ultra, 32 GB SDHC I, Class 10, marked 100 MB/s.
Initial corrected firmware UF2 SHA-256:
`A58A040FB186BB43A39A419DEB5D96188A93D2DDAA9B6608910EA315DB69482B`.
Latest Stage 1 recovery firmware includes global Favorites/Recent resolution and delivers
the first key after idle dimming:
`FA09DD0005010C62E84DA897B4E9B2B4C93622A3F66D478EA2F32BCACCFD5064`.

| Check | Evidence/result |
|---|---|
| LCD pattern and home screen | User-confirmed text/RGB/grayscale, home screen and arrows after CS timing fix; see LCD_TIMING_FIX_2026-11-16.md. |
| F1 diagnostics | User confirms screen opens and displays state 1/3; USB prints hardware-ready status and no fault/safe mode. |
| Basic keyboard events | Raw press/release for A (61), F (66), Up (B5), Down (B6), Right (B7); F1=81. This is not a complete keymap acceptance. |
| Held-key reports | Factory unit emits repeated state-1 reports while held, then state 3 on release. USB shows OS repeats stop after release. No state-2 transition was required or observed in this sample. |
| Search and Backspace | User confirms typing abc, deleting all three letters, then an extra Backspace stays in the same folder. |
| Escape/folders | User confirms Escape returns from the PicoOS folder to its parent. |
| Settings and brightness | User confirms number and keyboard light respond. Initial full-screen flicker/backlog corrected; user confirms smooth value-only repaint after the update. Current stock protocol setting controls keyboard backlight, not LCD brightness. |
| Setting persistence | After many adjustments, one successful save on Escape advanced sequence 96 to 97. User confirms brightness retained across USB-triggered restart. |
| Idle wake | Earlier wake-only behavior was explicitly rejected by the user. New policy removes suppression; user confirms first A after a 15-second dim both restores light and types a normally. |
| All keys/modifiers/rollover | Pending. |
| Letters, digits and two-arrow overlap | USB capture contains all 26 lowercase letter codes and all ten digits with releases. Held Up + Right are both reported; Right releases before Up, and normalized repeats stop afterward. This proves this pair only, not the maximum rollover. |
| Sticky Shift letters | User confirms tap/release Shift then a,b produces Ab. |
| Caps Lock indicator | User confirms CAPS/abc agrees with actual uppercase/lowercase typing. Reads stock register 0x04 low-byte bit 0x20. |
| Green function keys | Physical held Shift/F5 emits F10 raw 0x90; corrected old 0x8A expectation. Host tests cover sticky Shift F1–F5 -> F6–F10 and releases. User confirms the requested released-Shift/F1 storage retest works; this retest is visual evidence, without a concurrent event capture. Native F10 exit awaits Stage 2. |
| App Storage redraw | After the updated Stage 1 was flashed, user confirms smooth selection, page changes and correct rows/highlight ("Looking good"). |
| Battery readings/power modes | User reports 100 PCT BAT with direct Pico USB attached. Battery-only/charger transition testing remains pending; BAT is not a USB-presence test. |
| Launcher grid/list/details | User reports navigation correct and no screen flicker during requested F2/Tab/Escape test. |
| Native launch gate | USB records `launch gated for Calculator (0:/apps/PicoOS/calculator.capp)`; ordinary app code remains locked. |
| Manual date/time | User confirms February 30 rejected, valid date/time accepted and home clock correct. USB records one successful close/save at sequence 104. Power-off elapsed-time retention is not provided by this factory-controller path. |
| Favorites persistence/display | Found Favorites/Recent filtering only the current folder, while restart opens root. Global saved-ID scan and grid favorite marker implemented; 99 host tests pass, including saved-settings reload with nested package resolution. After flashing/restarting, user confirms Calculator visible in Favorites from root and Escape returns to All. |
| SD reinsertion/deep folders | User confirms cold startup after card reinsertion, entry through all eight Hardware Test levels and Escape back to root without reset or display corruption. |
| Cardless startup | With batteries removed and mainboard USB-C supplied, user confirms readable shell, KEYBOARD READY, SD NOT READY and F1 entry/exit. USB confirms no boot fault/safe mode and stable idle telemetry. |

## Captures

`build/stage1-keyboard-round1-COM11.log` contains 180 seconds of capture,
including multiple idle resource reports. Shell stack low-water free=10,208,
heap/minimum free=27,224, keyboard stack free=2,736 to 2,744 bytes. Diagnostic
entry/exit peak dispatch measurements include 421,496 and 451,288 us; a repeat
interval maximum was 37,871 us. Idle intervals report zero. These are measured
values, not proof of responsiveness under app/network load.

`build/stage1-shell-round2-COM11.log` continues the shell tests. Its first
resource interval reported a 657,271 us dispatch maximum during prior search/
navigation activity. Repeated full-screen drawing performance needs observation;
do not silently label these timings an interactive-latency acceptance pass.

Mainboard revision, SD make/capacity and complete power-mode details still need
recording. Do not enable general native launch based on these partial results.

## Settings correction and regression tests

The original Settings screen synchronously saved on each adjustment and cleared
the entire LCD on each redraw. User confirmed the excessive flicker; round 2
USB capture recorded dispatch maxima of 17,693,378 and 17,441,291 us during
adjustments (queued-event latency, not a measured duration of one SD write).

The Settings list now caches ten displayed values/selection states, repaints
only changed value areas or selected rows, and invalidates the cache when
Diagnostics or subpages overwrite the screen. Live edits accumulate until
F5/Escape closes Settings, then the existing atomic storage path saves once.
Failures remain pending and show a launcher warning for retry. Date-entry and
other subpage rendering are separate; this does not claim every OS screen now
uses incremental painting.

New host regression checks cover unchanged/changed rows, shrinking values,
selection changes, screen restoration, 100 edits coalesced into one save,
unchanged exits, and save-failure/retry. All 98 Release host tests and standard
firmware stack/headroom checks pass. BIN=998,248 bytes; libc headroom=59,508
bytes (344 bytes below the LCD-only build; no framebuffer allocation).
`build/stage1-settings-redraw-COM11.log` confirms sequence 96 -> one save at 97;
the user confirms smooth display/controls and retained brightness after restart.
Sample report after the fix: shell free=10,496; heap/minimum=27,224;
keyboard stack free=2,744..2,776 bytes. The 470,371 us interval includes entry,
and 386,071 us includes save/exit; do not report either as a per-adjustment timing.

`build/stage1-idle-wake-COM11.log` captures the subsequent idle-wake test.
The previous serial capture terminated with an OS "operation canceled" error
during the intentional USB restart; a new capture was opened. User observation
establishes persistence, not an unrecorded second startup line.

## Caps Lock, function keys and App Storage

`build/stage1-caps-indicator-COM11.log` records the correct controller Caps Lock
state and actual F10 raw 0x90. Factory STM32 firmware remains unchanged.
The app SDK input policy now maps the green function labels for one-shot Shift;
old 0x8A is deliberately unmapped. All 98 host tests and all 22 rebuilt native
packages pass. The standard Release firmware passes critical Arm frame checks:
BIN=999,360 bytes, libc headroom=59,432 bytes. No framebuffer was introduced.

App Storage caches selection/page and footer state. Movement within a page
repaints two rows; crossing a page repaints the list and page number. Content
refresh and screen restoration invalidate the cache. Pin/unpin/defragment gates
remain locked. `build/stage1-storage-redraw-COM11.log` confirms normal startup,
shell stack free=10,496, heap/minimum=27,232, keyboard stack free=2,736..2,744.
User subsequently confirmed the requested selection/page-boundary visual test.

## Continued Stage 1 key sweep

`build/stage1-keyboard-rollover-COM11.log` records the user-requested ordinary
letter/digit sweep and overlapping Up/Right hold. All 36 requested codes occur,
with matching final releases. The factory stream includes 30 Up press reports
and 19 Right press reports during the hold; these are controller repeats, not
30/19 separate physical taps. Right releases at 598211 ms, Up at 598735 ms;
the subsequent resource interval has zero dispatch activity. Shell stack free
remains 10,496, heap/minimum 27,232, keyboard stack free 2,736..2,776 bytes.
Punctuation, full modifier combinations and the maximum rollover remain open.

## Global Favorites correction

The saved IDs persisted, but Favorites and Recent previously filtered only the
current directory's packages. The root has folders rather than Calculator, so
the favorite disappeared visually after boot. Saved collections now resolve IDs
through the existing bounded whole-tree identity audit, reusing the app-summary
buffer; All retains its browsed folder. Duplicate identities and incomplete
audits remain blocked. Grid favorites now have an orange asterisk like list view.

An actual-Catalog host test with an in-memory FatFs adapter and real generated
package covers saved-settings reload, nested discovery, unrelated folders,
empty IDs, bounded output, cross-folder duplicate IDs and unreadable subtrees.
All 99 host tests pass. Standard BIN=999,856 bytes (+496), libc headroom=59,432;
audit_directory Arm frame=656/768 bytes. New firmware was flashed with batteries
removed; user confirms saved favorite visible at root and Escape behavior.
`build/stage1-global-favorites-COM11.log` records input/resource activity:
initial shell stack free=10,472; heap/minimum=27,232. Battery voltage/current
have not been measured and battery-mode testing remains deferred.

## Card-absent test setup correction

First attempted cardless cold boot used only direct Pico USB with batteries
removed. User reports a black screen; USB reports keyboard failed, storage
failed, stable resource telemetry and no reboot loop. This does not establish
cardless display/keyboard behavior because the mainboard was not supplied from
USB-C. Requested mainboard USB-C power before restarting and repeating the
cardless test. Log: `build/stage1-card-absence-COM11.log`.
After the user connected mainboard USB-C, an explicit USB BOOTSEL transition
and return to the existing application produced a new startup with display,
keyboard and radio ready, storage failed, no application fault and no safe
mode. `watchdog_reboot=yes` followed this deliberate tool-driven reset; it is
not evidence of an unsolicited reset loop. User confirms readable screen,
KEYBOARD READY, SD NOT READY and working F1 entry/exit; USB captures the same.
The revised serial logger caught the Windows canceled-read exception, reopened
COM11 and retained this new startup in the same log, physically validating its
reconnect behavior.

## SD preparation and depth test

The 31,864,274,944-byte FAT32 removable volume was identified as G: in the card
reader. Existing apps/picoos/shared were backed up to
`build/hardware-card-backups/20261116-113814`. The Display + Input package
already matched the Stage 2 kit byte-for-byte. Added the unique-ID Loader Check
fixture and empty `apps/Hardware Test/Level 2/.../Level 8` directories. Verified
the copied fixture hash and unchanged settings.bin SHA-256
`DB6852B554555A3F4868616E4BBF6F19FDE627A6E7CB1D9388A836ECB590A244`.
No settings, shared data or existing app was replaced. User safely returned the
card with all power disconnected, then powered mainboard USB-C before Pico USB.
User confirms the full eight-level entry/exit sequence works without reset or
corruption. Capture: `build/stage1-deep-folders-COM11.log`.
After the depth walk, shell stack free=8,200 bytes; heap/minimum=27,232;
keyboard stack free=2,736..2,744. This is a measured bounded-depth shell result,
not acceptance of app/network load.

The remaining ordinary-key sweep captures comma, period, semicolon, apostrophe,
Space, Tab, Enter, Escape, Backspace, Delete (raw D4), Control (A5), Alt (A1)
and Caps Lock (C1), with releases. The subsequent capture includes all seven
top-row symbols (60, 2F, 5C, 2D, 3D, 5B, 5D) with releases, plus Shift A2
press/HOLD/release and a second tap/release. The first backtick was captured;
the former dim-wake policy suppressed its normal action, not physical scanning.
Source inspection found that Delete/Home/End/Break are not exposed by the
current public CalcKey mapping. Raw transport success does not mean those app
editing/navigation actions are implemented. Track that gap before accepting
complete app keyboard behavior; do not confuse it with a missing physical key.

## Illumination-only idle dimming

User explicitly requested that an unlit keyboard remain fully usable. Removed
the power model's consume flag, wake-key suppression latch and release argument;
the shell now applies lighting transitions without filtering input dispatch.
The first press, repeats, modifiers and release take their ordinary input path.
Updated power-model checks and all 99 Release tests pass. Standard Stage 1
BIN=999,808 bytes (-48), libc headroom=59,432, shell frame=1,024/2,048 bytes;
all Arm gates pass. Updated Stage 1 flashed; user confirms first-letter physical
retest passes, with A press/release in `build/stage1-wake-delivery-COM11.log`.
Earlier wake-only acceptance is
historical and explicitly superseded, not evidence for the new behavior.

## Review for restricted native tests

The USB-powered configuration now passes physical display, ordinary-key/raw
modifier transport, repeat/release, Settings/save/dimming, nested SD folders,
cardless handling, Favorites persistence/display and locked-launch checks.
Proceed only with the exact two-package Stage 2 allowlist on this configuration,
keeping the successful Stage 1 UF2 for recovery. This is not general firmware
readiness: battery/charging acceptance, mainboard marking/photos, full app-input
semantics (including the known Delete/Home/End gap), native lifecycle/recovery
and network/peripheral integration remain open. No custom STM32 or Plus test.
