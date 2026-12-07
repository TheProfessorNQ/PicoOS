# OS implementation audit — current inventory

2026-12-07 - [Older 64 KiB STM32F103R8T6 controller](../controller/variants/STM32F103R8T6/README.md) has its own resident build, combined image and offline verifier. Before writing, confirm board routing, target identity and exact-unit recovery. Group startup, keyboard, backlight, sleep and identity checks. Physical application update and interruption recovery remain open on this part.

2026-12-02 - Published standard Pico 2 W firmware Preview 25 (os-25) and Keyboard 0.8.1 (App Repo ebf86b9). A selected BLE keyboard host remains eligible for filtered reconnect until cancel/exit, switches from fast to low-duty advertising after 30 seconds, and reacquires security and subscriptions after link loss. Host Suspend/Exit Suspend retains the link and neutralizes held input. Added Battery Level, PnP ID and per-bond, acknowledged Service Changed indications on the stable keyboard identity; generic unbonded app identities were already schema-specific. Focused pairing, HID owner, real ATT/HID transport and Keyboard UI host tests passed; standard build used 1,408,720 resident flash bytes. App stack, signed OTA package and interrupted-write recovery passed. Next: a saved-TV reconnect and arrow key on this candidate. Actual TV results remain pending.

2026-12-01 - Published standard Pico 2 W Preview 24. Bluetooth Settings now wakes an idle radio when forgetting a saved pairing, keeps the confirmed peer selected during wake, and reports the outcome. The work peer was successfully removed on the previous firmware by reopening Settings. Host pairing and data-transport tests passed, including idle wake and preservation of a second bond. Standard firmware built at 1,406,888 bytes. Signed package verification and OTA recovery tests passed. Hardware acceptance for the fixed path awaits the next ordinary device removal.

2026-12-01 - Dedicated receiver input layouts belong to PicoOS apps. The paired receiver accepts bounded HID field descriptions over the existing BLE client ABI, rebuilds the USB report descriptor on commit, and forwards report IDs and payloads. Default keyboard, pointer and media operation uses the built-in layout. Profile changes use a USB detach/attach; a matching profile skips it. Layouts are volatile and supplied on connection. Keyboard 0.8.0 is published in App Repo (99799b3). Standard Pico 2 W package/stack checks and Raytac UF2 build/verification passed. Host tests cover a joystick descriptor and report bytes, rejection of incomplete/oversized fields, commit retry and keyboard UI. Next: install the receiver image at the shop and confirm the host enumerates the default and changed layouts. Physical acceptance pending.

2026-12-01 - Standard Pico 2 W Preview 23 and Keyboard 0.7.0 published. The user confirmed the home Google TV connected on its first attempt with Preview 22. Media mode forwards typing and arrows, maps Esc/Home/F1-F5 to consumer controls, and restores the last mode per bonded direct Bluetooth host. USB cable and receiver sessions default to keyboard. Next: check a media key and saved mode on the TV, then install and exercise the Raytac receiver UF2 at the shop.

2026-12-01 - Google TV discovered PicoOS Keyboard and compared a code, but remained on Pairing after the Calc saved the bond on build 18. The incoming BLE HID setup now closes enrollment and keeps its encrypted link available for host service discovery for up to 60 seconds. Selecting the same saved host in Keyboard can reuse the connection, recheck its security and restore subscriptions. Host tests cover report-map reading, subscription before app launch, explicit selection and input on the same link, bounded cleanup and invalid pairing. The standard Pico 2 W firmware built. Google TV pairing completion and typing await device testing.

2026-12-01 - The user measured pinned Calculator opening in about 2 seconds on the shop Calc with PicoOS 18, down from about 6 seconds before the pinned-launch change. These are approximate user-observed launch times. D&D Companion has a separate host SD-read measurement; its on-device timing for this change remains unmeasured.

2026-12-01 - Local signed PicoOS 18 installed and verified on the shop Pico 2 W; launcher screenshot confirmed startup. Matching pins skip both SD code images and relocation target reads. A journal-bound 128-bit SHA-256 tag covers the published trailer, code ranges and remaining startup bytes; relocated flash code and SD-backed resources retain their integrity checks. Older pins acquire the tag after one verified launch. Six host suites passed, including stale updates, modified initializers/resource index, reads forbidden across code ranges, and interrupted defragmentation. Actual D&D package in the host loader read 115640 SD bytes pinned vs 378104 unpinned. Next: on-device timing after the first launch of an existing pin.

2026-12-01 - Local signed PicoOS sequence 17 on the shop Pico 2 W advertises HID keyboard appearance (0x03C1) together with the HID service and complete name during BLE host pairing and saved-host reconnect. Bluetooth manager and transport host tests passed, including the exact 28-byte pairing advertisement. Standard firmware checks and flash verification passed. LCD capture confirmed the launcher. Next: check discovery and text input on the HDMI Google TV device.

