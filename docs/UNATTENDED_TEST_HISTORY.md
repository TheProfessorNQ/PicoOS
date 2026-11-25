> Historical snapshot archived 2026-11-20. Earlier pending/current statements may be superseded; use [UNATTENDED_TEST_PLAN.md](UNATTENDED_TEST_PLAN.md) for the current state.

# Unattended development and acceptance plan

Started 2026-11-18 after actual Calc screen capture and remote input became available.
This is a working queue, not a claim that all listed features are complete.
Keep results/evidence beside each item; move an approval-dependent or hands-on
test aside individually and continue independent work. Do not wake the user for
approval. Do not repeat accepted pin/defrag/flash-edge tests without a new reason.

## Product decision: screenshots stay

User decision, 2026-11-18: retain screenshot capture in the final OS and later
make a small Windows application to retrieve/view/save captures. Planning only
for now. The existing test implementation is the proven starting point.

- Production screenshot support must be separable from injected keystrokes and
  other validation hooks. This decision does not authorize production remote
  input or removal of package/hardware admission gates.
- Windows app: select/discover the Calc port, Capture, preview at native size or
  integer zoom, Save PNG, clear progress/errors and disconnect/cancel handling.
  Serialize access with USB file transfer; preserve the user's filenames/data.
- Resident side: bounded row streaming, verified dimensions/content, timeouts,
  restore write configuration, no full framebuffer requirement, no screen damage.
  Consider a discoverable capture-only capability/version handshake before release.
- Validate while launcher/apps are active, while idle/dimmed and during network
  use; define honest busy/error behavior for applications that do not yield.
  Document that capture may expose whatever the screen displays and that a
  settled capture cannot measure physical flicker. No GUI implementation tonight.

## Execution rules

- Coordinate hands-on requests with device availability: never ask the user to
  operate the Calc during flashing/restarting or another exclusive operation.
  Explicit update announcements are optional; usable timing is mandatory.
- Universal Remote is excluded from this app-redraw migration and acceptance
  queue by the user's 2026-11-19 instruction. Preserve its ongoing app work.
- Standard Pico 2 W, factory keyboard. Preserve Calculator Slot2 and all user
  settings/documents. Use disposable names and back up anything before changing it.
- One serial owner at a time. Inspect captured state before dependent actions.
  No automatic replay of an unacknowledged key or externally visible operation.
- Physical Ethernet constraint (user confirmed 2026-11-19): the normal LAN
  cable cannot reach this PC/USB-connected Calc. Do not repeatedly request a
  simultaneous LAN cable and dual-USB setup. Normal-LAN DHCP acceptance needs
  a later battery-powered user check away from the PC (Pico USB disconnected),
  or an explicitly arranged alternative. The direct USB Ethernet adapter alone
  supplies no DHCP service. User is currently home and cannot change cabling.
- Prefer existing exact-admitted packages. Build/flash only for a justified fix
  or explicit test route, with verified backup/readback and matching package seals.
- No unattended power interruption, battery changes, STM32 flash, accessory
  activation, pairing requiring user interaction, or new physical wiring.
- Printer tests use captures/host renderers, not more paper/toner tonight.
- Network targets are existing authorized test hosts/shares or loopback fixtures;
  no broad network scanning or changes to CMM processes/network configuration.
- Keep builds at low priority and bounded concurrency. Record failure separately
  from unavailable infrastructure. Never report a skipped test as passed.

## Ordered work queue

### SSH live-display human follow-up, 2026-11-19

- [x] User reported the Raspberry Pi login, `seq 1 60`, Ctrl+Up/Down scrollback
      and normal shell `exit` sequence looked reasonable. No visual/input fault
      reported. Accept this physical checkpoint without claiming zero redraws.
- Long-duration connection soak and Ethernet remain separate gates. The TCP
  delayed-response report is still open and is not covered by this SSH result.
  SSH requested to remain open; no device operations performed while recording.

### Gage human measurement follow-up, 2026-11-19

- [x] User confirmed GO9.9 green, draft99/cancel restores9.900, and10.2 red.
- [x] Removed only disposable UI CHECK 2 through the app; original collection
      verified byte-for-byte against its backup. Calc left at launcher.
