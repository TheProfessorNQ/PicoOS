# Firmware readiness — current assessment

2026-12-07 - [STM32F103R8T6 controller](../controller/variants/STM32F103R8T6/README.md) on an older PicoCalc with standard Pico 2 W. The 64 KiB image passed cross-build, host and package checks. Hardware acceptance is pending for board wiring, factory recovery, first boot, power controls and PU/1 update recovery. The shop CKS32F103RBT6 resident rebuilt byte-identically. No Plus build or hardware check.

2026-12-02 - Published standard Pico 2 W firmware Preview 25 (os-25) and Keyboard 0.8.1 (App Repo ebf86b9). A selected BLE keyboard host remains eligible for filtered reconnect until cancel/exit, switches from fast to low-duty advertising after 30 seconds, and reacquires security and subscriptions after link loss. Host Suspend/Exit Suspend retains the link and neutralizes held input. Added Battery Level, PnP ID and per-bond, acknowledged Service Changed indications on the stable keyboard identity; generic unbonded app identities were already schema-specific. Focused pairing, HID owner, real ATT/HID transport and Keyboard UI host tests passed; standard build used 1,408,720 resident flash bytes. App stack, signed OTA package and interrupted-write recovery passed. Next: a saved-TV reconnect and arrow key on this candidate. Actual TV results remain pending.

2026-12-01 - Published standard Pico 2 W Preview 24. Bluetooth Settings now wakes an idle radio when forgetting a saved pairing, keeps the confirmed peer selected during wake, and reports the outcome. The work peer was successfully removed on the previous firmware by reopening Settings. Host pairing and data-transport tests passed, including idle wake and preservation of a second bond. Standard firmware built at 1,406,888 bytes. Signed package verification and OTA recovery tests passed. Hardware acceptance for the fixed path awaits the next ordinary device removal.

2026-12-01 - Dedicated receiver input layouts belong to PicoOS apps. The paired receiver accepts bounded HID field descriptions over the existing BLE client ABI, rebuilds the USB report descriptor on commit, and forwards report IDs and payloads. Default keyboard, pointer and media operation uses the built-in layout. Profile changes use a USB detach/attach; a matching profile skips it. Layouts are volatile and supplied on connection. Keyboard 0.8.0 is published in App Repo (99799b3). Standard Pico 2 W package/stack checks and Raytac UF2 build/verification passed. Host tests cover a joystick descriptor and report bytes, rejection of incomplete/oversized fields, commit retry and keyboard UI. Next: install the receiver image at the shop and confirm the host enumerates the default and changed layouts. Physical acceptance pending.

2026-12-01 - Standard Pico 2 W Preview 23 and Keyboard 0.7.0 published. The user confirmed the home Google TV connected on its first attempt with Preview 22. Media mode forwards typing and arrows, maps Esc/Home/F1-F5 to consumer controls, and restores the last mode per bonded direct Bluetooth host. USB cable and receiver sessions default to keyboard. Next: check a media key and saved mode on the TV, then install and exercise the Raytac receiver UF2 at the shop.

2026-12-01 - Google TV discovered PicoOS Keyboard and compared a code, but remained on Pairing after the Calc saved the bond on build 18. The incoming BLE HID setup now closes enrollment and keeps its encrypted link available for host service discovery for up to 60 seconds. Selecting the same saved host in Keyboard can reuse the connection, recheck its security and restore subscriptions. Host tests cover report-map reading, subscription before app launch, explicit selection and input on the same link, bounded cleanup and invalid pairing. The standard Pico 2 W firmware built. Google TV pairing completion and typing await device testing.

2026-12-01 - Shop Calc and Raytac receiver: user confirmed Shift+T then a produced exactly Ta and arrow motion reached Windows. USB log recorded ATT success for the keyboard and pointer; the recorded disconnect was initiated locally on exit. Keyboard 0.4.4 now sends the first queued report immediately and paces held-arrow repeats to receiver acknowledgments. Three host suites passed, including delayed acknowledgments with button press/release during motion. SD readback matched all 114268 bytes. The remaining check is how far the pointer travels after arrow release on the new build.

2026-12-01 - Corrected the Raytac receiver ATT write authorization. The S140 6.1.1 reply now includes update, offset, length and the accepted bytes. A reply submission failure schedules neutral HID reports and disconnects the link. Installed on the shop receiver; Windows enumerated the keyboard and mouse. Host checks covered Shift+T, all-keys-up, pointer motion, USB busy retry and authorization failure. Next is physical delivery using the saved bond.

2026-12-01 - The Calc Bluetooth settings screen confirmed the radio was disabled during the initial receiver pairing failure. The user enabled it and used the receiver. Keyboard 0.4.3 passed on-device package readback. Local signed standard PicoOS sequence 16 was flashed and verified. The input policy now matches printable shifted/unshifted labels on release. Receiver diagnostics record ATT write status, report length and disconnect reason. The reported mouse motion failure and intermittent disconnect are under hardware investigation.

2026-12-01 - Shop MDBT50Q-RX triple-click LED confirmed. The Calc showed PAIRING FAILED with Keyboard 0.4.2. The 0.4.3 host UI checks cover automatic selection of a single receiver, explicit selection among several and the disabled-radio message. Physical enrollment and reconnect remain open.

2026-12-01 - Triple-click receiver UF2 installed on MDBT50Q-RX. Windows reported the HID keyboard and mouse OK. Keyboard 0.4.2 verified on the shop Calc. Host checks covered switch bounce, held input, exact and expired two-second windows, and timer rollover. The physical triple click and live Calc pairing remain to be checked.

2026-12-01 - Installed sequence 15 and Keyboard 0.4.1 on the shop Calc. The receiver and Calc now carry matching builds. First physical enrollment and input/reconnect checks remain open.