2026-12-01 - User accepted the receiver pointer pacing in Keyboard 0.4.4. Keyboard 0.5.0 now saves the selected connection type using private versioned settings, launches paused, and shows separate connection setup and active keyboard/mouse controls. Host UI tests cover saved routes, cancelled and corrupt preferences, output activation and bounded redraw. The standard Pico 2 W package passed the stack budget and builds at 114360 bytes. Installed on the shop Calc. Independent SD readback matched the package size and SHA-256. Next: user feedback on the layout.

2026-12-01 - Shop Calc and Raytac receiver: user confirmed Shift+T then a produced exactly Ta and arrow motion reached Windows. USB log recorded ATT success for the keyboard and pointer; the recorded disconnect was initiated locally on exit. Keyboard 0.4.4 now sends the first queued report immediately and paces held-arrow repeats to receiver acknowledgments. Three host suites passed, including delayed acknowledgments with button press/release during motion. SD readback matched all 114268 bytes. The remaining check is how far the pointer travels after arrow release on the new build.

2026-12-01 - Corrected the Raytac receiver ATT write authorization. The S140 6.1.1 reply now includes update, offset, length and the accepted bytes. A reply submission failure schedules neutral HID reports and disconnects the link. Installed on the shop receiver; Windows enumerated the keyboard and mouse. Host checks covered Shift+T, all-keys-up, pointer motion, USB busy retry and authorization failure. Next is physical delivery using the saved bond.

2026-12-01 - The Calc Bluetooth settings screen confirmed the radio was disabled during the initial receiver pairing failure. The user enabled it and used the receiver. Keyboard 0.4.3 passed on-device package readback. Local signed standard PicoOS sequence 16 was flashed and verified. The input policy now matches printable shifted/unshifted labels on release. Receiver diagnostics record ATT write status, report length and disconnect reason. The reported mouse motion failure and intermittent disconnect are under hardware investigation.

2026-12-01 - Shop MDBT50Q-RX triple-click LED confirmed. The Calc showed PAIRING FAILED with Keyboard 0.4.2. The 0.4.3 host UI checks cover automatic selection of a single receiver, explicit selection among several and the disabled-radio message. Physical enrollment and reconnect remain open.

2026-12-01 - Triple-click receiver UF2 installed on MDBT50Q-RX. Windows reported the HID keyboard and mouse OK. Keyboard 0.4.2 verified on the shop Calc. Host checks covered switch bounce, held input, exact and expired two-second windows, and timer rollover. The physical triple click and live Calc pairing remain to be checked.

2026-12-01 - Installed sequence 15 and Keyboard 0.4.1 on the shop Calc. The receiver and Calc now carry matching builds. First physical enrollment and input/reconnect checks remain open.

2026-12-01 - Raytac receiver USB enumeration passed on Windows (two HID interfaces). Standard Pico 2 W sequence 15 and Keyboard 0.4.1 implement 30-second button enrollment. Boundary, single-use and saved-bond host checks passed. Physical Calc enrollment, key/mouse delivery and saved-bond reconnection remain pending.

2026-11-30 - Network Scanner 0.3.0 and the local sequence 13 standard Pico 2 W candidate add interface-selected DNS-SD browsing alongside BOOTP. Shop PC packet replay identified eight hosts, including two printers, Breakroom TV and the file server. Both interface paths have host coverage. Device-side discovery on each physical interface is a separate acceptance check.

2026-11-30 — Network Scanner 0.2.0 adds a startup interface choice, numerically ordered inventory, observed DHCP names, persistent MAC labels and profile graphics. Hardware acceptance remains pending. General mDNS/SSDP advertisements are outside the current app-facing UDP service.

2026-11-30 � Standard Pico 2 W sequence 12 is a local firmware-only candidate. The signed OTA is 1,314,528 bytes with zero app bytes. Device adoption requires a one-time Pico BOOTSEL update because the earlier protected bootstrap rejects empty app payloads. The legacy public channel remains on 11. Next is device acceptance of the new bootstrap and firmware-only OTA before Stable promotion.

2026-11-30 � The standard board firmware contains its own HTTPS client for System Update. The OTA bundle omits the retired app, and the launcher skips existing copies by identity. On-device acceptance of the new resident path is pending.

2026-11-30 — Standard Pico 2 W Settings owns checking, staging and installation confirmation for PicoOS and controller updates. The matching 0.3.0 helper returns after verifying and closing the download. Host download and signed recovery checks passed. Next physical check is the download-to-confirmation transition on the new firmware.