- [ ] Individual measurement-row flicker observed. Explicitly deferred by user
      to planned appearance redesign; do not troubleshoot this rendering now.
      This does not block moving to a different acceptance test.
      Evidence: ../proofs/UNATTENDED_2026-11-19.md and
      build/gage-human-20261119. No new app/firmware build.

### Thermal human-test regression, 2026-11-19

- [x] Reproduce/fix loss of uncommitted nominal when another field refreshes.
- [x] Use actual measured length in both expansion terms; add adjusted-minus-
      nominal deviation. Cover unequal dimensions and signed results in tests.
- [x] Verify focus-loss commits, invalid-draft retention, settings persistence,
      partial repaint and secondary-form transitions on host; standard native
      package/stack and matching restricted storage firmware gates pass.
- [x] Physical recheck of Thermal Adjust 0.4.0: type nominal, leave without
      Enter, change UUT temperature; confirm nominal remains and corrected
      measurement/correction/deviation are readable without full-page flicker.
      User confirmed the100mm/30C/20C/101mm example and all displayed results.
      Evidence: ../proofs/THERMAL_CORRECTION_2026-11-19.md.

Grind Quick Points typing/layout/reverse-focus/cancel human check passed. Do not
repeat it merely because Thermal needed a fix. Gage New-form typing/unit toggle/
reverse-focus/cancel and TCP Setup dropdown/edit/cancel/Send-caret checks also
passed with no full-screen flicker. Gage measurement/export and live terminal
output physical checks are separate; these focused checks do not close them.
SSH profile optional-name typing/caret, profile dropdown cancel/restoration,
Alt+Tab and F10 also passed physically; no connection or settings save was made.

### A. Establish and protect the test session

- [x] A1 Capture current Calc state and verify launcher, active firmware and USB route.
- [x] A2 Preserve existing app settings before workflow tests; keep secrets out of logs/captures.
- [x] A3 Verify protocol robustness not already covered: host malformed replies,
      duplicate/out-of-order capture rows, partial/lost capture, no stuck injected key.
- [x] A4 Capture repeated static screens and compare pixels outside the clock;
      check screenshot reads leave subsequent drawing intact.

### B. SSH resilience: first unresolved defect

- [x] B1 Reproduce separately: short reads, short writes, would-block reads,
      would-block writes, repeated rekey, sustained output. Check fixture itself.
- [x] B2 Diagnose/fix only the demonstrated fault; preserve locked dependency
      provenance and record any source patch explicitly/reproducibly.
- [x] B3 Run baseline auth/vault/migration/tamper/host-key rejection again only
      after relevant changes, then stress, peer-close and reconnect independently.
- [x] B4 Cross-build changed app, package/stack budgets, emulator update preserving data.
- [x] B5 Integrated Calc SSH profile/trust/password/PTY/UTF-8/F10/cleanup using
      authorized Raspberry Pi, if reachable and credentials available without approval.
      No unknown host-key acceptance: independently verify the expected fingerprint.
- [x] B6 Measure repeated session returns and memory margins. Test remote shell
      exit and reconnect; controlled idle/keepalive; retain reproduction for any stall.

### C. Actual Calc UI and application paths

- [x] C1 Launcher search/no-match/clear, list/grid, details overlays and global
      navigation with remote snapshots; avoid unnecessary favorite/recent churn.
- [ ] C2 Controls: disabled/boundary values, Slider range/ticks/readout, form focus,
      popup restore and data-grid editing/cancel. Snapshot equivalence plus host
      damage tests establish state, not physical repaint timing.
- [ ] C3 Calculator: arithmetic/errors/bracket completion, fixed menu shortcuts,
      caret boundaries, mode dialogs, graph/window/trace/table, lists/regression
      where a disposable dataset can be isolated. Preserve the user's existing data.
- [x] C4 Notepad: disposable UTF-8 note, symbol insertion, multiline edit/wrap,
      save/load/discard, missing-file/error/cancel, F10 and reopen, exact file readback.
- [x] C5 Character Map: inventory/search/navigation/selection/glyph legibility
      where package admission allows; rebuild rather than reinterpret obsolete ABI.
- [ ] C6 TCP: connect/disconnect/reconnect, invalid endpoint handling, clear and
      line-ending selection; controlled loopback fragmentation/peer close. Existing
      Keyence M0 exchange is already passed; do not spam the emulator gratuitously.