2026-12-01 - Raytac receiver USB enumeration passed on Windows (two HID interfaces). Standard Pico 2 W sequence 15 and Keyboard 0.4.1 implement 30-second button enrollment. Boundary, single-use and saved-bond host checks passed. Physical Calc enrollment, key/mouse delivery and saved-bond reconnection remain pending.

2026-11-30 - Network Scanner 0.3.0 and the local sequence 13 standard Pico 2 W candidate add interface-selected DNS-SD browsing alongside BOOTP. Shop PC packet replay identified eight hosts, including two printers, Breakroom TV and the file server. Both interface paths have host coverage. Device-side discovery on each physical interface is a separate acceptance check.

2026-11-30 � Standard Pico 2 W sequence 12 is a local firmware-only candidate. The signed OTA is 1,314,528 bytes with zero app bytes. Device adoption requires a one-time Pico BOOTSEL update because the earlier protected bootstrap rejects empty app payloads. The legacy public channel remains on 11. Next is device acceptance of the new bootstrap and firmware-only OTA before Stable promotion.

2026-11-30 � Standard Pico 2 W Preview 11 includes resident Settings downloads of PicoOS and controller firmware. Host checks exercise the pinned TLS implementation with public downloads and bounded memory. Physical acceptance is a Settings update check with the former downloader absent, followed by confirmation of a newer signed update when available.

2026-11-30 — Standard Pico 2 W Preview 10 integrates OS and controller update confirmation into Settings. The real helper ran both signed download paths on the host, and signed installation/recovery checks passed. Physical acceptance of the integrated confirmation screen remains pending before Stable promotion.

2026-11-27 — Standard Pico 2 W Preview 6. Host tests cover resource cache hits, cross-block corruption, package changes, single-pass unchanged app checks on FAT32 and the protected loader boot path. Use the Preview 6 bootstrap for the pending grouped physical OTA check. Stable promotion remains pending.

2026-11-26 — Standard Pico 2 W Preview 5 and CPI2.0 CKS32F103RBT6 controller candidate `53540114`. Cross-builds and signed-release FatFs tests pass for fresh download, exact queued bytes, incorrect target, altered image, factory controller, replay and pending-package preservation. Physical acceptance remains pending for one network-staged controller installation, build readback and keyboard check. The proven PU/1 resident is identical to the previous hardware-tested resident. Stable promotion remains pending.

2026-11-26 — Preview 4 adds readable filenames to new App Store installs. Verified on the host with actual store downloads and the resident installer, and built for the standard Pico 2 W. Inspect the resulting SD filename during the pending grouped physical acceptance.

2026-11-26 — Standard Pico 2 W App Store preview 3. The signed 32-app catalog, anonymous HTTPS installation, renamed-app upgrade, resident storage transaction, and coordinated OTA recovery passed on the host. Physical installation, interruption and launch on this candidate still require one grouped acceptance session. See [App Store](APP_STORE.md).

2026-11-26 — Standard Pico 2 W signed network update preview 2 was published to the public PicoOS-Releases repository. Source and the Windows CNG signing identity stay private. The resident and recovery cross-builds, all 31 coordinated app packages, sparse UF2 checks, and an anonymous download through the updater TLS client passed. The production installer running against FAT32 on a RAM disk rejected altered firmware and apps, resumed after a torn sector, restored a renamed app from its backup and committed the receipt only after verifying installation. First-install BOOTSEL, physical interruption and the boot into the new release remain pending. Stable has no published release.

2026-11-26 — PRINT-1 now includes CHMP discovery and PWG Raster submission
over IPP. Ten focused host suites and the standard Pico 2 W Release build
passed. For hardware acceptance, install the candidate, scan once on the
reporting LAN, select Canon TR7000 series as default and print one sample.
Record scan stability and the actual sheet count and appearance.

2026-11-26 — PRINT-1 remains open on hardware. A Settings printer scan restarted
in phase P1. The standard Pico 2 W candidate uses reserved app SRAM for discovery
scratch. Seven focused host suites passed. Next is one scan on the reporting
network after installation, with its completion status and fault log captured.

2026-11-26 — App-declared network and Bluetooth preparation passed host routing, package, lifetime and power-policy checks. Standard Pico 2 W everyday Release and five updated app packages built. Installation and cold-radio launch timing remain pending.

2026-11-26 — The Alt+B battery popup passed patterned-screen restoration and keyboard tests. The everyday Pico 2 W image and matching 53540113 controller application built. Verify the popup over an app on the LCD, including the absent-battery red X, on the next coordinated installation.

2026-11-26 — Alt+comma/period LCD control on the extended keyboard passed host input and settings regressions and the standard Pico 2 W Release build. Physical verification of brightness and punctuation suppression remains pending.

2026-11-25 battery reporting candidate: stock controller, keyboard HAL and RTC-admission host suites passed. The everyday standard Pico 2 W image and controller 53540113 built. Hardware acceptance of the new register and USB-powered reinsertion is pending.

2026-11-25 — Standard Pico 2 W everyday firmware 810569D4 passed flash verification. Provisional resource format 0.5 validates executable data and the chunk digest index once at launch. Host tests exercised corrupt chunks, strict installation and same-file resource binding. The original D&D Companion stopwatch measurement was 15.89 seconds.

On 2026-11-25 the user confirmed automatic standby after 15 seconds on battery with standard Pico 2 W build 8666264A and controller 53540112. A short Power press restored the unsaved note and caret, and editing resumed. Power consumption remains unmeasured.

2026-11-25 short-Power wake failed on the first deeper-standby image. The correction FFFDE9B7 passed flash readback. With the same production clock code the standard board completed three timed DORMANT wakes in RAM and restored the timer source.

2026-11-25 installation passed on the standard Pico 2 W. The Pico flash readback and CKS application verification passed, and the keyboard synchronized as 53540112. The display, keyboard, radio and storage reported ready with no fault. The user skipped the pre-update current baseline. Battery-only DORMANT entry and post-wake behavior remain open.

