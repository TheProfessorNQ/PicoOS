> Historical snapshot archived 2026-11-20. Earlier pending/current statements may be superseded; use [FIRMWARE_READINESS.md](FIRMWARE_READINESS.md) for the current state.

# Firmware Readiness Gates

**2026-11-20 DHCP timing follow-up:** delayed ACKs no longer extend address
leases. Four focused host suites pass, including actual resident backend
renewal/session preservation, expiry/NAK/link-loss cleanup and reacquisition.
EverydayFF0AB3EA is installed/promoted; build guards, preserved app flash,
startup and CLOCK pass. Physical Ethernet DHCP-router acceptance remains open.
SMB/printing stay enabled. See [evidence](../proofs/DHCP_LIFECYCLE_2026-11-20.md).

**2026-11-20 SMB/printing enabled:** raw4096-byte enumeration and bounded
sequential continuation fix the previous panic/paging blockers. Combined160A1BA4
passes all9 size/name round trips through2MiB, conflict/cancel and both-direction
Wi-Fi-loss recovery with independent PC verification. Post-SMB print capture,
Shared and CLOCK pass. EverydayF959C76A is installed/promoted with both services
enabled; native picker-driven SMB export/import and reference print capture
pass on that image. App flash and saved printer/selector bytes are preserved.
Initial libc49,856; SDK stack/scratch checks pass. No new paper-print claim,
other-NAS guarantee or closure of unrelated Bluetooth/PSRAM/BOOTP/HID/DHCP gates.
The user authorizes total OS allocation beyond 1.25 MiB when needed; the old
flash allowance is not a blocker. See [current evidence](../proofs/SMB_BOUNDED_2026-11-20.md).

**2026-11-19 BOOTP/USB keyboard update:** Ethernet UDP ownership and composite
USB keyboard output are implemented with two native apps (ABI0.22). Focused host
protocol, lifecycle, UI and coexistence checks and standard-board firmware/native
build gates pass. Windows recognizes HID keyboard, CDC COM11 and reset interfaces;
USB package transfers work. Physical typing/release acceptance in a prepared
editor and a real BOOTP target assignment remain pending. These do not close
the unrelated existing release gates. See [feature checklist](BOOTP_AND_USB_KEYBOARD.md).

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

“Firmware ready” means more than producing a UF2. This checklist defines the
point at which the device firmware is ready for general use. Application
development and host testing can proceed while physical gates remain open.

**Scope as of 2026-11-15:** these release gates apply to the standard Raspberry
Pi Pico 2 W. Pimoroni Pico Plus 2 W development and validation are deferred until
the user resumes that target. Historical dual-target results below are retained
as evidence; unfinished Plus work does not block standard-board acceptance.

## Current state

### Active acceptance summary (2026-11-19)

The restricted resident `wired` mode now exists for actual-shell SSH acceptance,
with W5500 TCP, radio held off, no fallback and no PSRAM app provider. Build
and seven targeted host suites pass. Actual shell reports module ready/link up
with IP192.168.2.237 and radio disabled; existing SSH package launches and exits
successfully. User confirms shop-LAN SSH through W5500 to the Raspberry Pi
and successful CEC TV power-on: that end-to-end command checkpoint passes.
Ordinary wired admission is unchanged. See `W5500_RESIDENT_TEST.md`.

Isolated W5500 direct Ethernet now passes two consecutive 65,537-byte
bidirectional pattern exchanges after correcting diagnostic TCP lifetime and
waiting for stable PHY link. Earlier timeouts/link-down and slow reset settling
remain documented; no general resident unlock. Load voltage and shared-PSRAM
acceptance are pending. See `../proofs/W5500_PICOCALC_TCP_2026-11-19.md`.

W5500 isolated PicoCalc/J703 SPI and GP28 reset now pass on the user's adapter
at 100 kHz and approximately 987 kHz using the actual aligned HAL. This is a
separate USB-only diagnostic with Ethernet disconnected and PSRAM deselected.
The later isolated TCP checkpoint above extends that initial result; load
voltage, resident coexistence and production admission remain pending.
See `../proofs/w5500-picocalc/README.md`.

Historical 2026-11-19 combined attempt (superseded by the pass above): firmware with
printing and SMB enabled completes eight verified transfer cases, then panics
while enumerating an 86-entry SMB directory. The upstream cached-directory API
is unbounded beneath the sorted-page adapter; memory pressure is suspected,
not confirmed by a detailed panic trace. The full matrix did not pass. PC-only
print integrity/failure/recovery, Shared and Wi-Fi/NTP checks pass separately.
Full current app admission also exceeds the combined engineering flash budget
by 2244 B; a smaller diagnostic table fits but is not a release replacement.
See ../proofs/COMBINED_SERVICES_2026-11-19.md. Fix bounded enumeration and repeat
acceptance before enabling production file exchange; preserve existing test data.

Wi-Fi setup: eight saved profiles and resident GUI are implemented in
remote38F321E8 / nonremote4859DC1F / ordinaryB6AAA020. Host140/140 plus seven
affected suites after scan extension; actual Calc
multi-profile restart/edit/delete, unavailable-profile fallback and off/on pass.
Existing work network preserved. No flash-budget/ABI change or feature unlock.
Add now scans nearby networks, pre-fills SSID and offers Save + connect. Real
scan found4 networks; saved-network reuse/reconnect and leaving an active scan
pass. User accepts masked-editor redraw and the physical scan/selection UI.
Successful joins at a second real network remain pending. Exact sizes/evidence: WIFI_SETUP.md and
../proofs/WIFI_PROFILES_2026-11-19.md. This supersedes older single-network setup
instructions and does not close unrelated acceptance gates.