- [x] C7 Repeated alternating native app launches with real-screen checkpoints,
      XIP/SRAM coverage, F10 and resource cleanup/memory plateau. Keep existing pin.

### D. Files and network services

- [x] D1 USB transfer client interruption/checksum/maintenance exclusion only
      where new remote-UI interaction adds coverage beyond existing PFT proof.
- [ ] D2 SD file/import/export picker cancellation, sort/paging, UTF-8 names,
      overwrite/error behavior and cleanup using isolated test files.
- [ ] D3 SMB profiles/root confinement, SD-to-SMB/provider switching, interrupted
      large transfer/F10/reconnect with existing test share. Requires a matching
      feature build; defer only that route if memory/admission/approval blocks it.
- [ ] D4 PDF/rendered print data: host parse/render/byte comparison and spooler
      cancel/reconnect fixtures; no physical print jobs while user is asleep.
- [x] D5 Wi-Fi/time/status recovery via supported software controls only. Avoid
      host adapter resets or deliberate network outage affecting shop equipment.

### E. Regression and implementation audits

- [x] E1 Review newly added remote capture/input bounds, session cleanup, lifecycle,
      watchdog/stack impact and exclusion from ordinary firmware.
- [ ] E2 Audit current apps for unconditional redraws/unchanged-poll repaint,
      incorrect Backspace navigation and stale control API use; fix specific findings.
- [x] E3 Run relevant host/portable/native gates after changes; one broad host
      regression pass after this batch, with appropriate per-test timeouts.
- [ ] E4 Review remaining software backlog in FIRMWARE_READINESS/PREHARDWARE_AUDIT
      for independent work (controller recovery prerequisite, Bluetooth service,
      accessory admission); implement only safely bounded, justified pieces.
      Do not enable hardware whose wiring/identity is unverified.
- [x] E5 Update artifact hashes, docs, tracker and exact next-task handoff. Separate
      passed host tests, real Calc captures, deferred approvals and human gates.
- [x] E6 Leave Calc at launcher with connections closed, original settings restored,
      logs saved and no intentionally crashing/test-only disposable app left pinned.

## Deferred individually: reasons and prerequisites

| Item | Reason | Work that can still proceed |
|---|---|---|
| Visible flicker/backlight/physical keyboard feel | Needs user observation | Pixel equivalence, damage bounds and settled captures |
| Physical flash power interruption | Requires supervised power control/backups | Existing recovery host matrix and review |
| W5500/shared PSRAM/IR/serial accessories | Wiring and physical verification | Approved host/simulation and documentation only |
| STM32 integrated flashing | Factory recovery prerequisite and user hands | Recovery tooling inventory and isolated proofs |
| Bluetooth pairing/host behavior | Counterpart and interactive approval may be needed | Host lifecycle/alias/bond tests |
| Additional physical printer output | User cannot inspect sheets; toner preference | Host captures/rendering/spooler fixtures |

## Session evidence and discoveries

Append compact results here while working. Keep a failed prerequisite local to
its item; proceed to the next independent item rather than stopping the session.

2026-11-19 checkpoint: A1–A4, B1–B6, C1/C4/C7, D1 and E1/E3 have evidence in
`../proofs/UNATTENDED_2026-11-19.md`. B6 covers two real authenticated sessions
and a cached reopen, not an overnight multi-hour soak. D1 covers actual two-way
PUI/PFT exclusion and recovery; existing host transfer failure matrices remain
the evidence for file corruption/interruption. C7 alternates XIP SSH and SRAM
Notepad and confirms stable return margins, without repeating accepted pin tests.
The original134-test run's stale Controls fixture was fixed; final135/135 now
includes the new Character Map pixel oracle. Screenshot decoder10/10 passes.

C5/E2: Character Map's outdated SD copy and full-screen redraw were found and
corrected. Version0.3.0 is rebuilt/uploaded and passes actual category/page,
Backspace and exact restoration captures (Character Map has categories, not an
in-app search box; launcher search was tested). Shared SymbolGrid preserves panel backgrounds and clears unused cells;
Notepad is rebuilt with it. Existing user note and Calculator settings are backed
up and preserved. The disposable `overnight-test.txt` remains because PFT cannot
delete private `/data` files; do not weaken that boundary for cleanup.
Updated Notepad's picker restores its entire screen byte-for-byte after cancel.
Final installed storage-remote image7516449A; emulator/test artifacts are updated.
CLOCK was attempted and explicitly rejected TEST_LOCKED by this storage route;
WIFI_RECOVER was not submitted. Normal Wi-Fi and NTP remain working.