2026-11-25 deeper standby candidate for the standard Pico 2 W and CKS controller 53540112 cross-builds and passes 11 focused host suites. The new timed DORMANT path, matrix and amplifier behavior, cold radio restart and whole-board current await device acceptance. The earlier battery-only wake result covers the previous hardware SLEEP path. See [suspend and resume](SUSPEND_SERVICE.md).

2026-11-24 follow-up6358B4E anonymous Settings test FAILED. Corrected FB8B6DB0
reuses file browsing's connect() path for Test Connection: radio lease,
readiness wait and anonymous login, then cancellable root stat/cleanup.
Actual-method host regression and standard safety/build gates PASS.
Calc TEST CONNECTION recheck pending; no broader acceptance claim.

2026-11-24 anonymous SMB correction installed as everyday standard beta,
SHA6358B4E. Blank login fields select anonymous NTLM rather than an empty-password
named login; precise form errors replace the misleading required-fields message.
Three share suites, simulator and standard firmware gates pass; same pinned
library anonymously connects/stats the actual server share from the PC.
Device startup and launcher screenshot pass, fault0/safe_mode=no. Calc-side
anonymous connection acceptance pending. Controller/apps/ABI unchanged.
See ../proofs/SMB_ANONYMOUS_2026-11-24.md. Existing unrelated gates unchanged.

2026-11-24 battery-only sleep correction73D2476B installed/readback verified;
clean startup, controller53540111 unchanged. Retained PC100B2F26 on48A36603
identified FreeRTOS xTaskCatchUpTicks pre-lock scheduler assertion. Replace with
scheduler-lock-first deferred tick replay, tested with competing-core suspension.
Regression failed before/passes after; three focused suites and standard build
gates pass. Battery-only60second sleep/wake physical recheck PASS: user reports
normal sleep/wake and normal controller identity in Diagnostics. Close this
scoped assertion regression; measured standby consumption remains unproven.
Earlier fault history follows.

2026-11-24 battery-only launcher sleep FAILED: short Power darkened display,
then spontaneous reboot/safe mode, no app open. Installed48A36603; retained
fault number/PC pending. No USB connection available. This reopens battery-only
sleep stability independently of accepted USB-connected TCP reconnect checks.
Do not call general standby reliability or drain verified.

2026-11-24 active Ethernet AND Wi-Fi sleep/wake/reconnect PASS on installed
48A36603 after router correction. User confirms; four unique echoes, distinct
post-wake sockets and both route logs verified, no reboot and app returns0.
Close this scoped active-TCP gate; USB-connected cycles do not establish
low-power savings. Test server/firewall/wired configuration cleaned up. See
../proofs/NETWORK_SLEEP_WAKE_2026-11-24.md. Failure history follows.

2026-11-24 active Ethernet sleep/wake FAILED on CDB2A0AA: echoed ETH1, woke,
then bus fault/safe mode. Router suspend released backend while keeping the
established-read fast path active. Candidate48A36603 clears that state; actual
regression failed before/passes after, four focused suites and standard build
pass. Installation/recheck in progress; both active-network wake gates remain
open. No repeat of accepted Notepad/controller/RTC tests. See network sleep proof.

2026-11-24 shared PSRAM/W5500 scoped physical PASS: full8MiB/two-pattern retention,
paired65537B payload independently verified by both endpoints, retained RAM and
cleanup pass. Ordinary beta restored with unavailable-radio maintenance fix
SHACDB2A0AA (1312444B/libc49176B), clean startup/readback/launcher. Controller/apps
unchanged. See ../proofs/SHARED_PSRAM_W5500_2026-11-24.md. This closes these physical
cross-checks, not ordinary shared-memory service integration or electrical/soak
acceptance. Next planned batch: Ethernet-only and Wi-Fi-only active-network
sleep/wake/reconnect; no repeat of the accepted memory tests.

**Current stage, 2026-11-24: user-authorized everyday beta on standard Pico 2 W,
controller53540111, ABI0.28/layout4.** The installed SHA72C8B76D firmware and28 apps
are promoted unchanged. [Beta status](BETA_STATUS.md) is authoritative for enabled
features, remaining observations and separate hardware work. Remaining physical
acceptance is a beta backlog, not a claim of completion or an everyday-use lock.
No repeat acceptance matrix or new flash is needed. Dated entries below retain
the development history; superseded pending statements are not current gates.

2026-11-24 USB acceptance PASS: user reports mouse works well on development
PC, typed from the Calc, then confirmed operation on the previously failing
PC. The Code43 invalid-configuration/Keyboard Enable blocker is closed on
installed revision0223 (UF2 SHA72C8B76D), Keyboard0.3.0. No repeat required.
This closes the scoped wired-input batch, not Bluetooth pointer or measured
standby-power acceptance. Historical pending/failed observations follow.

2026-11-24 corrected mouse/USB candidate is now installed: Pico readback and
clean startup PASS; all28 matching packages hash-verified. Development PC
recognizes Composite/CDC/Reset/Keyboard/Mouse with error0. Controller53540111
unchanged. Affected offline PC reports Code43 "invalid USB configuration
descriptor" on the prior firmware; retry on corrected firmware remains OPEN,
as does physical pointer/click/drag acceptance. See USB_ENUMERATION proof.
No device test is active; launcher visible and transfer sessions closed.

2026-11-24 affected-PC USB acceptance FAILED again: unrecognized device and
Keyboard unavailable. Windows version/exact error still requested. Corrected
out-of-order USB interfaces in the local mouse candidate; linked descriptor
gate rejects previous order and passes0,1,2,3,4. Build/stack/flash gates pass,
unchanged memory use. NOT installed; root cause on that PC remains unconfirmed.
See ../proofs/USB_ENUMERATION_2026-11-24.md. This supersedes the earlier pending
affected-PC retry below; do not call the host issue resolved by the suspend fix.