Launcher-layout update: restricted storage remote4503143D / nonremoteF95ED650
adds20 root-path aliases for the same exact everyday packages and placements
(55 total entries). No firmware logic, ABI, service gate or app binary changed.
Build stack/flash safety gates pass; remote BIN1075816/libc49372, nonremote
BIN1072512/libc50964. Installed-image readback preserves all app flash. Ordinary
production image unchanged. See LAUNCHER_LAYOUT.md for user-selected placement;
this does not establish general release readiness.

Previous restricted storage remote5FA2A012 / nonremoteE660EB78 admits TCP0.2.2.
It fixes packet-dependent transcript prefix/direction/line grouping, with a
failing-before/passing-after regression, five related host suites and native/
firmware gates. Actual Calc controlled Wi-Fi fragmented response/EOF/reconnect
passes. Resident budgets unchanged from529F8519; all app flash preserved.
User's intermittent delayed M0 reply remains unresolved; do not close it based
on successful retries or this distinct rendering correction. See
../proofs/TCP_DELAY_2026-11-19.md. Production gates unchanged.

Startup recovery observation: after battery-only TCP/SSH use, removal of
batteries and USB reconnection (mainboard USB-C first), user saw only Settings. Power-button cycling
did not restore apps; disconnecting/reconnecting both USB cables did. Failed
boot telemetry was not captured. The one-shot mount and immutable startup
bindings are now replaced with bounded initial retries, idle late admission,
service restoration and initial-catalog rescans. Host139/139 and an actual Calc
five-failure injected startup pass: settings/apps/USB/files/resources/Wi-Fi/TCP
recover without reboot. Original electrical cause and exact failed SD/catalog
operation remain unproven. User passed normal-image cold USB startup with
batteries out, mainboard USB-C first: folders and arrows worked before Pico
USB reconnection. Startup-recovery checkpoint accepted; this does not close
other production gates or establish the original electrical cause.
See ../proofs/SD_STARTUP_RECOVERY_2026-11-19.md.

**SD recovery base: restricted storage remote UI 529F8519.** Matching nonremote
2E1D68F6; ordinary locked image295FC6DB also builds. Remote resident BIN
1,074,792 B/libc49,372 B; nonremote1,071,496 B/libc50,964 B. No production
feature gate changes, no app ABI/package changes, no injected failure in these
images. The injected proof image is kept separately and must not be distributed
as the normal firmware.

**Previous installed test image: restricted storage remote UI 11A292EC.**
Matching nonremote77AB47B6. Exact Thermal Adjust0.4.0 admission replaces0.3.0
after human testing found lost nominal drafts and undesired nominal-based
corrections. Host/model UI, native package/stack and both firmware gates pass;
startup clean, all app flash and Thermal settings bytes preserved. Resident
sizes unchanged. User passed physical nominal preservation, corrected values,
deviation and no-whole-screen-flicker recheck; see
../proofs/THERMAL_CORRECTION_2026-11-19.md. No production gate is closed by this.

**Previous test image: restricted storage remote UI 14E4C7BD.**
Matching nonremote6E8F2B36, unchanged resident sizes and margins below. Exact
admission now includes Grind Tracker0.6.0 with corrected theoretical corners,
average initial projection and actual Quick Points. Host model/UI, native
package/stack and actual-Calc workflows pass; user's block records and all
app flash preserved. See ../proofs/GRIND_QUICK_2026-11-19.md. No production
feature gate changes. User has since accepted Quick Points physical typing,
layout changes, reverse focus, redraw and cancel behavior.

**Previous app-migration image: restricted storage remote UI E65BCB7F.**
BIN 1,076,832 B/libc 49,392 B; matching nonremote 5C348042 is
1,073,744 B/libc 50,984 B. Exact 35-entry admission adds Thermal Adjust 0.3.0,
Gage Worksheet 0.3.0 and Grinding Tracker 0.5.0. Their recorded local UI,
edit/cancel and clean-exit workflows pass on the Calc; 138 host tests and native
package/stack gates pass. All app flash including Calculator Slot2 is unchanged.
Thermal settings hash is unchanged; disposable Gage/Grinding records removed.
Slider 0.4.5 appearance is user-accepted and unchanged. Device at launcher.
Physical flicker review of the three migrated apps remains pending; settled
captures do not prove it. Gage network progress has host coverage, not live
transport acceptance on this storage route. Universal Remote remains excluded.
Ordinary production image was not rebuilt in this batch. No general-release claim.

**Earlier file-exchange acceptance image: remote UI870F33A7.**
BIN1084240/libc49344; nonremote965A69EE is1081136/libc50936. CLOCK and
Wi-Fi/NTP recovery pass; real picker-driven SD/SMB provider switching, rooted
listing, paging,4097-byte/empty/2097153-byte imports, F10 cancellation cleanup
and subsequent import pass, with independent content hashes. Six relevant host
suites pass. Existing Calculator pin/settings and user note are preserved.
The user reported a black/frozen display around the firmware transition and
power-cycled; timing/cause remains unresolved despite clean later diagnostics
and workflows. Do not erase this observation or claim a general release.
Evidence: `../proofs/UNATTENDED_2026-11-19.md` morning continuation.