2026-11-27 — Standard Pico 2 W Preview 6 avoids duplicate resource, recovery inventory and boot receipt reads. Network delivery updates the resource service; the two recovery changes ship in the BOOTSEL bootstrap. The current hardware acceptance batch remains open.

2026-11-26 — Implemented the network-to-controller installer in PicoOS Preview 5 and System Updater 0.2.0. Controller build 53540114 includes a classic 64 KiB install image, an application-only PCU and corresponding source. The next hardware check is a network download, confirmed installation and controller identity/keyboard check in the existing acceptance batch.

2026-11-30 — On local build 7, the user confirmed the App Store downloaded Network Scanner over Wi-Fi and completed a fresh install on the standard shop Pico 2 W. On-card filename inspection and updating an existing app in a custom folder remain open.

2026-11-26 — Preview 4 adds readable filenames to new App Store installs. Verified on the host with actual store downloads and the resident installer, and built for the standard Pico 2 W. Inspect the resulting SD filename during the pending grouped physical acceptance.

2026-11-26 — Standard Pico 2 W App Store preview 3. The signed 32-app catalog, anonymous HTTPS installation, renamed-app upgrade, resident storage transaction, and coordinated OTA recovery passed on the host. Physical installation, interruption and launch on this candidate still require one grouped acceptance session. See [App Store](APP_STORE.md).

2026-11-26 — Standard Pico 2 W signed network update preview 2 was published to the public PicoOS-Releases repository. Source and the Windows CNG signing identity stay private. The resident and recovery cross-builds, all 31 coordinated app packages, sparse UF2 checks, and an anonymous download through the updater TLS client passed. The production installer running against FAT32 on a RAM disk rejected altered firmware and apps, resumed after a torn sector, restored a renamed app from its backup and committed the receipt only after verifying installation. First-install BOOTSEL, physical interruption and the boot into the new release remain pending. Stable has no published release.

2026-11-26 — Canon CHMP discovery, visible unsupported profiles, and bounded
PWG Raster over IPP are implemented in Settings and the resident Print API.
Host coverage includes a complete raster upload and a printer rejecting a job.
Physical discovery and paper output on the user's TR7020a remain open.

2026-11-26 — Settings printer discovery no longer needs a contiguous resident
heap allocation for the discovery workspace. Host tests cover exclusion during
app use and failed cleanup. One scan on the reporting network remains pending.

2026-11-26 — Network Scanner uses interface-scoped ARP, BOOTP/DHCP observation and TCP checks on W5500 Ethernet or CYW43 Wi-Fi. Its device list, interface selection, subnet port search, selected-device range, cancellation and scoped routing have host coverage. Physical acceptance is pending on both interfaces, including whether an unaddressed DL-EN1's broadcast reaches the Calc on the selected LAN.

2026-11-26 — Text selection and Ctrl line jumps are implemented in SDK fields, active DataGrid editors and Calculator. Host checks exercise editing and wrapped selection rendering. Physical acceptance is pending. Cross-app clipboard storage remains open.

2026-11-26 — The package toolchain, catalog and normal loader implement opt-in interface startup. TCP route selection, wired-only demand, independent Bluetooth, standby and abort cleanup were exercised on host. The standard build and five affected packages passed. The remaining hardware check is a cold-radio app launch.

2026-11-26 — The resident Alt+B battery popup covers the launcher and foreground apps. Qualified battery state, timeout, dismissal and pixel restoration are host-tested. Physical display restoration and gauge indication await the coordinated PicoOS and controller update.

2026-11-26 — Resident LCD brightness shortcuts are implemented in the common keyboard poll path. Host coverage exercises held and sticky Alt on the extended controller stream. Physical acceptance at the launcher and in an app is pending.

2026-11-25 — D&D Companion large-roll watchdog report belongs to the foreground app. The 0.3.4 standard-board package passes host and cross-build checks. The recorded watchdog has no instruction address. Physical roll timing and recovery verification are open.

2026-11-25 — AXP2101 battery reporting and percentage-only Diagnostics built for the standard Pico 2 W and controller 53540113. Host regressions cover the observed 1% reinsertion discrepancy, real low readings, failed reads and charge completion. Actual reinsertion and pack accuracy remain unverified. See [Hardware](HARDWARE.md).

2026-11-25 — Standard Pico 2 W everyday firmware 810569D4 passed flash verification. Provisional resource format 0.5 validates executable data and the chunk digest index once at launch. Host tests exercised corrupt chunks, strict installation and same-file resource binding. The original D&D Companion stopwatch measurement was 15.89 seconds.

2026-11-25 user-configured inactivity invokes foreground standby. Host tests cover deadlines, wake rearming, held keys, transfer deferral, persistence and Settings pagination. The user confirmed 15-second automatic entry, short-Power wake and resumed editing of the retained note on battery with standard firmware 8666264A.