2026-11-24 Mouse Mode is a software candidate, NOT installed or physically
accepted. Standard Pico build1312244B/libc49176B passes existing memory/stack/
flash gates; seven focused suites and all28 coordinated ABI0.28 packages pass.
Keyboard0.3.0 adds Ctrl+] mode toggle, arrow motion and Enter/Alt buttons over
USB or existing selected Bluetooth. Controller53540111 unchanged. Device is
away with the user: installation and one grouped USB pointer/typing/cleanup
check remain. Bluetooth pointer physical acceptance is separate. No existing
standby power/current or affected-PC USB gate is closed by these host tests.
See ../proofs/MOUSE_MODE_2026-11-24.md.

2026-11-24 USB keyboard suspend correction installed: actual adapter/queue/UI
tests3/3, standard firmware/package/stack gates, USB upload and flash readback
PASS. Windows Composite/CDC/Reset/HID Keyboard enumerate OK. Remote-wake behavior
on the previously affected computer is not physically accepted yet; its original
failure is not proven to be suspension. Controller53540111 unchanged. Separate
LED visual acceptance has passed; standby current gate remains open. Evidence:
../proofs/USB_KEYBOARD_SUSPEND_2026-11-24.md.

2026-11-24 sleep-indicator follow-up: controller53540111 and Pico heartbeat
owner now suppress front/Pico status LEDs during sleep and restore awake policy.
Five focused suites and both cross-builds pass; unchanged stock battery warning/
cutoff bodies are enforced by the controller build. Coordinated installation/
readback PASS, exact53540111 identity and clean startup; visual LED acceptance
remains pending. This does not
close the separate measured current/overnight drain gate or reopen accepted
Notepad retention/USB recovery. See ../proofs/STANDBY_2026-11-24.md.

2026-11-24 hardware-SLEEP/USB gate PASS: user completed launcher sleep/reattach/
wake; live telemetry45 sleep slices,4487ms accumulated sleep;49 fallback
(3 service waits,46 active USB), zero DMA/scheduler/rendezvous blockers. USB
logging resumed and lights=ready. Retained counts repeat after return, with
no reset observed. Notepad retention/wake already accepted. Current/overnight
drain and active-network reconnect remain distinct open gates; no attached
W5500 PHY power observation claimed. See ../proofs/STANDBY_2026-11-24.md.

2026-11-24 USB reattachment/wake accepted after USB-clock correction. Retained
counts0 sleep/289 fallback showed the CPU gate still blocked. New Pico-only
guard uses bus-suspend state rather than sticky connected flag, with early USB
IRQ wake and elapsed/blocker telemetry. Focused HAL tests and1310724B standard
build pass; installed/readback-verified, clean startup. Hardware sleep-time
count check pending. Notepad retention acceptance stays closed; power gate open.

2026-11-24 standby functional group PASS by user: unsaved Notepad text/caret,
dark-time input discard, responsive typing and wake with/without Pico USB.
Connected-cycle log lights=ready,0 sleep/38 fallback slices. Second-cycle
hardware-SLEEP counters unobserved because USB disappeared; Windows serial
access remained faulty after replug. Pico-only correction keeps USB attach/reset
clocks alive and retains last-cycle counters; actual-HAL test and Pico build
pass. Correction installed/readback-verified after one user power cycle; clean
startup observed. USB reattachment/count acceptance pending. No controller reflash.
Power/current acceptance remains open; see ../proofs/STANDBY_2026-11-24.md.

2026-11-24 STANDBY POWER remains OPEN. User reports72% to22% over9hours with
the earlier lights-only suspend. New standard Pico2W/controller53540110 candidate
implements LCD/radio/PHY sleep and bounded dual-core hardware SLEEP, preserving
app RAM. Focused host/cross-build checks do not establish actual current savings
or physical wake. Both builds installed/readback-verified; controller53540110
and clean display/keyboard/radio/SD startup confirmed, no fault or safe mode.
Grouped USB-disconnected state retention/reconnection and a
comparable battery/current observation are required. Controller STOP/DORMANT
and power-domain-off are not implemented or claimed. Installation/evidence:
../proofs/STANDBY_2026-11-24.md. This does not reopen unrelated accepted gates.

2026-11-23 printer scan on current work network PASS: result0,2 candidates/
saved profiles, no raw/IPP failures, worker free-stack low-water5152B, sampled
libc availability restored. User reports no error. PRINT-1 remains scoped to
unexplained home crash and safe-mode repaint acceptance; no repeat scans here.
See ../proofs/PRINTER_RECOVERY_2026-11-20.md.

2026-11-23 NET-4 CLOSED: numeric Ethernet-first fallback and both forced routes
accepted; user confirms saved WI-FI ONLY survived a Pico restart, then restored
ETH THEN WI-FI and saved. DNS acceptance remains scoped separately below.
Evidence: ../proofs/TCP_WAKE_2026-11-23.md.

2026-11-23 system-wide input-lag correction physically accepted: user grouped
launcher/TCP typing, unsent-text sleep/wake and F10 recheck PASS. Foreground
Power polling uses the worker's atomic event latch instead of blocking on I2C.
Log resumes lights=ready, app return0,5240 wire exchanges/zero errors.
No controller firmware or wire-speed change; this closes the reported lag
recheck, not a quantified timing benchmark. See ../proofs/INPUT_LATENCY_2026-11-23.md.

2026-11-23 DNS partial physical acceptance: example.com:80 connected in6941ms,
named Ethernet attempt fell back to Wi-Fi immediately with wired DNS unset.
Configured Wi-Fi DNS and missing-wired-DNS fallback PASS; actual Ethernet DNS
resolution/timeout remain untested. Evidence: ../proofs/TCP_WAKE_2026-11-23.md.