Additional TCP device checks pass: invalid IPv4 cannot be saved; cancelling
line-ending selection and the setup form restores192.168.1.100:64000/CRLF;
Clear updates the transcript and F10 returns cleanly. No new network request
was sent by these checks. C2/C3/C6 also retain earlier accepted physical/remote
results plus current host regression coverage; their remaining unchecked scope
is additional stress/error-path coverage, not a claim those apps are unusable.

E2 audit found other legacy full-page paths in Gage Worksheet, Grinding Tracker,
Thermal Adjust and Universal Remote. Thermal Adjust's migration is recorded
below; Gage Worksheet and Grinding Tracker still need their own migration/pixel
tests before device admission. Universal Remote is now explicitly deferred by
the user and must not be included in this cleanup. PDF Maker is the deliberately narrow diagnostic
the user chose not to retain as a normal app. Do not silently unlock/rewrite
accessory apps or replace separate app-conversation work while migrating them.
Character Map was the bounded correction completed in this batch.

Final handoff:135 host tests and10 decoder cases pass, all native packages build,
three standard-board firmware routes pass their gates, current emulator ZIP and
storage kit manifests verify51 and33 entries respectively. Device at launcher,
no app/connection/serial owner open. No intentional crash fixture/pin remains
from this batch; Calculator's pre-existing Slot2 pin remains. Next independent
work is selecting/building a remote file-exchange route with unchanged48KiB
headroom and strict package admission, then D2/D3/D5; retain the verified
storage-remote image as rollback. Do not claim that route already exists.

Remaining separate routes: file-exchange/printing are not enabled in the installed
storage-only remote build. D2/D3/D5 need an explicitly matching remote feature
route or their existing USB fixtures; don't pretend their earlier human checks
were rerun tonight. The replacement STM32 plan still deliberately requires
proven factory recovery before integrated firmware. C3 must preserve the user's
Calculator dataset; use existing host tests or read-only device paths until a
disposable dataset can be isolated. No physical print jobs are permitted tonight.


2026-11-19 morning continuation supersedes the previous installed-image handoff:
remote file-exchange route870F33A7 now exists and is installed, BIN1084240,
libc49344; all exact-admission/stack/flash/headroom gates pass. The known
storage-remote7516449A is preserved. The file-exchange USB test mask was missing
its diagnostics and now admits only FILES/RESOURCES/LOADER/CLOCK/WIFI_RECOVER/
SHARED/SMB. Six related host suites and six negative remote-build cases pass.
D5 is complete: restored UTC offset-300; real disconnect/reconnect/NTP in8.014s.
D2/D3 additional actual-device evidence: Shared paging and exact Previous-page
restoration, Backspace no-op, Escape parent/cancel, spaced4097-byte and empty
imports, rooted SMB export,2097153-byte import with independent host/server
hash match, F10 cancellation after487424 bytes with no partial/final file, and
successful27-byte SMB import afterward. PUI/PFT exclusion also passes this route.
C2 extra actual Slider tests: both endpoints produce identical images after
outward keys; zero/one tick and hidden value layouts verified. Remaining D2/D3
unchecked scope is extra Unicode/error/conflict-picker coverage; the earlier
backend matrices are not being silently rerun or invalidated by this update.
Private diagnostic imports and isolated /shared/ui-check-20261119 fixtures are
retained as evidence; PFT's private-data write/delete restriction stays intact.
Calculator Slot2 app flash and original Calculator settings/user note hashes
remain unchanged. Device is at launcher with no serial client or foreground app.
User reported black/frozen display and power-cycled around the firmware update;
timing is unresolved. Subsequent diagnostics show no fault/safe mode and all
workflows above pass. Clarify/reproduce this observation instead of dismissing it.
Next: D2/D3 remaining picker error/Unicode cases, D4 capture-only printing via
its appropriate route, independent legacy-app redraw migrations. Accessory,
controller recovery and counterpart-dependent Bluetooth gates remain separate.