2026-11-25 timed DORMANT hardware wake was demonstrated by the three-slice SRAM test on the standard Pico 2 W after correcting the reference clock. The original candidate failed physical short-Power wake.

2026-11-25 standby: amplifier disable, suspended scan suppression, CYW43 power removal and timed RP2350 DORMANT are implemented in a paired standard-board candidate. On-device sleep residency, USB/radio restoration and battery-current comparison are open. See [the grouped acceptance check](SUSPEND_SERVICE.md).

2026-11-24 Feature Fit CSV repeat-import failure is app-side: existing directory
was treated as an error. v0.1.1 validates/reuses the staging directory; actual-app
regression fails before/passes after, including F7/button, preservation and errors.
Title enlarged/orange with reviewed layout. No OS/controller/ABI changes; device
picker recheck pending. See ../proofs/FEATURE_FIT_2026-11-24.md.

2026-11-24 follow-up: anonymous SMB Settings test failed on6358B4E because test()
duplicated authentication and did not acquire/wait for Wi-Fi. It now reuses
connect(), with checked cleanup and cancellable root stat. Actual-method host
regression and standard cross-build pass (FB8B6DB0). Calc recheck pending;
earlier native PC login is not device Settings acceptance.

2026-11-24 anonymous SMB implemented and installed (SHA6358B4E). Empty USER,
PASSWORD and DOMAIN explicitly mean anonymous; accidental nonempty secret/domain
without a user is rejected. Named empty-password accounts remain supported.
Field-specific form errors, codec/UI regressions, standard build and clean device
startup pass. Native same-library anonymous server login/root stat pass. One
Calc TEST CONNECTION remains pending; no PC/server security changes or ABI break.
See ../proofs/SMB_ANONYMOUS_2026-11-24.md.

2026-11-24 Feature Fit app implemented and USB-installed, with no resident OS,
controller or ABI change. Native 2D/3D geometry, three fitting objectives,
SD-paged library and Shared/SMB CSV import use existing services. Analytic,
parser/mapping/bounds and real-app UI/storage/cancellation tests pass; Windows
home-screen workflow and standard Arm resource gates pass. Physical app fitting
latency and human visual acceptance remain pending, not a reopened OS matrix.
See ../proofs/FEATURE_FIT_2026-11-24.md and ../apps/feature-fit/README.md.

2026-11-24 battery-only sleep timing race fixed in installed73D2476B, physical
60second launcher sleep/wake recheck PASS by user. FAULT1 PC100B2F26 maps to FreeRTOS catch-up's pre-lock assertion
when the other core suspends scheduling after rendezvous. HAL now holds the
scheduler lock while queuing missed ticks under the ISR lock; normal resume
processes elapsed deadlines. No RTOS dependency patch, app/controller/ABI change.
Focused regression reproduces before and passes after; standard build/startup
pass. Scoped assertion regression closed, independently of gauge validity
and measured standby power. See ../proofs/STANDBY_2026-11-24.md.

2026-11-24 battery reporting reopened:77% removed /1% reinserted after2hours
off-device. Existing battery byte is direct PMU SOC plus charging bit, without
independent sample validity/settling or battery-voltage telemetry. Establish
insertion/power order and compare raw SOC/voltage/presence before any correction.
Do not infer actual consumed mAh from this or the earlier overnight percentage
drop. PMU charging and low-battery protections unchanged; no fix claimed.

2026-11-24 corrected48A36603 active TCP sleep/wake physically accepted for
Ethernet-only and Wi-Fi-only: independent before/after echoes with fresh sockets,
no replay/reset, user confirmation and normal app return. Scoped gate closed;
measured standby drain remains separate. See network sleep proof below.

2026-11-24 active-stream sleep exposed a TCP router lifecycle bug: retained app
handle read reached released backend after wake. Clear established state before
suspend cancellation/checked close; both forced providers, failed-close retry,
read/write-before-status and explicit reconnect now covered by actual-router
regression. Four suites/build pass; candidate48A36603 installation/recheck in
progress. Physical active-network acceptance remains open; see
../proofs/NETWORK_SLEEP_WAKE_2026-11-24.md. No controller or app contract change.

2026-11-24 update: shared PSRAM/W5500 full-bank retention and paired65537B payload
physically passed with independent PC verification, clean release and stable
post-return memory. Ordinary shared-memory owner integration remains separate.
Wired-only startup exposed an uninitialized CYW43 lock in network maintenance;
actual regression reproduced/passed, corrected everyday SHACDB2A0AA now installed
with clean startup. Test settings restored; controller/apps/PC network unchanged.
Evidence and next network sleep/wake plan: ../proofs/SHARED_PSRAM_W5500_2026-11-24.md.