**Preserved storage test image: restricted storage remote UI7516449A.**
SSH0.3.2 actual Wi-Fi login/trust/UTF-8/PTY/scrollback/peer close/reconnect/F10 and
cached reopen pass; host backpressure/rekey stress now passes. Large transient
launch now reports completed I/O to the watchdog and bounds erase chunks;
fresh SSH installation no longer resets. Character Map0.3.0 is admitted and
passes actual category/page/Backspace/restoration captures. Shared SymbolGrid
owns cell damage; Notepad's updated popup restores the exact previous image.
Final host135/135 plus screenshot decoder10/10 pass. BIN1076344/libc49392;
full flash readback preserves Calculator Slot2 and all app flash. Ordinary
standard firmware excludes remote hooks and passes its gates. Non-remote
storage counterpart7FCC188C is rebuilt. Evidence:
`../proofs/UNATTENDED_2026-11-19.md`; remaining queue `UNATTENDED_TEST_PLAN.md`.
These are restricted Wi-Fi/storage/UI results, not a general-release assertion.
Physical flicker, counterpart-dependent services, accessories and controller
recovery/integration remain distinct gates. The paragraphs below are historical.

**Earlier test image: restricted storage remote UI 7E318550.** Actual
LCD controller captures and injected key taps pass native Controls/Slider and
TCP Wi-Fi acceptance without human assistance. BIN1076104/libc49392; ordinary
standard build excludes these hooks and passes its gates. Full flash readback
verified and app flash preserved. F10 exits both apps status0/app0, final shell
free5824/heap24024. Captures do not prove visible flicker, physical input or
backlight behavior. Extended SSH stress exposes unresolved rekey/bulk-transfer
stalls although its baseline passes. See `../proofs/REMOTE_UI_2026-11-18.md`.

**Previous non-remote candidate: restricted storage C581FFDF.** Controls Demo0.4.0
adds Slider with Left/Right/None readout and configurable tick count. The SDK
owns fine thumb/fill/value damage; host pixel/overlay tests and focused5/5 pass.
SSH0.3.1/TCP0.2.1 and Controls0.4.0 are uploaded, hash-verified and admitted by
exact seals. Flash/load/readback passed and app-flash bytes beyond0x120000 are
unchanged; Calculator's Slot2 pin is preserved. Startup reports all four
devices ready, fault0/no safe mode. Physical slider visuals and integrated
terminal session/memory acceptance are still pending. No Plus build, ABI
change, accessory activation or broad native-launch unlock is included.
Evidence: `../proofs/SLIDER_TERMINALS_2026-11-18.md`.

**Evening unattended follow-up:** the permanent-input-loss path after a failed
first probe is corrected. Probe/worker creation now retries once per second;
probing reads the non-consuming ID register. Restricted B0328A1C physically
injects three failures, then logs ready=yes/worker=yes and Caps Lock state,
without human input or another reset. This proves the recovery branch, not the
electrical cause of the earlier failed probe. Restored non-injected storage
134DA325 boots with all devices ready, fault0/no safe mode. Host132/132 pass;
414 torn pinned-store and102 interrupted-defrag recovery cases pass. The later
restricted USB mask change passes both affected host suites. Thirty-three named
native file/resource/loader launches return status0/app0, heap24024 unchanged,
minimum free shell stack4792. USB upload/download, five interrupted-client cases
and hash-checked cleanup pass. Read-only USB now repaints only the catalog footer;
visual confirmation and a short physical-key check on the final image remain.
Controlled physical flash power interruption remains open. See
`../proofs/UNATTENDED_HARDWARE_2026-11-18.md` for exact scope and preservation.

**Pin failure follow-up:** Calculator multi-unit pin rebooted on storage5BBFAF21;
keyboard input unavailable afterward although USB telemetry continued. The
original reset was not captured. Full post-failure flash backup verified.
Pin maintenance progress/watchdog omission is corrected in043B9A88, with host
four-unit install/reuse/failure regressions passing and verified installation.
Startup reports devices ready, no fault/safe mode. Corrected four-unit Calculator
pin physically succeeds: PIN INSTALLED, USB result0/store0 in12544ms, no restart;
shell minimum free stack2800 bytes. Two subsequent Calculator PINNED-XIP runs
return status0/app0; user confirms arithmetic14 and both F10 exits. Same-version
pin reuse also passes: ALREADY CURRENT, USB result0/store1 in7024ms, no restart.
Restart persistence also passes: Slot1 retained, arithmetic14/F10 successful,
USB PINNED-XIP/cache2 returned status0/app0, settings143. Unpin/fallback XIP also
passes. Four-unit overlapping defrag moves Calculator from0x101d0000 to0x101c0000
while keeping logical Slot2, followed by successful PINNED-XIP arithmetic14/F10
and return status0/app0/settings145. Minimum free shell stack2784 bytes.
The failed first-probe path now has the bounded recovery and injected-failure
evidence above; an ordinary successful reboot alone was not treated as a fix.

Changed-package refresh has a prepared route in storage822D3945: Pin Update
Check0.1.0/0.2.0 use the same identity, different executable bytes, and one/two
allocation units. Host tests cover stale-pin avoidance, explicit growth,
relocation and preservation of a neighboring four-unit pin. The base package
was uploaded and matching firmware verified with a clean startup. Physical
refresh acceptance now passes: base PINNED-XIP, changed SD package uses XIP,
explicit refresh grows Slot1 to128K, updated PINNED-XIP and neighboring
Calculator both return successfully. Disposable pin removed by user and package
backed up/hash-matched before USB removal. See FEATURE_VALIDATION.md.
The first transient install reported1304 bytes of spare shell stack. Installation
and final verification frames are now separated, retaining the same integrity
checks; host and standard cross-build checks pass. On storage D93FA1A3, a fresh
Loader Check transient install (XIP/cache0) returns status0/app0; user confirms
normal return. Minimum free shell stack is4536 bytes, heap24024 unchanged.
This confirms the corrected install path's margin on hardware; the fixture is
smaller than the earlier Pin Update Check, not an identical workload comparison.