2026-11-23 NET-4 numeric routing behavior accepted: wired attempt failed1727ms,
Wi-Fi fallback started1728ms, idle-radio wake took4411ms, connected6310ms total
on the first attempt with TCP Terminal0.2.3. User forced Ethernet failure and
forced Wi-Fi success also pass. Automatic remained selected after firmware
restart; nondefault forced-choice persistence across reboot is not yet checked.
Subsequent idle loss on SMB445 is consistent with the PC-only control: same
endpoint forcibly closes an idle no-payload connection at34396ms. DNS acceptance
remains separate. See ../proofs/TCP_WAKE_2026-11-23.md; this supersedes the
first-attempt recheck pending statement below.

2026-11-23 routing check: cold-started W5500 reports10Mbps HALF, registers
MATCH, zero read errors. User reports Automatic first connection failed then
retry succeeded; Ethernet-only failed and Wi-Fi-only connected as expected.
NET-4 remains open for the first-use failure. Capture shows Wi-Fi idle before
TCP Terminal launch, but expired before the failing attempt, so its cause is
not yet confirmed. TCP Terminal0.2.3 gives radio wake/routing/DNS30sec instead
of5sec; foreground transition logs distinguish wired failure, Wi-Fi wake and
connection timing. Three focused host suites and standard firmware/app builds
pass. Installation/recheck evidence: ../proofs/TCP_WAKE_2026-11-23.md.

Current 2026-11-23 controller status (supersedes historical entries below):
- Normal-startup policy0F is implemented/built, five focused host cases pass,
  and installation/readback verification passed. RTC and ordinary soft-off start enabled;
  PMU/RTC/sequencer readiness and token safeguards remain, STOP stays disabled.
  Normal-boot read-only RTC/OS-clock/power-ready observation PASS, without
  admission or reseed. Grouped normal Settings shutdown/wake hardware check
  PASS. User corrected an initial hours-off clock, repeated the check, and
  confirmed correct retention. Post-wake read-only RTC/OS agreement and power
  readiness PASS without admission/reseed. Initial offset cause unconfirmed.
  Pico-only fresh-clock shutdown barrier passes focused tests/build; installed and post-restart RTC readback PASS.
- Unsaved-Notepad suspend/wake hardware check passed on0E. Wake delay traced to
  rejecting stock keyboard PWM rounding; no communication loss. Pico-only
  correction builds/passes focused HAL tests and is installed. Human immediate
  typing after wake PASS; log lights=ready,9936 exchanges/zero errors. This
  foreground suspend acceptance check is closed, not a measured standby claim.
- Most recent: intentional interrupted-update recovery PASS on0D, with verified
  rewrite/BOOT and clean startup; SD sentinel unchanged. Foreground suspend0E
  is implemented and passes seven focused host cases and both cross-builds;
  its hardware installation/check is in progress. STOP/current savings remain
  unaccepted. Earlier pending/failure entries below are chronological evidence.
- Latest:0D logging fix physically verified. User lights-off,30sec wait with
  PicoUSB absent/mainboardUSB powered,short Power wake,launcher/arrows PASS.
  No-seed RTC after wake1795458130..8132 PASS; SD sentinel checksum unchanged.
  This accepts graceful soft-off/wake on this power arrangement, not STOP,
  battery current or state-preserving foreground suspend. Interrupted update
  still pending; one identical-code padded0D fixture being staged.
- Latest: RTC read/set/ticking and retention across Pico-only reset PASS.
  Physical graceful soft-off FAILED before backlight/EN changes. Diagnostic0C
  verified/installed; captured stall in XPowers enableIRQ logging to unopened
  USART2. Correction0D passes actual-library reproduction/fixed checks and ARM
  build audit; PCU staged, awaiting cold cycle and physical verification.
  Short Power must instead suspend/resume the existing app without confirmation
  or state loss (user clarification). That implementation remains pending;
  docs/SUSPEND_SERVICE.md defines the contract. Interrupted-update acceptance
  and STOP/soft-off wake are still open. Do not label any of these passed.
- Resident 65489D07... + stock-derived application 5354010B installed.
  Full 51268-byte application transfer/readback verification passed in209309ms.
- STOP/RXNE listen-state correction now physically observed through5754
  ordinary exchanges with ZERO read/write errors. User grouped brightness,
  typing/repeat/sticky Shift/F10 and cold-start acceptance now PASS.
- Handoff correction physically PASSED: Pico BIN1300236 recognizes installed0B
  without rewriting it (532ms), receives BOOT acknowledgement (533ms), confirms
  exact identity and starts with keyboard ready. Both whole-image checks had
  exceeded the previous500ms read deadline; only these now have3sec.18 focused
  host cases pass, including slow CRC and absent/wrong post-boot identity.
- Grouped check passed (user: good); post-cold-boot524 exchanges, zero errors.
  Queued PCU absent, only applied archives remain. Reassembly allowed powered
  off with both DIP switches OFF. Next: optional-service gates separately.
- Optional RTC/power features and interrupted-update hardware acceptance
  remain open. Factory128KiB backup and proven ROM recovery preserved.


Latest2026-11-23: corrected resident physically passed full08 and09 application
transfers/verification.09 had a lost BOOT confirmation before bounded startup
recovery found it. Normal input is NOT accepted: saved HAL state identifies
STOP/RXNE completion leaving ACK off. Actual-library reproduction and event-
wrapper correction pass software tests; build0B in preparation, not installed.
No new physical optional RTC/power acceptance. Earlier snapshots are historical.

2026-11-23 software progress: candidate53540108 and corrected resident have
passed bus-ordering, pinned-HAL callback, exact-session-resume tests and standard
cross-builds. Physical full-transfer/input acceptance is still OPEN. Corrected
resident has now been ROM-written/readback-verified with app/metadata erased
and upper64KiB unchanged. Matching Pico firmware and verified SD package are
installed; awaiting normal-switch boot for the full transfer. The earlier
factory baseline remains backed up and its restore route is proven.
See proofs/CKS_CONTROLLER_2026-11-23.md for precise evidence and artifact hashes.