**2026-11-24 current stage: everyday beta authorized by the user.** Installed
SHA72C8B76D/ABI0.28/layout4/controller53540111 and28 matching apps are the baseline.
See [Beta status](BETA_STATUS.md) for the current feature/backlog inventory.
Everyday services, including Bluetooth, are compiled and available under existing
saved settings and ownership policy. Shared PSRAM and physical generic I2C/SPI
profiles remain separate hardware work, not closed gates. Existing accepted
controller/RTC/recovery and wired keyboard/mouse checks remain accepted. Older
candidate/pending notes below are historical, not requests to repeat those tests.

2026-11-24 USB recognition and basic wired keyboard/mouse physically accepted:
user typed from Calc, approved mouse behavior here, then confirmed operation
on the previously failing PC. Close the Code43 descriptor/Enable blocker;
retain existing implementation and regression gate. No new development or
repeat physical check required for this batch. Bluetooth/power gates unchanged.

2026-11-24 mouse/USB-order candidate installed/readback-verified with all28
matching ABI0.28 apps. Development-PC keyboard+mouse enumeration and clean
launcher PASS; affected-PC Code43 invalid-configuration retry and physical
mouse behavior remain pending. No further implementation gap identified for
this scoped batch; no claim that other OS/Bluetooth/power gates are complete.

2026-11-24 USB descriptor ordering corrected locally after affected offline PC
still failed recognition. Numerical interface order and linked-binary validation
are implemented/built; affected-host enumeration is unresolved, not a proven
driver/internet issue. Corrected mouse candidate remains uninstalled while the
Calc is away. See ../proofs/USB_ENUMERATION_2026-11-24.md.

2026-11-24 wired pointer implementation is complete as a local ABI0.28 candidate:
resident composite USB keyboard+mouse, shared report owner/queue, both-interface
cleanup, and Keyboard0.3.0 Mouse Mode. Existing Bluetooth pointer API also used.
Seven scoped suites, full host consumers, standard firmware and28 native
packages/stack/validation pass. Render inspected. Device away; installation,
USB enumeration and physical pointer/drag feel remain pending. No controller
update required; prior accepted functionality is not reopened. See mouse proof.

2026-11-24 USB keyboard host-suspend handling implemented/installed: retains
connection and owner, advertises permission-gated remote wake, preserves first
input, and revokes on new enumeration. Keyboard0.2.1 handles pending Enable and
manual-wake refusal. Three focused suites and both firmware/app builds pass;
Windows enumeration healthy. Affected-PC physical retry is pending, with no
claim that its original failure was conclusively diagnosed. See USB proof.

2026-11-24 indicator gap addressed: Pico heartbeat and controller PC13 power
indicator now mask output during sleep and restore desired state after wake.
PMU charging/low-battery warning/cutoff behavior is preserved and tested.
Five focused suites and both standard builds pass; coordinated installation/
readback PASS with exact53540111 identity and clean startup. Only the new LED
visual check is requested for this change.
Previously accepted panel/text retention, hardware-SLEEP and USB reattachment
remain accepted; actual current/overnight drain and scoped active-network
reconnect remain open. See ../proofs/STANDBY_2026-11-24.md.

2026-11-24 standby power gap: prior state retention was accepted, power savings
were not. LCD sleep, demand-inhibited wireless shutdown, W5500 PHY sleep, joined
workers, bounded dual-core SLEEP with RTOS time restoration, and controller WFI
are implemented in the new candidate. No GPIO wake wire means bounded controller
polling remains; USB connections and active DMA prevent exclusive sleep. No
SRAM-losing Pstate or controller STOP. Actual board current/overnight drain,
panel retention and wake remain physical gates; see ../proofs/STANDBY_2026-11-24.md.

2026-11-24 Dice Roller0.2.0 supersedes the initial drawings after user review:
all standard die geometry now projects validated solids resting on faces;
D20 moves toF1, color preference/per-type random backup schemes persist,
PCT implements confirmed percentile semantics, and ? intercepts help before
editing. Six scoped suites plus native package/stack gates pass; app renders
reviewed. No OS/firmware change or physical acceptance. Schema2 explicitly
rejects/preserves prior history. See ../apps/dice-roller/PROJECT_TRACKER.md.

2026-11-24 Dice Roller0.1.0 app implemented on existing ABI/services: bounded
expressions and aggregate dice pools, unbiased entropy, individual outcomes,
polyhedral drawing, bottom editor and recoverable20-command history. Five
focused host/headless suites and standard native package/stack checks pass;
actual-entry-point rendered layouts reviewed. Interactive emulator capture
timed out twice; USB absent. Installation, interactive review and the grouped
physical app check remain pending. No missing OS implementation or new firmware
feature is implied. See ../apps/dice-roller/PROJECT_TRACKER.md.