Last-unit acceptance route is now implemented in storage A897DCDC: optional
31-unit filler and one-unit edge fixtures, exact pinned-only seals, final-page
entry/final-word relocated read, and prepared address logging. Actual Loader
host checks cover final-unit placement and full-area no-space without mutation.
Standard builds and verified device startup pass. Physical pin/edge execution
now passes: readback verifies units5-35 filler and unit36 edge; Calculator bytes
are unchanged. Edge executes at0x103ffff1, reads the final word, and returns
status0/app0 (settings151). Full-area rejection also passes: Resource Check pin
returns no_space without restart; Edge and Calculator then run from their pins
and return successfully (settings152/153, user arithmetic14/F10 confirmed).
Disposable pins and SD packages are removed, preserving Calculator Slot2;
both packages were downloaded/hash-verified before removal. User found OTHER APP
labels during cleanup: pin names depended on the current launcher page. A compact
whole-tree name resolver now replaces that lookup, with host coverage for29 names,
off-page IDs, missing/duplicate packages and incomplete scans. Hardware label
acceptance on corrected23C937CF passes: Calculator name visible from root and
Diagnostics, disposable slots empty, no flicker/restart; shell minimum free7944
and heap24024. User remains in App Storage at this checkpoint.
See FEATURE_VALIDATION.md. Controlled interruption remains separate.

The chronological notes and original gate descriptions below include earlier
pending states. Use the linked evidence and this summary for current status:

| Area | Verified on standard PicoCalc | Still open |
|---|---|---|
| Display/input/launcher | Readable LCD, arrows, editing-only Backspace, repeat/release, sticky modifiers, Caps indicator, folders/favorites, dim/wake and settings persistence; 13-app list paging, full-folder search, details, view switching, opening from Favorites, flicker-free grid/list favorite markers, clean Favorite removal, Recent population/persistence and two-app ordering/deduplication passed; mainboard USB-C-only and battery-only startup/navigation passed, including battery-only app input/F10 and 95 PCT BAT telemetry; mainboard USB-C connection changes to 95 PCT CHG and unplug returns to BAT without restart or lost responsiveness (2026-11-18, 76BA2C99) | Intermittent earlier startup needs a documented disposition beyond these successful starts; battery runtime/charging accuracy not measured |
| Native execution/recovery | SRAM/XIP alternation, package resources, private files, F10 cleanup, deliberate fault and watchdog safe mode | General app catalog acceptance and remaining flash interruption/geometry checks |
| Controls | Partial redraw, text entry, DataGrid commit/cancel/scroll, ListBox/ComboBox, image; finer checkbox-only repaint, Alt+Tab, TextBox insertion/Delete/Backspace/caret repaint and ListBox bidirectional scrolling with progress/status updates , ComboBox popup restoration and finer DataGrid cell edits/vertical scrolling with stable headings/frame, horizontal alignment, page return and F10 exit/reopen physically passed on 2026-11-18 (18BCAD3C / Controls Demo 0.3.2) | TextArea fine-damage/scroll acceptance; ordinary app visual checks as apps are enabled |
| Managed flash | Pin/unpin/current-pin detection, basic defrag, relocated small pin after restart; four-unit Calculator installation/reuse/execution/restart persistence/removal and overlapping defrag with successful relocated execution; changed-package stale-pin avoidance and explicit one-to-two-unit refresh with intact neighboring Calculator; corrected transient-install stack margin4536 bytes on fresh Loader Check install; last-unit placement/readback and final-page execution with final-word read; full persistent-area rejection and successful Edge/Calculator execution afterward; disposable fixture cleanup and cross-folder pin names | Controlled interruption |
| Printing/PDF | Saved profiles/default, physical PostScript and later PDF pages, native print action, captured exact-byte transport/recovery | Disposition of original unreproduced PDF1177 failure and final combined acceptance |
| Shared/SMB | Saved/rooted profiles, persistence, provider switching, sorted browsing, nine size/name round trips, conflict/cancellation checks, both-direction Wi-Fi interruption recovery, invalid-account denial/recovery, final combined86AE5CA3 image regression | Intermittent connect delay/timeout disposition; other server/media-loss cases |
| Bluetooth/accessories/custom STM32 | Separate earlier lab/build evidence only | Remain gated; not prerequisites for using unrelated tested services |
| Mainboard serial PSRAM | Isolated standard Pico2W full8MiB/two-pattern integrity, Escape/F10 cancellation, complete reuse, reset denial and two60s idle-retention holds PASS on2026-11-18 after timeout-race correction; ID0d5d5332 | ABI0.21 and restricted isolated admission implemented. Longer environmental soak, electrical timing/rails and shared-bus acceptance remain pending; dormant aligned W5500 binding does not enable sharing. See proofs/PSRAM_HARDWARE_2026-11-18.md, MAINBOARD_PSRAM_PLAN.md and PSRAM_TEST.md. Ordinary firmware keeps all profiles unadmitted. |

Calculator graph acceptance (2026-11-18): function focus, plot pan/zoom,
Trace coordinates/crosshair and the corrected numbers-only coordinate repaint
passed physical checks. The subsequent anchored arrow stepping and shorter
coordinate display also passed the zero/seven-steps-out-and-back check. Window
rejects invalid bounds on Apply; Table values, Start minus/plus and alignment
passed. Horizontal Table scrolling was reported slow/flickery; the shared
DataGrid cell-by-cell horizontal repaint fix passes host checks and Calculator
Table physical retesting (DFE59267 / 1AF800AA). Editable Controls Demo70448F81
also passes Notes save/cancel, horizontal alignment/clean repaint and F10 exit.
This does not complete the remaining
Calculator/window/table/statistics or general app acceptance gates.