2026-11-19 app-redraw continuation: Thermal Adjust0.3.0 migrated all three
forms to partial updates, with immediate validation errors and corrected
Home/End/Delete editing. Five focused simulator/model/UI/control suites and
standard native package/stack gates pass; screenshot inspected. Emulator bundle
updated and51 archived manifest hashes verified. No Calc changes this batch;
Thermal physical acceptance requires a matching exact-admitted test route.
Gage Worksheet and Grinding Tracker remain candidates; Universal Remote is
explicitly excluded by the user. User clarification suggests the earlier black
screen coincided with firmware upload; no independent freeze reproduced.
Coordinate hands-on requests with availability rather than requiring a separate
announcement for each update. Full evidence and artifact hashes are in the
Thermal continuation section of proofs/UNATTENDED_2026-11-19.md.

### 2026-11-19 — Two human Slider checks

User accepted physical Slider movement/release, partial redraw appearance,
Left/None/Right readout changes, and11/21 tick layouts, with one cosmetic
exception: white square appears slightly offset inside the blue thumb.
Source and previously captured real LCD pixels show exact centering: thumb
x234..244/y87..97, white center x237..241/y90..94, common center(239,92).
Both dimensions are odd (11 and5); no half-pixel rounding in this geometry.
Do not assert the perceived issue is fixed or guess its physical cause. Retain
an optical-appearance follow-up; do not deliberately shift the centered square
without evidence. No rendering code, package or firmware was changed.
Evidence: build/remote-ui/slider-right.png (measured LCD pixels),
build/remote-ui/slider-human-offset-report.png (current launcher after exit).
User's two available hands-on checks are consumed; no further manual request.

### 2026-11-19 — Slider optical correction installed

User explicitly requested fixing the left-leaning white inset despite pixel
centering. Applied a one-pixel rightward optical correction to the5x5 inset
only; outer11x11 thumb, value coordinates and damage bounds unchanged.
Controls Demo0.4.1; shared Slider change applies to future app builds.
Existing host Slider pixel/damage suite passes across ranges, focus, endpoints,
coalesced input, readout modes and popup restoration. All standard native
packages and exact-admitted file-exchange firmware gates pass. No ABI change.
Actual Calc capture verifies inset x238..242 instead of237..241 at y92;
Right/Left restores the complete prior screenshot exactly. F10 clean return.
This proves deployment/state restoration, not human optical preference.
No further manual test requested; user can inspect later when convenient.

Installed UF2 SHA256:
9A3CFFCA013FA5598405E45F6C3F957B7E079E7F57BD14B793B0FFC0DDA85396
Remote BIN1084240/libc49344, nonremote BIN1081136/libc50936 unchanged.
Controls package151594B SHA256:
026B9DC0B72E7B83A18226C167ED2C391C9D4FB11B1F53B56412DB231560EBD8
Backup/readback in build/slider-optical-device preserves all app flash beyond
0x120000 (including Calculator Slot2), hash:
F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
Original Controls package backed up there before verified USB replacement.
Startup display/keyboard/SD ready; no recorded fault or safe mode.
Device left at Diagnostics launcher, no serial owner/app active.

Updated portable emulator (51 archived entries verified) SHA256:
A3ADCCD4872AA64A58FF521BA5A13F192EDC9AAC14C92CA419D235AE336567EE
Updated remote file-exchange kit (27 archived entries verified) SHA256:
C2888386ED4FE0C694D35D0152553D86D01F656C05691774B209301D8F3F52C4
Nonremote file-exchange kit regenerated and verified by package-bringup.
Prior storage kits remain their own older matching snapshots, not rebuilt here.
Logs: build/slider-optical-{tests,native,kit,firmware,package}.log.
Device evidence: build/slider-optical-device/slider-corrected.png,
slider-restored.png, final-launcher.png and startup.log.

### 2026-11-19 — Slider sizing revision supersedes optical offset