2026-11-23 Settings organization implemented: shared semantic row order for
firmware/emulator, grouped flat list, wrapping navigation, Accessory Mode name
and contextual restart hint. Existing device partial redraws retained. Focused
Settings test passes, emulator and standard firmware build/stack gates pass.
USB absent; installation and physical visual acceptance remain pending. Optional
accessory ID EEPROM is explicitly future work, not an implementation commitment.

2026-11-23 Calculator0.9.1 adds RAND/RANDINT using the existing resident random
service. No OS/ABI change. Engine and actual-app host tests and standard native
package/stack checks pass; deployment/physical acceptance pending USB reconnect.

2026-11-23 SSH app recovery gap corrected in0.3.3: older schema3 was rejected by
the hostname schema4 app with no recovery UI. Explicit archive/reset now preserves
original data and requires confirmation, with connections blocked on failure.
Focused actual-app and baseline SSH tests pass; package installed and verified.
Physical recovery/re-entry remains pending. See ../proofs/SSH_RECOVERY_2026-11-23.md.

2026-11-23 NET-4 closed: numeric fallback, forced-route behavior and saved
nondefault route across Pico restart accepted. User restored Automatic. Earlier
deployment/persistence-pending statements below are historical. See
../proofs/TCP_WAKE_2026-11-23.md.

2026-11-23 input-lag physical recheck PASS: user accepts launcher/TCP typing
response and unsent-text suspend/wake; log lights=ready/app return0/zero wire
errors. This supersedes pending input recheck below. Evidence:
../proofs/INPUT_LATENCY_2026-11-23.md.

2026-11-23 system-wide input lag: user confirms both launcher and TCP affected.
Pico foreground empty Power checks no longer wait on the controller I2C mutex;
worker publishes requests through atomic latch. Busy-bus queue-delivery and
suspend-event host checks pass, firmware built/verified/installed with clean
startup. Human responsiveness/sleep-wake recheck pending. Controller0F,10kHz
wire timing and application binaries unchanged by this fix. See
../proofs/INPUT_LATENCY_2026-11-23.md.

2026-11-23 numeric TCP routing physical follow-up PASS: Ethernet failure then
idle-Wi-Fi wake/connect in6310ms on first attempt. Forced-route outcomes pass.
The30sec TCP Terminal budget accommodates the measured4.4sec radio wake plus
wired attempt. DNS and nondefault preference reboot persistence remain separate.
Idle port445 reset reproduced with a PC-only control; not evidence by itself of
a PicoOS failure. Evidence: ../proofs/TCP_WAKE_2026-11-23.md.

2026-11-23 TCP first-use follow-up: routing and radio-demand services are
implemented. Physical route-choice check exposed a failed first Automatic
connection followed by success on retry. Idle Wi-Fi at launch is recorded;
failure cause remains unconfirmed. TCP Terminal0.2.3 now supplies a30sec total
budget for wake/DNS/fallback; Pico foreground timing logs are installed with
clean startup. Three focused host suites and standard builds pass. NET-4 remains
open for a cold-radio first-attempt recheck, not a new transport implementation.
See ../proofs/TCP_WAKE_2026-11-23.md.

Current 2026-11-23 controller status (supersedes historical entries below):
- Normal RTC/shutdown startup activation implemented in0F, five focused cases
  and both cross-builds pass. Installed/readback-verified; no test-enable step
  required. Normal-boot hardware RTC/OS-clock/power-ready observation PASS
  without admission or reseed. Normal Settings shutdown/wake check PASS (user:
  good); corrected-time second cycle and post-wake RTC/OS readback PASS. Initial
  hours-offset cause unknown. Fresh-clock shutdown race found separately; Pico
  barrier correction passes focused tests/build, is installed, and RTC readback passes.
- Foreground suspend retention/lights/no-key-replay now physically PASS on0E.
  A3sec wake delay was an OS PWM-readback comparison bug, not keyboard loss.
  Pico correction installed; focused tests and human wake-latency recheck PASS.
  Log lights=ready,9936 bus exchanges/zero errors. Suspend retention check closed.
- Most recent: interrupted-update physical recovery PASS; the0E foreground
  suspend implementation is built/host-tested and installing for the remaining
  app-state retention check. Earlier pending/failure entries are historical.
- Latest physical result: corrected0D graceful soft-off/wake passed grouped
  lights/button/launcher/arrows check; RTC retained/ticked without reseeding,
  and SD sentinel checksum is unchanged. STOP/current and foreground suspend
  remain unproven/unimplemented respectively. Interrupted-update check next.