Notepad453F77CC/storage5BBFAF21 (2026-11-18): immediate text entry, spaces versus
Enter, Backspace, popup-covered text restoration/± insertion, save/New/reload,
wrapping and insertion-driven scroll with local repaint, unsaved-Load warning
and confirmed discard, F10 exit passed visually. Independent USB readback of
hw-notes.txt confirms19 valid UTF-8 bytes and three intended lines including ±.
Full physical bidirectional long-document scroll remains unconfirmed; automated
scroll/pixel-restoration tests pass. Fresh-session reload and ordinary Escape
exit also passed physically. Further app/export cases remain separate checks.

SMB interruption evidence: `../proofs/SMB_PICOCALC_2026-11-17.md`. The repeated
failure was localized to server rejection of staging unlink as busy (-26,
ETXTBSY) after the old TCP session timed out. Zero-linger session teardown now
passes repeated upload and download recovery tests, with independent hashes.
The earlier failure remains recorded as history. No production gates were enabled.

2026-11-17 human review: model-first printer names and saved default pass, but
physical paper output FAILS. The Brother prints "Unsupported PDF data: 1177",
PDF command fragments and blank pages. Acknowledged TCP delivery is not printer
rendering acceptance. This describes the initial failure, not the later retests;
see `../proofs/PRINT_FAILURE_2026-11-17.md`.

Later the same morning: read-only interpreter discovery adds the Brother's
PostScript support; both device and Windows discovery verify it. PC capture
matches the host PostScript reference, and the user confirms the actual
PostScript diagnostic page looks identical to the reference. This is a
PostScript appearance PASS on this printer, not a resolution of PDF1177.
The user also confirms the native PDF Maker Print button produces the correct
PostScript report. Its severe main/progress-page flicker is documented; user
declined polish for this fixed-report testing fixture. These checks do not
close all printer formats or the remaining release gates.

Controlled PDF retests subsequently PASS: minimal PDF and the unchanged original
captured PDF each print one correct sheet from the PC; the user also confirms
the current Calc's 16,644-byte diagnostic PDF prints correctly. No PDF writer,
transport or firmware changed during this comparison. Historical error1177 is
unexplained and not currently reproducible, not a proven repaired defect.
Post-print shell/network stack margins and scheduler heap remain healthy.
Live SMB acceptance is partial: saved login/reconnection, nested and sorted
paged browsing, 16-byte export/import, and 0-, 65,537- and 2,097,153-byte imports
pass on the standard PicoCalc. Independent USB downloads match source hashes.
The large transfer completes in 18.216 seconds with app=0 and healthy memory
margins after correcting the diagnostic's missing input/watchdog servicing.
Escape cancellation during live import also passes, including incomplete-file
cleanup and unchanged server source. Earlier intermittent timeouts remain
unexplained; F10 cancellation and immediate large-import recovery now pass,
but the remaining failure/size/name/profile matrix
are still pending. File Shares
partial redraw passes human review. See `../proofs/SMB_PICOCALC_2026-11-17.md`.

Both saved profiles (one with a restricted root) survive reboot and pass
switching/rooted-picker checks. Shared-to-SMB and SMB-to-Shared sessions pass
with independently verified files. Explicit idle Wi-Fi recovery followed by a
fresh SMB export also passes. This does not close larger-export, name/conflict,
mid-transfer-disconnection or intermittent-open-timeout coverage.

Overnight network recovery and controlled transport checks now pass on the
standard PicoCalc. Wi-Fi reconnects and receives fresh NTP while a native app
task is active; printer/TCP tests prove exact bytes, reset failure, bounded stall
and successful retry without extra paper. Real SD Shared import/export,
existing-file preservation and partial-cancel cleanup also pass through the
worker, with independently downloaded matching hashes. These close backend
checks, not human picker/page acceptance or live NAS gates. Evidence and the
diagnostic watchdog failure/correction are in
`../proofs/NETWORK_RECOVERY_2026-11-17.md`.

Live timezone handling is corrected and checked: offset-only changes preserve
UTC/source quality; queued network updates use the current offset. The emulator
honors its saved offset, and both display negative half-hour values correctly.
The restricted CLOCK diagnostic passes on the actual standard PicoCalc with
network source flags retained and -05:00 restored. Host fault tests also verify
that a clock-sync failure does not hide a live Wi-Fi link. These checks do not
close Wi-Fi disconnect/reconnect or human UI acceptance gates. See
`../proofs/CLOCK_TIMEZONE_2026-11-16.md`.

Unattended integrated checks now prove native PDF creation and 48 recorded
PDF/file/resource/XIP launches across test cycles; resident print
service cancellation at zero bytes followed by a completed 16,644-byte job to
the saved Brother default. Paper appearance and PDF Maker's physical Print
button/native-task job remain unverified. See
`../proofs/UNATTENDED_HARDWARE_2026-11-16.md`. The duplicate PDF Maker test-kit
path is corrected; identity blocking worked. Validator frame is 3,488 bytes
(was 7,264), with a new build gate and 5,008-byte final measured free shell margin.

PFT1 USB SD file transfer is implemented and physically checked on standard
Pico 2 W/PicoCalc: list, upload/download, package validation, checksum rejection,
cancel/disconnect preservation and controlled incomplete-upload restart. Full
4 MiB checksum upload/download passes after fixing repeated FAT traversal;
the final large upload also closes cleanly after the long-command idle-timeout
fix. Host tests still cover interruption/failure injection. No app ABI change. See
`USB_FILE_TRANSFER.md` and `../proofs/USB_FILE_TRANSFER_2026-11-16.md` for limits
and remaining destructive/full-media tests. This does not close other gates.