User reported0.4.1 now looked tilted right and requested a size correction.
Removed the positional shift. White inset is now centered3x3 inside11x11 thumb,
leaving more surrounding blue. Controls Demo0.4.2. Added rendered-mask symmetry
and small-inset ring coverage to existing Slider tests; complete Slider pixel/
damage suite passes. All standard native packages and both file-exchange
firmware gates pass. No ABI, loader, memory-budget or damage-bound changes.
Actual LCD: nine white pixels x238..240/y91..93, common thumb center239,92.
Right/Left restores exact complete screenshot; F10 returns to launcher.
Physical optical preference for this size remains unconfirmed. No extra manual
check requested; earlier position-only change was explicitly rejected.

Current installed remote UF2 SHA256:
A82E9CD9DF02CFEEB52A442E735C822170E69B7902D773DB6A83DC57C486DFE3
Remote BIN1084240/libc49344; nonremote BIN1081136/libc50936.
Controls151594B package SHA256:
705A9E901043C1B950DE0BD480F7CB076109DD05237BD01ABE81888B8AF585EA
Full flash backup/load/readback preserves all app flash beyond0x120000,
including Calculator Slot2, hash:
F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
Backup/readback/startup/captures in build/slider-sizing-device; prior package
backed up before verified USB replacement. Startup display/keyboard/SD ready,
no fault/safe mode. Device at Diagnostics launcher, no active app/serial owner.
Evidence: slider-smaller.png, slider-restored.png, final-launcher.png.
Logs: build/slider-sizing-{build,tests,native,kit,firmware,package}.log.
Portable emulator51 archived hashes verified; ZIP SHA256:
2032C5080209D7A2F4A6F35D7B693036D510EEEF31FF3B97EA07201A05BC0C67
Remote kit27 archived hashes verified; ZIP SHA256:
BF98291C73462C2F23D566F05C216C24AA00BE87ED502AEF0D59D3DBA5497456
Nonremote file-exchange kit regenerated/verified. Preserved other emulator app
files/data; old storage kits remain independent matching snapshots.

### 2026-11-19 — Centered 5x5 circular Slider inset

User confirmed3x3 square was centered but disliked it, requesting5x5 circle.
Controls Demo0.4.3 now draws centered rows3/5/5/5/3 (21 white pixels) within
unchanged11x11 thumb. No optical offset. Host symmetry/circular-mask and
incremental movement/popup/damage tests pass; all standard native packages and
both file-exchange firmware gates pass. Actual LCD mask matches the circle,
and Right/Left restores the prior screenshot byte-for-byte. Physical preference
awaits user; Slider page intentionally left open for viewing, no serial owner.
Close app before subsequent firmware/package changes. No extra human test asked.

Controls151654B, XIP73216B, total RAM22312B (unchanged allocation), package:
0617D8616E0EB865C78151D8F80EC6A4E84EE6EB2E6D75AADF923CE481AB9E79
Installed remote UF2:
28ABFB1281941F4D1066E57169DBFB465CA398BBAFCAB299E060C983E35D5C55
Remote BIN1084240/libc49344; nonremote BIN1081136/libc50936, unchanged.
Flash backup/readback preserves all app flash beyond0x120000, including
Calculator Slot2: F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
Startup all devices ready, no fault/safe mode. Evidence/backup/USB logs:
build/slider-circle-device; host/native/build logs: build/slider-circle-*.log.
Actual images: slider-circle.png and slider-restored.png.
Emulator51 archived entries verified, ZIP:
6411C9D05731C28363F3DEB2B9E9E1E7C3998928A6B1E5D72F2B083A46472AF2
Remote kit27 archived entries verified, ZIP:
A0CC03F0D45B8F1EBC08862D1AEF6E7167EB95623715824819492609383B3E8D
Nonremote file-exchange kit regenerated/verified. Other apps/data preserved.

### 2026-11-19 — Physical Slider photo evidence

User supplied .codex-attachments/56b38bee-5b38-4770-a326-9fbbe45dfa13/eeb59966-b51a-49de-813b-97ec3b88086a/10182.png after reporting that the centered5x5 circle still looks off-center physically. Photo visibly shows a wider blue margin on the right than the left, despite verified symmetric LCD memory pixels. Treat the optical issue as unresolved; neither source geometry nor screenshots establish physical visual acceptance. RGB subpixel layout/color-dependent apparent position is a hypothesis, not a confirmed panel diagnosis; photo exposure/fringing also prevents precise physical-center measurement. Next diagnostic: unchanged concentric shapes rendered in neutral gray/white versus blue/white, to isolate color-dependent appearance before any further coordinate changes. No app/firmware/device modification performed for this observation. Current Controls0.4.3 remains installed and Slider was intentionally left open in prior work.