Current active stage2026-11-23: PicoOS with restored FACTORY keyboard controller.
Full128KiB restoration matches original; user completed grouped normal startup
check. USB responds and queued custom PCU is removed/hash-verified absent.
Custom controller transport and self-update are NOT accepted. Optional custom
RTC/power services remain unavailable on the factory baseline.

Latest2026-11-23: custom cold retry failed after6912 bytes with IO/SCL low,
independent of the corrected600sec deadline. Exact factory controller restored
via ROM; full128KiB independent readback matches original D4B97A91…2A. Normal
factory input check pending; custom controller acceptance remains FAILED/OPEN.
See STM32_RECOVERY.md. Supersedes the recovery status below.

2026-11-23 recovery supersedes the state below: grouped basic input checks passed
on53540106, but intermittent bus failure remained. Diagnostic self-update failed;
queued53540107 is not accepted and normal keyboard currently fails. Pico-side
600sec sender bound and explicit failure telemetry built/tested/installed
(BIN1299028); warm retry refused the retained resident session. Cold retry pending.
Keep case open and optional controller services disabled. Launcher alone is not
evidence of controller recovery. See ../proofs/CKS_CONTROLLER_2026-11-23.md.

2026-11-23 installed state: standard Pico2W GPIO candidate ABI0.27/layout4 and
all27 matching apps installed/verified. Exact-unit
controller is CKS32F103RBT6/128KiB; two full factory reads match. Existing
combined controller candidate rejects128KiB and is NOT installable unchanged.
Replacement CKS resident is reviewed, host-tested and cross-built; factory
restore/write/readback and restored stock launcher/input boot pass. Corrected
custom first boot failed. Corrected batteryless stale-low-SOC shutdown and idle
I2C address-loss bugs; new resident installed/write-verified and traced through
Pico HOLD/BOOT to app startup. Normal boot detects the keyboard, but input stops
after a few seconds and framed session I/O fails. Pico-only stock10kHz diagnostic
is installed; user cold-cycle input works before/after Pico USB attachment,
but longer logging still catches intermittent I/O failures/resynchronization.
Transport stability, grouped acceptance and resident
flash updating remain unproven;
see STM32_RECOVERY.md. This supersedes older uninstalled/layout statements below.

Current GPIO work (2026-11-21): source ABI0.27 adds six app-leasable J703
signals and GP28 ADC, explicit GPIO/Ethernet boot selection and cleanup.
Host193/193, final5 focused checks, standard cross-build,27 app/stack checks
and45-file ABI0.27 package verification pass; see ../proofs/APP_GPIO_2026-11-21.md.
Physical voltage/ADC/exit acceptance remains pending. This does not enable
STM32 GPIO or close the existing controller/Bluetooth gates. See APP_GPIO.md.


Current overall development continues beyond the preserved Monday candidate.
See [active development](ACTIVE_DEVELOPMENT.md). The previous ABI0.26 pass implemented
hostname routing, gamepad output, BLE client, BLE/Classic HID input, RFCOMM and
Classic HID output. All192 host tests,27 native builds/stack checks, final firmware
and coordinated package checks pass; see [proof](../proofs/EXTENDED_OS_2026-11-21.md).
Physical interoperability/runtime memory and controller gates
remain open. The three-item candidate below is a preserved ABI0.25 baseline.


Updated 2026-11-21. This is the authoritative current checklist for the
**standard Pico 2 W, factory STM32 keyboard firmware, everyday PicoOS profile**.
Pimoroni Plus development is deferred. Source ABI0.27 and the package contract
remain provisional. Published/installed0.22 sets have not been replaced; a future
installation must coordinate rebuilt firmware and apps.

Older findings, sizes and superseded pending statements are preserved in
[FIRMWARE_READINESS_HISTORY.md](FIRMWARE_READINESS_HISTORY.md). They are evidence,
not an instruction to repeat completed testing. Current artifact identity and
build command are maintained in [EVERYDAY_FIRMWARE.md](EVERYDAY_FIRMWARE.md).
Do not confuse a deliberately restricted bring-up build with the everyday image.

## Preserved ABI0.25 baseline

Coordinated candidate, 2026-11-21: all three requested software items are
implemented: general shutdown handoff/UI, ordinary Bluetooth Settings plus public
HID output, and a single clean-install package. ABI0.25, layout4 (full1.5MiB OS
reservation), controller protocol1.3/build0x53540106. Standard Pico 2 W only.

Shutdown receives the admitted short power-button sequence separately from input,
requests cooperative app exit, confirms with the user, cancels/joins Settings
workers, closes services/files and syncs/unmounts before tokenized power commit.
Factory long-press handling is preserved. RTC/soft-off/STOP remain explicitly
admission-gated until board evidence permits them.

Bluetooth has a saved enable preference (off by default), explicit host pairing,
confirmation/alias/rename/forget UI with partial redraw, and app-facing keyboard,
pointer and consumer reports. Keyboard offers USB or a named saved Bluetooth
host. One bounded owner prevents cross-profile and unselected-host input; close
releases held reports. App-defined GATT stays generic, not MODUS-specific. Radio
demand and idle timers continue through foreground service yields. Discovery is
bounded to eight rows to retain standard-board SRAM margins.

The clean Pico UF2 resets all4MiB of disposable flash state in one transfer. All
27 rebuilt apps are included (personal apps at root, diagnostics in Diagnostics),
with combined STM32 initial image and later PCU kept separate from automatic
update requests. The existing published CFC4F738/66AFD335 artifacts are preserved.
No device was accessed. General preferences intentionally reset to version4;
network/share/printer configuration on SD need not be discarded.

Software verification and artifact hashes are in
[the coordinated proof](../proofs/MONDAY_CANDIDATE_2026-11-21.md).
Remaining PHYSICAL: exact-unit factory recovery, grouped controller/input/RTC/
power/wake/current/update acceptance; Bluetooth host/privacy reconnect, generic
BLE counterpart interoperability, demand/coexistence and runtime memory margins.
Use [the three grouped passes](MONDAY_INSTALLATION.md). Do not repeat completed
unrelated pinning, defrag or app-control suites without a relevant new failure.
These three items have no deliberately deferred implementation step; unproven
physical behaviors remain disabled rather than advertised as accepted.