Restricted integrated printer discovery now saves two real profiles on the
standard Pico 2 W/PicoCalc, including successful raw-port/IPP probes. First
scan panicked because the lwIP timer pool omitted SNTP's required extra timer;
the shared configuration and compile-time guard now correct that allocation.
Follow-up added bounded query retry/unicast preference after empty scans.
Two printer profiles and the Brother default survive restart (USB catalog
download verified). Local PDF and one integrated resident-service job now pass;
paper appearance, remaining expected devices and the full resilience matrix
remain open; see `../proofs/PRINTING_PICOCALC_2026-11-16.md`.

Physical Resource Check initially returned INCOMPATIBLE_ABI on 2026-11-16:
the restricted launcher omitted per-app resource binding and private-files
initialization. A scoped launch session now attaches both before entry and
cleans up on setup failure, early rejection and normal return. Host regression
and standard-target cross-build checks pass. Corrected Resource Check and Files
Check each pass twice on hardware (local SD; Wi-Fi down on this boot). Controls
packaged Image rendering/edit stability/exit also pass. The persistent-storage
matrix is still pending; see
`../proofs/STORAGE_HARDWARE_2026-11-16.md`.

Restricted physical checks on 2026-11-16 now pass for SRAM/XIP fixture loading,
cache reuse across restart, original/update/original installation with Wi-Fi
connected, and deliberate app UsageFault/watchdog recovery with safe-mode
blocking. See `../proofs/STAGE2_HARDWARE_2026-11-16.md`. This is fixture-scoped
evidence: feature matrices, general app acceptance and an intermittent cold-start
failure remain open, alongside the gates below. The later live UTC-offset fix
and unattended network checks are recorded above.

First integrated boot on 2026-11-16 exposed an LCD CS timing defect, now corrected
and physically verified with RGB pixel readback and user-visible diagnostic
text/colors. Corrected Stage 1 is running on the standard Pico 2 W at COM11 and
reports display, keyboard, radio and SD ready. Full Stage 1 acceptance remains
in progress; see `LCD_DIAGNOSTIC.md` for evidence and limits.

Routine builds produce a UF2 for the standard Pico 2 W. The separate Pimoroni
Pico Plus 2 W configuration is retained but deferred. The firmware includes native
PicoCalc drivers, an icon-grid launcher, folders, package details, settings storage,
application-scoped files, wall-clock support, a streaming `.capp` validator,
power-safe managed-XIP installation, application-memory setup, an Arm launch
trampoline, and fault/safe-mode recovery. Physical application invocation is
intentionally disabled in ordinary firmware until the physical gates pass.
The user's PicoCalc has arrived; restricted Stage 2 and recovery images enable
only their exact allowlisted fixtures after the preceding checks pass.

The host pipeline compiles each reference application both as a simulator DLL
and as a real RP2350 ELF/`.capp`. Host tests exercise both package validators,
the loader and cache state machines, interrupted writes, ABI compatibility,
application lifecycle, scoped files, settings, clock semantics, and launcher
models. These are strong implementation proofs, but they do not substitute for
the physical and native-execution gates below.

Read `PREHARDWARE_AUDIT.md` before summarizing readiness. It identifies missing
implementation separately from physical acceptance, particularly for the
replacement STM32 firmware, Bluetooth and IR. Restricted storage, printing,
file-exchange and combined test builds are now reproducible through
`scripts/stage2-kit.ps1 -Feature <mode>`; use `FEATURE_VALIDATION.md` after core
and recovery tests. Ordinary firmware remains gated. Preparing these builds
does not close a hardware acceptance gate.

The separate PicoCalc STM32 keyboard/power-controller project has also begun.
Its portable protocol codec and deterministic behavior model are host-tested,
the pinned untouched ClockworkPi controller source rebuilds reproducibly, and
both a non-flashable full-logic proof and a restricted diagnostic-only scaffold
cross-compile within the F103R8 flash/SRAM limits. The diagnostic profile has
no route to enable outputs and rejects state-changing commands before dispatch.
The duplicate-safe RP client and dormant I2C callback cross-build in
both RP2350 images but are not selected. Protocol 1.1 now requires a harmless
nonce-echoed session sync before ordinary traffic, so an RP restart cannot
collide with the controller's remembered transaction. No custom STM32 image is enabled or
flashed. Factory-image backup/restore, device adapters, and the complete
controller physical regression matrix remain pending. The PA8 LCD / PC8
keyboard backlight adapter now has host peripheral-fixture tests and a separate
real-core compile/link proof. It remains disabled and is not an integrated
controller image or a physical brightness/power validation; see
`docs/STM32_FIRMWARE_PLAN.md`.

The shared controller-logic self-test also passes as real Arm code on a loose
standard Pico 2 W: COM10 reported all ten groups passing, one intentional
duplicate replay, and one intentional keyboard-overflow recovery. This is useful
RP2350 execution evidence, but it does not exercise the PicoCalc STM32, private
I2C link, keyboard matrix, PMU, LSE/RTC, rails, or backlights and therefore does
not close the physical controller gate.