- New required implementation: state-preserving foreground suspend/resume on
  short Power, no confirmation/app exit, preserving Pico RAM; explicit Settings
  shutdown remains separate. See SUSPEND_SERVICE.md. Not implemented yet.
  RTC read/set/tick and Pico-reset retention physically passed. Graceful
  shutdown physically failed;0C diagnosed unopened USART2 logging within PMU
  enableIRQ. Local logging adapter0D software tests/builds pass and PCU is
  staged; cold start/physical correction check pending. Interrupted-update
  recovery and soft-off/STOP wake remain physical acceptance gaps.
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


Latest2026-11-23: full08/09 controller application writes and verification pass
on corrected resident. Ordinary polling still fails; captured HAL state matches
actual-library STOP/RXNE/listen-rearm regression. Event-wrapper fix tests pass,
build0B pending installation. Callback-only0A rejected before installation by
compiled-image audit. Handoff and normal-input acceptance remain open.

2026-11-23 current development: resident STOP/ADDR ordering, stock HAL BTF
completion and exact-package warm-session resume are implemented and tested.
Candidate53540108 builds; compiled IRQ wrapper is verified. Corrected resident
ROM installation/full readback now passes, with app/metadata erased and upper
64KiB unchanged. Matching Pico and PCU are installed; normal-switch boot/full
transfer/input acceptance remains open. Factory restoration is proven;
it is not completion of the requested controller development.

Recovery closed2026-11-23 on FACTORY keyboard controller: full restore/readback
matches original, user completed grouped normal startup check, USB responds,
queued custom update removed with hash safeguard. Custom I2C transport/update
remains open; next work must diagnose the bus fault before another installation.

Latest2026-11-23: remaining controller bus fault reproduced during cold update,
6912 bytes written then SCL held low. Factory controller has been restored and
independently readback-verified; user input check pending. Custom updater and
framed transport remain unaccepted; no optional controller services admitted.

2026-11-23 latest: controller recovery is OPEN. Basic grouped keyboard checks
passed before the diagnostic self-update attempt; that update failed and remains
queued. Pico update sender now has a tested600sec bound appropriate to10kHz and
accurate failure telemetry. Cold retry pending after warm restart refused the
old resident session. No custom controller readiness claim; keep case open.

2026-11-23 exact-unit correction: CPI2.0 carries CKS32F103RBT6/128KiB.
Two complete factory backups match and the stock code matches BIOSv1.7.
Old resident updater's64KiB-only admission rejects this chip. Source now selects
CKS RB explicitly with unchanged lower64KiB bounds; focused tests/cross-build
pass. New CKS candidate is separate from old bundles. Factory write/readback
pass, followed by restored stock boot. Custom combined write/readback passes,
but its first normal boot FAILED. Two resident startup defects were corrected;
normal boot now detects the keyboard but input then stalls. Stock10kHz Pico-side
diagnostic installed to isolate the framed bus failure; physical result pending. Custom
acceptance remains open. See STM32_RECOVERY.md.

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


Updated 2026-11-21. Standard Pico 2 W only; factory STM32 firmware remains in use.
The historical audit and original detailed controller backlog are preserved in
[PREHARDWARE_AUDIT_HISTORY.md](PREHARDWARE_AUDIT_HISTORY.md). Its old statements
that native apps, printing, SMB or W5500 are locked are superseded.

For current physical results and outstanding tests, use
[FIRMWARE_READINESS.md](FIRMWARE_READINESS.md). This file lists implementation,
not another duplicate hardware checklist.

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

Current Ethernet policy: general10Mbps HALF for static/DHCP startup and Save,
installed in979C8356; no switch-brand special case. TemporaryAUTO/100-half options
remain. Actual DL-EN1 BOOTP assignment/TCP M0 and default startup readback passed;
AUTO/100Mbps failure cause remains unresolved. See
`../proofs/ETHERNET_DEFAULT10_2026-11-20.md` for latest evidence.

TCP fallback update5103E004 is built/prepared, not installed (COM11 absent).
Per-open routing, saved Automatic/Ethernet-only/Wi-Fi-only settings, bounded
initial fallback and no-replay cleanup are implemented; eight focused suites
pass. Physical deployment/acceptance is NET-4, not missing software. See
`../proofs/TCP_FALLBACK_2026-11-20.md`.
Prepared3A4F478A also adds wrapping main Settings, explicit KB light
labels and persistent independent LCD brightness using the stock controller.
No missing STM32 implementation blocks this control; physical brightness and
restart acceptance remain. See `../proofs/SETTINGS_LIGHTS_2026-11-20.md`.

Prepared2DBB5660 adds the safe-mode blocked-launch footer correction and
visible F1 boot-fault details. It is not installed. Home printer scan restart
reported2026-11-20 remains unresolved; parser tests passing and a successful
second scan do not close PRINT-1. No confirmed missing printer-model support
or cause justifies rewriting discovery yet. See
`../proofs/PRINTER_RECOVERY_2026-11-20.md`.