## Earlier prepared set (superseded by the coordinated candidate)

Prepared buildCFC4F738 includes TCP fallback, Settings wrapping/saved LCD
brightness, safe-mode repaint and automatic stock-derived controller input.
Factory keyboards retain the FIFO; recognized protocol 1.2 controllers use
sequenced physical input and coherent recovery. It is **not yet
installed** (Calc away from the computer).
It additionally implements real RTC synchronization with stock-derived
controller66AFD335, checked app/Shared/transfer close failures and printer-scan
fault phases. A new app cannot replace a still-owned prior file scope.
USB CLOSE/CANCEL and test handoff cannot override failed FAT cleanup; resident
cursor retries and latched temporary-close failures are host-checked. The new
failure notices are not physically accepted yet.
The input-only controller3D803818 is a preserved fallback/reference, not a
mandatory extra installation before RTC. The next installation target is one
combined, recovery-capable candidate with staged feature admission; it is built
but NOT ACCEPTED. Do not flash the older stages merely to advance the checklist.
RTC hardware acceptance, shutdown/Stop integration and factory restoration are
not complete. Windows screenshot utility is built/offline-checked; actual capture
acceptance remains. See ../proofs/LONG_HAUL_2026-11-21.md.
The shutdown candidate now has a restricted launcher barrier and board bindings;
the general app/power-button request path remains unfinished. Selected-host Bluetooth has a compiled real radio adapter
in its dedicated lab, not an enabled everyday app capability.
Eight focused host suites plus standard firmware/emulator builds pass. The new
Settings TCP ROUTE choice applies per connection; physical fallback and saved
choice acceptance remain NET-4 below. Installed image remains979C8356. See
[fallback evidence](../proofs/TCP_FALLBACK_2026-11-20.md).
Settings now labels keyboard illumination explicitly; stock STM32 LCD control
is implemented independently with startup/SD/keyboard recovery restoration.
Host settings tests/build guards pass; a physical brightness-change/reboot check
remains. See [settings evidence](../proofs/SETTINGS_LIGHTS_2026-11-20.md).

The everyday firmware admits compatible native apps, managed flash pins,
Wi-Fi and W5500 TCP, SD/SMB import/export, Wi-Fi printing, saved Wi-Fi/share/
printer settings, Ethernet DHCP/static configuration, BOOTP UDP and wired USB
keyboard output. Package validation, ownership, fault recovery and safe mode
remain enforced. Bluetooth and simultaneous PSRAM/accessory use remain gated.

The device is usable for the accepted workflows below. That is not a claim
that every requested feature is implemented or every failure scenario validated.

Everyday979C8356 now defaults W5500 to10Mbps HALF for static/DHCP startup and
Ethernet Save. Installed/readback verified, clean startup, and physical automatic
mode readback accepted without manual selection. Actual DL-EN1 BOOTP/TCP at
10-half was accepted before this policy promotion. AUTO/100Mbps root cause is
still open. See [default-policy evidence](../proofs/ETHERNET_DEFAULT10_2026-11-20.md).

## Accepted checkpoints — do not repeat without a relevant change

| OS area | Accepted evidence | Limits |
|---|---|---|
| Display, launcher, factory keyboard, brightness/dim, battery indicators | Physical bring-up, typing/repeat/modifiers/F10/Backspace, GUI redraw and battery/USB-C status checks; [Stage1](../proofs/STAGE1_HARDWARE_2026-11-16.md), [controls](../proofs/CONTROLS_HARDWARE_2026-11-18.md) | Charge-state indication is not a battery charging-safety certification. Custom STM32 is separate. |
| Native execution and recovery | SRAM/transient/pinned execution, returns/F10, deliberate fault/watchdog safe mode; [Stage2](../proofs/STAGE2_HARDWARE_2026-11-16.md) | Does not establish arbitrary application correctness. |
| Managed flash | Small and multi-unit pin/refresh/unpin, relocation/defrag, restart persistence, last flash page and full-area refusal; [storage](../proofs/STORAGE_HARDWARE_2026-11-16.md), [feature evidence](FEATURE_VALIDATION.md) | No reason to repeat this matrix for unrelated changes. Supervised physical power interruption is distinct. |
| SD startup | Injected startup failure recovery and user-confirmed cold start; [startup recovery](../proofs/SD_STARTUP_RECOVERY_2026-11-19.md) | No SD hot-swap support; original electrical cause of the reported startup failure remains unproven. |
| Files, resources, controls | Actual app-scoped files, packaged resources, native controls, partial redraw, save/reload, cleanup and user visual checks | Individual app refinement is separate from OS acceptance. |
| Wi-Fi configuration/time | Scan/editor UI, saved profiles, restart/edit/delete/fallback/off-on, local static address and DHCP restoration, NTP; [profiles](../proofs/WIFI_PROFILES_2026-11-19.md), [addressing](NETWORK_ADDRESSING.md) | Second real-network join and broader routing/DNS acceptance remain. |
| TCP/SSH transport | Controlled fragmentation/close/reconnect, actual Wi-Fi SSH, user-confirmed W5500 SSH/CEC; [terminal evidence](../proofs/UNATTENDED_2026-11-19.md), [wired acceptance](W5500_RESIDENT_TEST.md) | Intermittent delayed Keyence reply remains an unresolved observation; see below. |
| SMB and printing | Complete combined SMB matrix through2MiB, Unicode/long names, conflict/cancel and both-direction Wi-Fi-loss recovery; native picker switching/root confinement; accepted physical PDF/PostScript and reference byte captures; [SMB](../proofs/SMB_BOUNDED_2026-11-20.md), [printing](../proofs/PRINT_FAILURE_2026-11-17.md) | Tested Windows server/printer; not a guarantee for all NAS/printers. Services are enabled, not waiting for another generic unlock. |
| USB maintenance | Verified file transfer, LCD capture and remote-test input, protocol/exclusion/recovery tests; [USB](../proofs/USB_FILE_TRANSFER_2026-11-16.md), [capture separation](../proofs/OS_READINESS_2026-11-20.md) | Everyday screenshots are separate from optional test input. Physical keyboard-output acceptance and a Windows capture GUI are separate. |
| REL-1: bounded runtime memory recovery | Three SD/print-capture cycles and two native SMB workflows return libc allocation/availability to baseline; independent byte checks and linked allocator-lock audit pass; [evidence](../proofs/OS_READINESS_2026-11-20.md) | libc is separate from FreeRTOS heap. Sampled availability is not a continuous peak or a long-duration soak. |