Generic Bluetooth architecture and its first implementation proofs now exist.
Production firmware contains a dormant OS manager and target/alias Settings UI,
but its activation gate is false and it exposes no Bluetooth capability. The
pinned Pico SDK BTstack revision also cross-builds as an isolated dual-mode Classic/LE radio lab for both compute-
module targets. Its SDK persistence is forced into PicoOS's reserved
`0x00130000..0x00131FFF` two-bank region rather than BTstack's unsafe default
near the physical end of flash. The standalone Release lab measures 440,660
text bytes and 56,156 BSS bytes on standard Pico 2 W, and 441,260 text bytes and
56,164 BSS bytes on Plus. These are whole standalone-image measurements, not an
additive resident-PicoOS cost. A host-tested allocation-free model now enforces
16 scan rows, eight saved peers, one app session, privacy-identity deduplication,
generation-checked handles, explicit capacity/busy results, and lifecycle
cleanup. With the production FreeRTOS/libsmb2 route also linked, the Release
images measure 996,688/997,568 resident bytes after the 2026-11-15 review and remain below the
1,088 KiB engineering limit. The standalone standard Pico 2 W lab passed HCI
startup, and Windows independently found it through Classic inquiry and BLE
advertising. The Plus lab has only been cross-built. The production Bluetooth
ABI table and capability remain gated.

The 2026-11-15 inspection corrected shell/journal/deep-folder stack overflows
and added compiler-frame and linker-headroom build checks. Permanent shell
state now has resident storage; the 192 KiB app arena is unchanged. The
scheduler heap is 48 KiB and temporary printer-discovery scratch is released
after each scan. Ordinary standard/Plus images have 59,852/59,844 bytes of
initial libc allocation headroom. These are compiler/linker measurements,
not physical low-water results. Repeat runtime resource acceptance with these
images; see `proofs/PROJECT_REVIEW_2026-11-15.md` and `RTOS_PLAN.md`.

## Required gates

1. **Reproducible build — complete**
   - A clean Windows machine can install pinned dependencies and produce the
     same host tools and standard Pico 2 W UF2.
2. **Physical hardware bring-up — pending**
   - Results are recorded separately for each compute-module target tested.
   - LCD initialization, orientation, colors, and drawing verified.
   - Keyboard press/hold/release, backlight, and battery state verified.
   - FAT32 SD mount and directory reads verified.
3. **Package and ABI contract — implemented; physical validation pending**
   - The exact `.capp` v0 candidate and Calc ABI 0.21 are implemented, tested,
     and versioned, but deliberately remain provisional.
   - Generic Bluetooth remains pre-ABI and physically gated. The dependency,
     ownership/security design, reserved bond sectors, dual-target standalone
     lab cross-build, fixed-memory peer/session model, dormant production
     manager, and target/alias Settings UI are implemented. Radio startup,
     external Classic/LE visibility, and resident-manager discovery passed on
     the spare standard Pico 2 W. Outbound LE pairing consent, bond-backed
     aliases, rename, and Forget cross-build. Plus radio testing, physical
     pairing and alias recovery, selected-host reconnect, Classic bonding,
     HID interoperability, GATT, RFCOMM, coexistence, power, and integrated
     PicoCalc tests remain pending. Standalone lab size must not be added directly to resident-shell
     size because their runtimes and CYW43/lwIP components overlap.
   - ABI 0.9's file-export and ABI 0.19's file-import contracts are implemented
     in the simulator and every ordinary device build. The OS-owned picker
     presents public SD `/shared` plus saved SMB profiles, keeps the provider
     path private, and publishes only a complete local file. The fixed eight-
     profile catalog, atomic device store, Settings editor, confined FatFs/SMB
     providers, 4 KiB copy engine, modal UI, API lifecycle, and foreground
     cleanup cross-build on both targets. One explicit activation gate keeps
     both API pointers null and both capabilities clear until physical
     SD/Wi-Fi/NAS authentication,
     conflict, interruption, reconnect, long/large-file, cleanup, UI, and
     runtime-headroom behavior pass their gates.
   - ABI 0.11's accessory-I/O and infrared contracts are simulator-implemented.
     Firmware cross-builds their fixed-memory state machines but advertises no
     endpoint or infrared capability. Candidate GP0 remains physically unclaimed
     until the transmitter board, connector, circuit, coexistence, range, and
     fail-dark tests pass; transmitter-only IR does not reserve GP28.
   - ABI 0.18's typed I2C/SPI extension is simulator-implemented with virtual
     devices and a conformance app. Both device HALs cross-build, but firmware
     advertises no bus endpoint until J703 electrical, recovery, conflict, and
     both-target physical tests pass.
   - ABI 0.12's bounded TCP client-stream contract, real Windows backend, and
     dormant resident W5500 device/backend path are implemented. Fake-chip
     tests cover SPI/register, buffer-wrap, state, timeout, cleanup, and fault
     behavior; both firmware targets retain and link the private PIO-SPI path.
     The resident F1/F2 wired diagnostic page, bounded settings load, status
     model, and single activation/exposure gate are implemented and host-tested.
     A separate original-RP2040 lab has now exercised the same project-owned
     W5500 register/TCP driver against a physical W5500 Lite: version probe,
     hard/software reset, static configuration, 16 KiB buffer, 100 Mb/s link,
     ICMP, TCP connect, exact 18-byte send/receive, and close all passed. This
     validates real W5500 silicon and the stream driver, not the production
     J703 PIO-SPI path, either RP2350 target, rail margin, SD coexistence, or
     lifecycle/resilience gates.
     Firmware correctly leaves the service pointer null and capability clear
     until the provisional WIZ850io profile passes settings, electrical,
     coexistence, lifecycle, and live-network validation.
     A separate standard-Pico-2-W lab has also exercised the production Wi-Fi
     `CalcTcpStreamApi` route against a controlled OpenSSH 10.0 server. The lab
     used the ABI 0.20 RP2350 TRNG provider through mbedTLS and pinned libssh2,
     verified the independently captured ECDSA P-256 host fingerprint,
     authenticated, allocated an xterm PTY, executed and verified a harmless
     command, and repeated the complete session ten times. This closes loose-
     Pico Wi-Fi/entropy/SSH integration evidence only; it is not the terminal
     app, W5500/J703/PicoCalc validation, rekey/long-session resilience, or a
     reason to enable any still-gated accessory service.
   - ABI 0.13's streamed document service is simulator-implemented and resident
     in both firmware targets. Host tests and PDF Maker prove bounded PDF 1.4
     generation, cleanup, and the public app contract. Physical SD writes and
     opening a result produced by a PicoCalc remain unverified; network printing
     is not yet advertised by device firmware. ABI 0.14's resident semantic
     print-job service, persistent manager, automatic multi-format renderer,
     staging cleanup, and raw-TCP backend are integrated and loopback-tested in
     the Windows simulator. Its bounded active-Wi-Fi mDNS/IPP scanner has also
     discovered the user's real printer, queried capabilities, confirmed port
     9100, and durably saved the default profile. The resident device now has
     the matching printer-settings renderer, atomic SD catalog, persistent-SD
     spooler, bounded raw-lwIP mDNS/IPP scanner, and acknowledgement-aware
     port-9100 transport. Those device routes cross-build behind one locked
     activation gate; the API pointer and capability remain absent until live
     production discovery, persistence, cancellation, failure, and resilience
     tests pass.
     The separate standard-Pico-2-W lab UF2 has now physically joined Wi-Fi and
     sent accepted PDF, PostScript, PCL5e, and plain-text jobs to one port-9100
     printer. PDF/PostScript preserved color; the deliberately monochrome PCL5e
     path printed solid black. Independent PC-listener checks also matched byte
     count and CRC for separate 4 KiB, 256 KiB, and 16 KiB/reconnect jobs. This
     validates the loose-board CYW43/raw-TCP and bounded renderer path for that
     printer and PC route, but not the device discovery/production service,
     resilience, or integrated PicoCalc hardware.
   - The firmware streaming validator and host parser reject malformed or
     incompatible packages. Physical SD-card behavior remains unverified.
   - ABI 0.15's typematic and sticky-modifier policy is host-tested and shared
     by firmware and simulator. Actual STM32 press/HOLD/release order, rollover,
     and perceived cadence remain part of physical keyboard validation.
   - ABI 0.16 gives physical Backspace a distinct editing-only event. Shared
     controls, firmware, simulator, and current apps keep empty Backspace as a
     no-op; Escape performs back/cancel navigation and F10 exits globally.
   - Format 0.3 and ABI 0.17 add immutable package resources with streaming
     validation, bounded reads, automatic handle cleanup, and executable-cache
     reuse after resource-only changes. Host packer/service/simulator tests pass;
     physical SD removal, latency, launch, and SRAM/transient/pinned execution
     parity remain unverified.