### 2026-11-19 — Three-pixel Slider marker

User chose a vertical line instead of concentric inset and clarified width3.
Controls Demo0.4.4 draws centered3x13 line, one pixel above/below11x11 circle.
Damage bounds expanded from11x11 to11x13 including merged movement rectangles,
so the ends cannot trail. Intermediate1-pixel build was not deployed; final
three-pixel build replaces it. Shared host Slider mask/symmetry, movement,
coalescing, focus, endpoints and popup restoration tests pass. Standard native
packages and both file-exchange firmware gates pass; no ABI/budget change.
Actual Calc mask confirms39 white pixels at x238..240/y86..98. Right/Left
restores exact full screenshot. Slider intentionally left open for user; no
serial owner. Physical preference awaits confirmation. No further manual test
requested. Source geometry does not resolve the earlier subpixel hypothesis;
this is the user's chosen visual alternative, not a panel diagnosis.

Installed remote UF2:
99EB642A4DABFAA8544959AAEF0940BD4FC755834221FEFC826ED504B21D3299
Controls151594B package:
2EB57A4AC8DE20D5BB2900ED0A629C023EDF499DD6EE7272B9FE34244D2ED417
Remote BIN1084240/libc49344; nonremote BIN1081136/libc50936 unchanged.
Controls XIP73216 and totalRAM22312 unchanged. Full flash backup/readback
preserves app flash beyond0x120000 (Calculator Slot2 included), hash:
F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
Startup all devices ready, no fault/safe mode. Backup, USB and actual screenshots
in build/slider-line-device (slider-line.png, slider-restored.png). Build/test
logs in build/slider-line-*.log. Previous package backed up before replacement.
Portable emulator51 archived entries verified; ZIP:
3079D04BAC54232992BFE14965E5139D6978AACEFC6633C3B18DF23CF6466CDE
Remote kit27 archived entries verified; ZIP:
B956F74CE014463FCAA4EEEC325B0A22D835DA1258B71C7D7DB2954744ECC423
Nonremote file-exchange kit regenerated/verified; other emulator files/data
preserved. Old storage kits remain their independent matching snapshots.

### 2026-11-19 — Single-pixel tips on three-pixel Slider marker

User liked0.4.4 and requested shorter left/right columns at both marker ends.
Controls Demo0.4.5 draws3x11 body plus1x1 tips at center y-6/y+6;35 white pixels.
The blue11x11 circle/value position are unchanged;11x13 damage bounds remain.
Host mask/symmetry and full incremental Slider suite pass, standard native
packages and both file-exchange firmware gates pass. Actual LCD mask matches,
Right/Left restores exact screenshot including tips. User preference for this
refinement awaits confirmation. Slider deliberately left open, no serial owner.

Installed remote UF2:
7D08EE9D77BB2E3CD3475453E0C9E86DE2825024C84D741C2487A7802C21E89F
Controls152026B package:
AC0F64E818545F687AE8A6E90C81201B6D2366304F92B6837A43BFDA58DF12B8
Controls XIP73472B, RAM22312B,20KiB stack; all gates pass.
Remote BIN1084240/libc49344; nonremote BIN1081136/libc50936 unchanged.
Full4MiB backup/readback confirms identical app flash beyond0x120000,
including Calculator Slot2: F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
For verification, seeked file streams hash the same region directly, avoiding
large PowerShell byte-array slices. Backup/previous package/startup/USB/captures
in build/slider-tips-device. Startup all devices ready, no fault/safe mode.
Actual images slider-tips.png/slider-restored.png. Logs build/slider-tips-*.log.
Emulator51 archived entries verified; ZIP:
6C97ACAB8A89B3ECCFC1F4F467177EE671AA72709250E92852643B00D3EE3E1A
Remote kit27 archived entries verified; ZIP:
BE28E8BC9ED711676B7896F65963D8CAC5CCA151CCF2B34F9DAD15A0E303876F
Nonremote file-exchange kit regenerated/verified; other emulator files and data
preserved. Existing storage kits are independent older matching snapshots.

## 2026-11-19 continuation — ordinary app migrations completed