## Current beta backlog

The user authorized everyday beta on 2026-11-24. These observations no longer
block ordinary use. Runtime integrity, recovery and electrical safeguards remain.

| Area | Current disposition |
|---|---|
| Controller, RTC, shutdown, update recovery | Installed and accepted; measured standby current remains open. Do not repeat installation/recovery checks without an affected change. |
| ABI/layout | ABI0.28/layout4 and all28 packages installed; no migration pending. |
| USB keyboard/mouse | User accepted both development and previously failing PCs; Code43 blocker closed. |
| TCP routing | Numeric fallback, forced routes, persistence and hostname fallback to Wi-Fi accepted; configured Ethernet DNS/gateway remains an observation. |
| DHCP/Wi-Fi | Acquisition and T1 renewal accepted. Loss/rebinding, active-stream renewal and second real saved-network join remain. |
| Bluetooth | Services available for beta use; counterpart pairing/reconnect, ordered data, coexistence and runtime-memory observations remain. |
| Printer discovery | Later scan passed. Earlier home restart cause remains unresolved; capture recurrence and safe-mode rendering evidence if encountered. |
| Reliability/storage | Longer defined workload/outage observations and appropriately backed-up storage interruption tests remain. Controller interruption recovery is already accepted. |

See [Beta status](BETA_STATUS.md) for separate PSRAM/accessory hardware work and
current build identity. Historical evidence below is retained for investigation.
## Unresolved observations

BOOTP-1 accepted2026-11-20 for the actual DL-EN1 through TRENDnet at10Mbps HALF:
after correcting the Calc's subnet, user assigned the target and obtained an
M0 response using TCP Terminal. This does not resolve AUTO/100Mbps link flapping.
See [physical link-mode evidence](../proofs/ETHERNET_LINK_MODES_2026-11-20.md).

- Isolated static Ethernet/BOOTP: user reports physical link-light drops and
  NO LINK/FIX alternation through a switch with192.168.1.237/24, while the normal
  network is stable. Exact zero-gateway/DNS editor and real backend/PIO-wire
  tests pass without unexpected resets/register writes; these are host evidence,
  not a physical resolution. Same static settings are confirmed on the stable
  network; user cable CONT/QC/Flash tests pass. A read-only F2 Link details page
  now separates chip-read/identity/config errors from physical link state and
  reports sampled counters. User observed36 link changes through TRENDnet with
  matching registers,zero read errors and unchanged OS reset counts. Isolated
  PC adapter also flapped then settled at100Mbps FULL without firmware changes.
  Cause remains unresolved; no router dependency or BOOTP-triggered fault proven.
  Subsequent TRENDnet timed check rose40→164 over three minutes after an initial
  minute; another port did not help. Explicit volatile100/10-half PHY comparison
  controls are implemented/cross-built; user reports100-half did not help. Local
  BOOTP request/reply test on short PC cable stayed at11 link changes with no
  read errors or resets. User is comparing that cable at the failing site; see
  [local BOOTP proof](../proofs/BOOTP_PC_CLIENT_2026-11-20.md) and
  [link-mode proof](../proofs/ETHERNET_LINK_MODES_2026-11-20.md).
  See [audit and next comparison](../proofs/STATIC_ETHERNET_AUDIT_2026-11-20.md).

- Delayed Keyence M0 reply: controlled TCP fragmentation correction and later
  successes do not establish why the original response was late. Preserve
  [the evidence](../proofs/TCP_DELAY_2026-11-19.md); distinguish network/app timing
  before treating it as a proven core defect or claiming it fixed.
- Earlier black-screen observation overlapped firmware updating. Subsequent
  checks passed; no independent reproduction. Do not create a new recurring
  test solely from that uncertainty, or ask for input during exclusive updates.

## Optional future work and separate acceptance

The current coordinated shutdown, Bluetooth Settings/HID and installation work
is implemented; see the current snapshot and proof above. Separate items remain:
shared PSRAM/Ethernet physical admission, physical generic I2C/SPI endpoint
acceptance, and any future STM32 GPIO allowlist after board-net review. IR and
RS-232 are accessory projects; Universal Remote remains explicitly excluded.
The Windows screenshot GUI is separate from the already implemented USB capture
service/client. Broader Bluetooth roles/audio are not prerequisites for this
candidate. Factory recovery and controller RTC/power/update acceptance remain
physical gates, not missing implementations. Do not call the entire requested
OS feature set physically accepted because a combined firmware builds.
# 2026-11-23 latest controller recovery / suspend evidence

The deliberate full-power interruption during the0D controller application
write recovered automatically:49350B verified, BOOT acknowledged516ms, clean
launcher startup with keyboard/SD ready, no safe mode, preserved SD sentinel.
User confirmed the physical interruption. This closes that recovery gate.
The0E foreground-suspend candidate passes seven focused host cases and both
cross-builds; its unsaved-app/lighting/wake hardware acceptance remains pending.
Do not equate this RAM-preserving pause with measured low-power standby.