4. **Launcher — implemented; physical validation pending**
   - `/apps` packages and ordinary folders are discovered and validated.
   - Embedded names and 32x32 icons appear in a keyboard-navigable launcher;
     invalid packages remain inspectable but cannot launch.
   - Header-only discovery accepts compatible format 0.0, 0.1, 0.2, and 0.3 packages;
     complete streaming validation remains mandatory before execution.
   - F6 opens the paged resident app-storage screen. Both targets expose
     twenty-nine logical app entries backed by dynamically selected contiguous
     64 KiB units (thirty-six standard, 228 Plus), with confirmed
     pin/refresh/unpin and exact-SD-source defragment workflows.
     Mutation remains locked until physical flash and relocated-XIP gates pass.
5. **Native execution — pending**
   - The scheduler now manages the package stack through a joined
     foreground task. The recoverable APP_STACK probe passed on the spare
     standard Pico 2 W and remains pending on Plus. Verify the integrated
     steps below and the concurrency checklist in `RTOS_PLAN.md`.
   - A separate Stage 2 validation build prepares and runs only the exact
     Display + Input SRAM package and Loader Check XIP package. The Stage 1
     release build keeps native execution gated. Both builds await Calc tests.
   - The separate recovery validation build adds a same-ID cache update, usage
     fault, and watchdog timeout fixture. Each uses a specific package digest
     and SD path. Verify safe mode and the serial fault record on the Calc.
   - A conformance fixture is installed into the managed flash/XIP application
     cache, launched through the ABI, and returns to the shell.
   - A hybrid fixture launches from SRAM without any flash mutation, exercises
     ABI callbacks and F10 exit, cleans up, and repeatedly alternates with an
     XIP-only fixture on both compute-module targets.
   - Updating that fixture requires copying a `.capp` to SD, not reflashing the
     resident firmware.
6. **Recovery and fault behavior — implemented; physical validation pending**
   - Invalid packages, application faults, interrupted cache writes, cache
     corruption, and watchdog resets have a useful shell/safe-mode path.
   - Host tests cover torn writes, boot recovery and reinstall, and unreadable
     flash with zero journal mutations. Exception entry, watchdog attribution,
     and flash recovery still require physical tests.

Cross-building both targets proves compile-time board support only. In
particular, the Plus board's 16 MiB flash, 8 MiB PSRAM, RM2 radio, and physical
PicoCalc fit remain unverified until exercised on hardware.

The broader production application catalog begins after these gates are
demonstrated on physical hardware. Before then, native reference and conformance
applications should be developed against the host simulator to define and test
the ABI, packager, launcher, and service semantics. Their source is useful, but
their version 0 packages and ABI bindings remain provisional until the hardware
loader passes. A tiny conformance fixture used to prove the loader is part of
firmware verification, not the beginning of the production catalog.