Latest prepared35497D7E selects physical events from recognized stock-derived
protocol 1.2 controllers; factory input remains stock FIFO. Sequence/overflow/
reset recovery and coherent Caps are implemented. Matching STM32 candidate
47,472 bytes cross-builds; neither image is installed or physically accepted.
See `STM32_STOCK_ROADMAP.md` and `../proofs/CONTROLLER_INPUT_2026-11-20.md`.

| Area | Current implementation | Remaining software / integration |
|---|---|---|
| Launcher, native loader, managed flash, controls/files/resources | Implemented and physically exercised in everyday firmware | Fix demonstrated defects; no core rewrite or repeated pin/defrag matrix required. |
| SD startup recovery | Initial retry, idle late admission, restored service bindings | No hot-swap contract. Later power-loss acceptance is separate from implemented recovery. |
| Wi-Fi, Ethernet, UDP, SSH transport | Saved DHCP/static settings, bounded Ethernet DHCP, per-connection TCP route/fallback, app-owned Ethernet UDP; link observer and explicit PHY comparison | Actual Keyence BOOTP/TCP passed using general10-half default. AUTO/100Mbps failure cause remains unknown. TCP fallback physical acceptance is NET-4. Numeric IPv4 contract remains; no general DNS lookup or established-session migration. |
| SMB and printing | Enabled in everyday firmware after bounded-enumeration and combined acceptance | Runtime memory observations and targeted resilience work; no missing production unlock. |
| USB keyboard | ABI0.22 app-scoped service, CDC/HID/reset descriptors and native app; user-confirmed actual chat typing | Explicit release/exit/disconnect acceptance remains, not missing OS service code. |
| Runtime diagnostics | Task stacks/RTOS heap plus separately locked libc snapshots; linked audit and bounded device service/recovery checks pass | Longer defined workloads remain; sampled availability and linker headroom are not continuous peaks. See ../proofs/OS_READINESS_2026-11-20.md. |
| Bluetooth | ABI0.25 public HID/selected host, Keyboard app, ordinary Settings enable/pair/alias, generic app-defined GATT, bounded owner/queues and demand radio | Physical counterpart/privacy reconnect, coexistence and runtime high-water acceptance. See BLUETOOTH_HID_API.md and APP_DEFINED_BLUETOOTH.md. |
| Mainboard PSRAM | ABI0.21 buffered service, isolated physical8MiB/retention/cancel checks, aligned bus/HAL host tests | Simultaneous W5500/PSRAM physical acceptance and safe everyday admission remain. Isolated success is not shared-bus proof. See MAINBOARD_PSRAM_PLAN.md. |
| Generic I2C/SPI | Typed broker, simulator and guarded physical HALs | Approved endpoint profiles and physical admission beyond the specific working W5500 route. No arbitrary pin access. See ACCESSORY_IO.md. |
| Stock-derived STM32 | Pinned stock board support, bounded I2C extension, physical keys/Caps, guarded FIFO; RP input/recovery, actual F103 RTC and gated stock-board soft-off/STOP/wake candidate cross-built | Verify loader/factory restore, then grouped input/100kHz, RTC and power/wake/current acceptance. Settings and admitted physical-button shutdown are bound through cooperative app exit and checked worker/file cleanup. Stock forced-off/charging retained. No physical GPIO allowlist; see STM32_GPIO_INVENTORY.md. |
| Screenshots | Everyday capture-only service; explicit separate test-input variant, capability-aware PC client | Windows capture utility is implemented/offline-checked; live GUI capture acceptance remains. Existing PowerShell client works; no framebuffer required. See REMOTE_UI_TEST.md. |
| IR and RS-232 | IR host foundation; serial accessory plan | Device-specific hardware/driver projects. Universal Remote work remains excluded. |

## Work policy

- Preserve accepted results; reopen only the scope affected by a change or failure.
- Keep missing implementation distinct from counterpart-dependent acceptance.
- Do not enable shared GPIO profiles, custom controller firmware or Bluetooth
  pairing without their recorded prerequisites.
- Total OS flash expansion beyond1.25MiB is authorized if necessary. Preserve
  layout/data safeguards; SRAM limits are a separate measurement, not the old
  flash allowance under another name.
- The next unattended queue is [UNATTENDED_TEST_PLAN.md](UNATTENDED_TEST_PLAN.md).
# Latest 2026-11-23 controller update

Interrupted-update hardware acceptance is now PASS on the standard Pico2W /
CKS32F103RBT6 unit: intentional power removal, automatic verified rewrite,
clean0D startup and unchanged SD sentinel. No switches/disassembly needed.
Foreground suspend implementation0E is built and focused-host-tested; physical
app-state retention remains pending. Measured standby/STOP savings remain open.