Supersedes the earlier Gage/Grinding migration-candidate notes above:
- [x] Gage Worksheet0.3.0 retained forms, row/editor/status patches, export
      progress dirty updates; actual-app host pixel/input/persistence coverage.
- [x] Grinding Tracker0.5.0 retained forms, marker/cursor/map patches and
      DataGrid updates; actual-app host pixel/input/persistence coverage.
- [x] Standard native packages/stack gates, all138 host tests, portable emulator
      rebuilt/verified; matching restricted storage remoteE65BCB7F installed.
- [x] Actual Calc Gage create/validation/measurement save/cancel/delete/reopen;
      Grinding create/corners/dial save/cancel/map/delete/reopen; Thermal typing,
      dropdown/reverse focus/Setup cancel/F10. Disposable records removed;
      Thermal settings identical, CalculatorSlot2/app flash preserved.
- [ ] Human physical flicker acceptance for these three migrated apps.
- [ ] Gage live network export progress on an exact-admitted file-exchange route;
      host success/unchanged-progress/cancel/release cases pass already.

Slider0.4.5 is now explicitly user-accepted; leave its appearance unchanged.
Universal Remote remains excluded. Calc is at launcher with no serial client.
Existing uncompleted network/error/stress cases elsewhere in this plan remain;
this does not claim the entire OS or app collection complete.
Evidence: proofs/UNATTENDED_2026-11-19.md and build/gage-grind-redraw.

2026-11-19 Grind follow-up:0.6.0 corrects theoretical corners and average initial
projection; separate F7 Quick creates actual corner/edge insets. Host/model/UI
and actual Calc generation/edit/cancel/plane checks pass. Existing user blocks
preserved, temporary block deleted. Installed storage remote14E4C7BD; see
../proofs/GRIND_QUICK_2026-11-19.md. Physical redraw review remains pending.

### 2026-11-19 — TCP live-output and peer-close continuation
Human TCP live-output/F2 disconnect/F10 check requested, pending. Existing forms
and Keyence exchange correctness already passed; this specifically adds physical
transcript redraw acceptance. No remote key/USB-maintenance interference while
user holds the test. A real local socket test of the current host app passed
split CRLF/control-byte fragments and last-response drainage after graceful peer
EOF, opens1/closes1/result0. Evidence in build/os-acceptance-20261119. Prepared
bounded actual-device peer for later; not yet run or counted as passed. C6 stays
open for actual-device controlled EOF/reconnect. No production source changes.

### 2026-11-19 — TCP delay observation and actual peer-close coverage
Human live-output check reported intermittent delayed M0, not a clean pass;
reply appeared after user's message. Keep latency and physical redraw acceptance
open. Actual controlled Wi-Fi peer now covers fragmented response, split CRLF/
control byte, tail-before-EOF, explicit reconnect and normal F10 cleanup. Found
and fixed separate packet-dependent transcript labels/grouping in TCP0.2.2;
regression failed before and passes after. Updated actual Calc repeats both peer
rounds with correct labels. Original TCP settings restored byte-for-byte, all
app flash preserved, device left at launcher, listeners/serial closed. C6 remains
open for intermittent delay diagnosis; do not repeat passed peer-close checks
without a relevant change. Evidence: ../proofs/TCP_DELAY_2026-11-19.md.

### 2026-11-19 — User-selected main-screen app layout
Moved eight current everyday packages to /apps with verified backups/destination
hashes and source-hash-checked removal. Existing saved IDs/data and flash area
preserved; Calculator Slot2 visible, root Calculator/Character Map launch/return
pass. PDF Maker moved to Diagnostics using existing current ABI21 build; old copy
backed up. Universal Remote obsolete package rejected safely, original untouched
per user's deferred-work instruction. Added exact root aliases to restricted kit
configuration; remote4503143D/nonremoteF95ED650 gates pass. No OS core overhaul.
Source kit generation and PDF diagnostic classification verified; default bundle
SkipBuild validation passes after removal of obsolete twelve-app cap. Guidance
requires future updates to preserve user-selected paths, avoiding duplicate IDs.
See proofs/LAUNCHER_LAYOUT_2026-11-19.md. Calc at root, all clients closed. Next:
continue distinct acceptance; TCP latency still open, Gage row flicker deferred.
