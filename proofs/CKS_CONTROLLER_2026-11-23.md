# CKS controller first-contact correction — 2026-11-23

Exact unit: CPI2.0, photographed CKS32F103RBT6 / V1RMJ /2539 A.
COM12 CH340, ROM0x22, ID0x0410, capacity128KiB, SRAM20KiB.
Factory evidence: outputs/stm32-recovery/2026-11-23.

## Review basis

- Pinned ClockworkPi v2.0 schematic labels U201 CKS32F103Rx. The blanket
  STM32F103R8 assumption was incorrect for this unit.
- CKS x8/xB datasheet: https://www.hestore.eu/en/prod_getfile.php?id=14111
  identifies RB capacity128KiB/20KiB SRAM,1KiB erase and16-bit programming.
- Archived family manual: https://www.laskakit.cz/user/related_files/cs32f103______.pdf
  (.downloads/cks-cs32f103-reference.pdf,
  SHA256976633247CD961D267D1E6AEDC17093935D1C0799DF89CEEA802E35BAD5E25AD).
  PDF21–23 describe128 pages of1KiB, halfword programming and KEYR/SR/CR/AR
  addresses40022004/4002200C/40022010/40022014 matching our backend. This older
  C8 family manual alone is not exact-unit verification or a complete flash
  bit-field specification. Do not confuse it with CHIPSEA CS32 documentation.
- stlink's CKS support change reuses the existing STM32VL/F1 programming routine:
  https://github.com/stlink-org/stlink/pull/757
  (.downloads/stlink-cks-support-757.diff,
  SHA256EDF8F797066E0FA1883B1988E524A9FE536611D54946A5D75A4142619A3C6FBF).
  Maintainer issue https://github.com/stlink-org/stlink/issues/756 reports
  successful CKS programming. Supporting family evidence, not acceptance of our
  resident updater on this particular RB.
- Exact-unit factory bytes0..40603 match ClockworkPi BIOSv1.7. Upper64KiB isFF.
  Two full131072-byte reads match; preserve all bytes regardless of erased areas.

## Decision and verification

Explicit FlashPart selects STM32F103R8/64KiB or CKS32F103RB/128KiB. PicoCalc's
resident selects the photographed CKS RB and checks ID/capacity at runtime.
This is a board build choice, not vendor identification from shared ID0x410.
A64KiB unit rejects this board build.

Keep the lower64KiB layout: resident8KiB, bounded application, metadata at
0x0800FC00. No ABI, app offsets, write algorithm, option bytes or upper-half
write authority changed. Larger capacity does not expand update access.

Focused host updater tests pass: CKS install/commit/boot admission/relock,
wrong capacity/ID refusal, protected resident/upper-half rejection without
unlocking, plus984 existing before/torn/after interruption cases. Simulated
registers/memory are not physical write acceptance. Backup-verifier tests cover
both reviewed models, upper-half corruption, truncation, vectors and immutability.

Arm cross-build: resident6340 bytes,8-byte static BSS,4KiB stack reserve.
Resident SHA256E09A4029BFD5A76CADED42A5C4762009AF8DDE2D027203589195F029AB67B399.
Combined: outputs/CKS Controller Candidate - 2026-11-23/initial-NOT-ACCEPTED.bin,
65536 bytes, SHA256F3E92520A29EA0A189BD3C4A1FA4363BE2C1D2B2A872B9C18B03C84D37FAF128.
Application remains53540106/protocol1.3; regenerated PCU is byte-identical to
the GPIO candidate's PCU. No RP/app rebuild needed for this resident-only change.
Older initial images remain archived but must not be used on this unit.

## Physical gate

Factory restoration/readback and stock boot precede custom installation.
Then one combined candidate and grouped input/backlights/RTC/update checks;
power/STOP remain disabled until admitted. Host success does not prove exact-unit
flash timing, I2C recovery or closed-case updating. See the recovery observations
for actual completed operations; never infer them from this software proof.

## Restored normal boot confirmed
- User answered ready to the explicit screen reconnect, DIP1 OFF/DIP2 OFF,
  mainboard power-on, launcher/arrows/F5 and subsequent Pico USB procedure.
- COM11 opened successfully. build/stm32-restored-stock-boot.log records live
  resource telemetry: keyboard worker stack free2728, heap_free24024.
- This establishes restored normal launcher/input operation alongside the exact
  full-flash readback; it does not newly validate every power/headphone behavior.
  Existing stock hardware acceptance remains the baseline. Keep custom optional
  power/STOP disabled until their grouped physical checks.
- User asked to disconnect both cables, set DIP1 ON, DIP2 OFF and reconnect only
  mainboard USB-C for the combined initial install. Display may remain connected.
  Waiting for that physical handoff; no serial logger or programmer remains open.

## Combined CKS installation — 2026-11-23
- User confirmed programming-mode handoff; initial COM12 absence was because
  prior instructions omitted turning power on. User powered on; then CH340 COM12
  was present. No erase/write occurred during the absent-port attempt.
- Fresh ROM handshake:0x22/0x0410; independent size register read128KiB.
- Candidate, programmer, factory image and second-drive archive hashes rechecked.
- Wrote combined initial F3E92520A29EA0A189BD3C4A1FA4363BE2C1D2B2A872B9C18B03C84D37FAF128
  with -c -b57600 -w candidate -v -n0 -s0 -e64 COM12.
  custom-initial-write.log confirms all65536 bytes written and verified.
- Separate ROM read of full131072 bytes: lower65536 exactly equal candidate,
  upper65536 exactly equal original factory backup. No option/protection changes.
  custom-initial-readback-128k.bin SHA256:
  944D116CDCBDF33337DCEBE3C116D42EF58889A7452DA8EA29F38523BF222A78.
- Programmer closed. User asked to disconnect USB-C, DIP1 OFF/DIP2 OFF,
  mainboard USB-C reconnect AND normal power-button-on, wait15seconds, reconnect
  Pico USB and check launcher/arrows/F5. Batteries out, case remains open.
- First custom normal boot, identity, input/RTC/power and resident update acceptance
  remain pending. ROM write/readback success does not establish those features.

## First custom boot failure and diagnostic preparation — 2026-11-23
- User returned DIP1/DIP2 OFF and reports the device will not power on.
- Pico COM11 is alive on its own USB; startup reports keyboard failed/storage
  failed and controller identity zero. This does not locate the controller fault.
  COM12 absence in normal DIP routing is not proof that the controller lacks power.
- Preserve F3E92520 initial and its full readback as the failed hardware candidate.
- Added bounded transmit-only UART1 startup diagnostics at 57600 8E1, matching
  the ROM session. Reports clock, PMU register transfers, I2C, image validity,
  recovery wait state and application handoff. No PMU/flash guard is bypassed.
  VTOR is explicitly initialized for ROM GO entry as well as reset entry.
- Arm build passes: text7132/data4/BSS8, within8KiB resident reservation.
  Resident SHA256CE747FB1E42EA712AEFC759F48A8DB7752559590551DF798687CED9C19B6D310.
  Combined outputs/CKS Controller Startup Trace - 2026-11-23/initial-trace-repeat-NOT-ACCEPTED.bin
  SHA2562A8922EE311908F2CB55B0EA359BA2E9290126E91F6AA67229D7D1602FDB1443.
  Stock-derived application remains53540106, unchanged. Focused existing updater
  suite passes984 interruption cases; this is not a hardware startup pass.
- User asked to disconnect both USB cables, batteries out, DIP1 ON/DIP2 OFF,
  display connected, mainboard USB-C only, and press power. Awaiting handoff.
  Plan: verify/write/read back diagnostic, then ROM GO and UART capture while
  keeping programming routing, avoiding another switch/reassembly cycle simply
  to discover where it stops. No diagnostic image has been flashed yet.

## Cause identified: batteryless stale low-SOC latch
The continuous ROM GO/UART capture proves clock and all configuration readbacks
work. On CPI2.0 with batteries removed, PMU STATUS1=0x20 (battery absent),
INTSTS1=0x40 (latched low-SOC event), INTSTS2=0x81 (no long-key event).
RecoveryPower interpreted INTSTS1 alone as low battery, read COMMON_CONFIG=0x34,
and requested shutdown; the CH340 disappeared. See custom-failed-startup-pmu-trace.log
in the recovery directory. The initial partial trace missed these later lines.

Fix: gate low-SOC shutdown on battery presence, acknowledge absent-battery stale
flags normally, and clear accumulated zero-percent samples immediately on battery
removal. Long-key shutdown remains unconditional; real low-SOC battery protection
and repeated-empty-battery protection remain enabled. Added focused tests for the
exact observed status bytes, later real battery-low insertion, batteryless long
key, and battery removal between sampling intervals. Existing984 interrupted-flash
cases and all updater checks pass. No charge current/voltage policy changed.

New combined candidate: outputs/CKS Controller USB Power Fix - 2026-11-23/initial-NOT-ACCEPTED.bin
SHA25639C3D1A807B35116FA4E10A412079FAEB038659780FF7E66D517395B9A1BCC3E.
Resident7140 bytes (text7136/data4), BSS8, fits8KiB reservation. Resident SHA256
67919472E34ACEF828606516ED0BF78C509EA422EDF18AA05C51DF173C562C01.
App53540106 unchanged. User pressed power with programming switches unchanged;
fresh ROM identity0x0410/version0x22 confirmed. Correction write in progress.

## USB power fix installed and first follow-up
- Write/verify and independent128KiB readback pass for39C3D1A…9A1BCC3E;
  upper64KiB remains identical to factory. ROM GO trace now acknowledges the
  stale low-SOC latch and reaches PMU ready, image valid, and app jump0800C375.
  CH340 remains connected. See custom-usb-power-fix-startup-trace.log.
- User restored DIP1/DIP2 OFF, cold powered mainboard and connected Pico USB:
  board now powers on, but PicoOS shows KEYBOARD FAILED. Do not mark input passed.
- Added Pico-side failed-register/identity logging and fixed maintenance identify
  using obsolete hardcoded1.2 instead of shared current protocol1.3 constants.
  Standard combined RP cross-build passes stack/flash/libc guards; BIN1297412,
  static libc margin49324. No app ABI change or app rebuild needed.
- Installing same-layout RP diagnostic over Pico USB, no controller switch change.
  Keyboard failure cause remains under investigation; RTC/power/update tests defer.

## Controller bus handoff diagnosis
- RP diagnostic installed/verified; register04 writes time out with SDA high,
  SCL low. Capture build/cks-keyboard-probe-details.log.
- With DIP1 ON, ROM GO capture shows resident stays UPD waiting00000003
  (valid image, healthy power, not held); no app jump. Thus this observed failure
  is before the Arduino keyboard application, not evidence of an app crash.
- Found I2cReceiver::idle reading SR2 after poll's SR1 access. On F1 this can
  clear a late ADDR without recording direction, leaving a reader clock-stretched.
  Added test with address arriving between poll and idle; OLD code reproducibly
  fails "idle consumed pending ADDR". Fixed code uses pending SR1 event checks
  and physical PB8/9 line levels, reading SR2 only in the ADDR handler.
  Test verifies the pending address survives idle and the next poll supplies data.
- Focused updater suite including984 interruption cases passes, Arm resident
 7208 bytes, BSS8. New combined BA95036606B615AE83ED2AA24C43806753E9FAC7C3796F5AE0FE8832EBC5FE53
  in outputs/CKS Controller Bus Handoff Fix - 2026-11-23. App unchanged53540106.
- User power-cycled into ROM with DIP1 ON/DIP2 OFF; identity0x0410/ROM0x22
  confirmed. New combined write in progress; physical handoff not yet passed.

## Bus correction physical trace
- ROM write-and-verify completed for BA950366…EBC5FE53, exactly64KiB extent.
- ROM GO continuous capture now shows UPD waiting00000007 (Pico HOLD received),
  I2C SR1=0, then app jump0800C375 and the stock-derived app's getID:0x4a.
  This differs from the prior indefinitely waiting00000003/no jump trace.
- See custom-bus-handoff-startup.log. Application serial is115200/8N1; capture
  switched from resident57600/8E1 on the explicit handoff message. Some later
  NUL/debug bytes remain; UART is not acceptance of keyboard input or stable boot.
- User asked to power off, return DIP1 OFF/DIP2 OFF, mainboard USB-C+power button,
  wait15sec then connect Pico USB and check launcher/arrows/F5 as one group.
  Awaiting normal-operation confirmation. No optional RTC/power admission yet.

## Normal input stalls after detection; bus-rate isolation
- User normal DIP-OFF startup reports keyboard ready but no working input.
- Initial Pico event diagnostic cross-build/load passes; restarting only Pico
  finds register04 write timeout with SDA1/SCL0 (controller remains powered).
- User cold cycle confirms input works for a few seconds then stops. Capture
  build/cks-event-cold-start.log contains two arrow press/release pairs followed
  by repeated ControllerClient io_error on SESSION_SYNC. Initial exchange was
  before the USB logger reconnected; no claim that USB caused the failure.
- Pico worker is alive (2268 bytes minimum free stack); no Pico fault reported.
- Diagnostic only: retain stock10kHz after extended identity, instead of100kHz,
  and allow150ms for a full32-byte response. Add bounded failed-write diagnostics.
  No controller image change, no ABI/app change, no optional feature admission.
- Standard RP cross-build/stack/flash guards PASS: BIN1297996, libc49316.
  Picotool write/verify/restart PASS; build/cks-event-stock-speed-flash.log.
- Await cold-cycle check with20sec input before connecting Pico USB, then after.
  This is an isolation experiment, not a proven fix or controller acceptance.

## Stock-rate follow-up
- User reports arrows worked throughout20sec on mainboard USB-C and after
  reconnecting Pico USB. This narrows the failure; USB insertion alone did not
  stop input in this run.
- Longer capture build/cks-keyboard-grouped.log subsequently shows valid32-byte
  SESSION_SYNC reply and synchronized build53540106, followed by sync io_error
  at recovery64 and write NACK(-1), SDA/SCL both high, then synchronization again.
  Thus10kHz is retained provisionally, not declared a complete transport fix.
- Passive worker margin2220 then2168 bytes. No Pico fault/reset observed.
- Requested one grouped brightness/repeat/stickyShift/F10 check; pending.
- Read-only normal-mode COM12 capture produced no useful application trace.
  No controller reflash or optional RTC/power admission performed in this follow-up.

## Grouped input acceptance
- User confirmed KB brightness adjustment/restoration, Calculator text entry,
  held Backspace/release, sticky Shift producing Ab, and F10 app exit all good.
- Added30sec cumulative physical-transfer counts to distinguish persistent errors
  from old failures/recovery. No controller code or optional admission changed.
- Focused calc_controller_keys_tests PASS; standard firmware build guards PASS,
  BIN1298364/libc49296; Pico load/verify PASS. Runtime starts with12-byte identity
  PS/version1.3/build53540106, physical-events input, nonce1 sync success, Caps off,
  keyboard/SD/display ready, no fault/safe mode. Long-window count pending.

## Root cause: SDK read returns before STOP completes
- Pre-fix counter capture:525 transfers/0 errors at30sec, then cmd52 write NACK,
  repeated SESSION_SYNC failures, and eventual sync at nonce26. This makes the
  intermittent failure concrete rather than treating a quiet log as acceptance.
- Pinned Pico SDK i2c_read_blocking_internal returns immediately after draining
  the final RX byte, unlike its write routine which waits STOP_DET. Each new SDK
  transaction disables/reconfigures IC_ENABLE/TAR. ControllerKeys sends STATUS
  then POWER_REQUEST directly, with no worker delay between them; it can thus
  cut off the preceding read's final NACK/STOP. Pre-fix successful read telemetry
  even showed SDA/SCL both low at return.
- Added read_with_stop policy + controller_read_stopped hardware adapter: clear
  stale STOP first, retain one transfer deadline, wait for this STOP, then clear
  it and return the original read result. Missing STOP becomes bounded timeout.
  Applied to all keyboard identity/legacy/framed/admission reads and maintenance.
  Maintenance also retains stock10kHz; no assertion that100kHz itself is defective.
- New focused test covers delayed STOP, back-to-back reads, stale flag, read error
  preservation and shared timeout. Full keyboard/RTC integration and12 maintenance
  boot cases pass:15/15. Updated maintenance fixture's stale1.2 identity to shared
  current1.3 constants, matching the earlier production identify correction.
- Standard firmware build guards pass:BIN1298540/libc49296. Pico load and live
  counter check in progress. Controller combined image unchanged; no DIP changes.

## STOP correction follow-up and controller diagnostic preparation
- Pico STOP-wait image installed/verified and booted with protocol1.3 input.
  Live capture still records49 write errors/1 read error in530 attempts plus
  successful resynchronization; STOP correction alone does NOT close stability.
  Keep the correction because it repairs the SDK handoff, but do not label the
  underlying controller failure resolved.
- Built controller app53540107 with one diagnostic addition: capture State,
  ErrorCode, XferCount, SR1/CR1 and receive/request age at an already-decided
  ResetI2CBus, print after reinitialization. No ordinary-traffic SR1/SR2 probing;
  no change to stock PMU/setup safeguards (build comparison passes).
- Application50888 bytes/BSS3608, SHA256
  8EDD6A5E6F8922E6037BDF39EF8AE4FF7D32D2CB68AB91AE04662C1B95D6018F.
  PCU50928 bytes SHA256
  9354F26EEE7FC532C34C5B7519F8EA5726373CDC170209CAC453A8FAF18B8B96.
  outputs/CKS Controller Bus Diagnostic - 2026-11-23. Closed-case update queued
  for first physical test, not yet installed. Existing resident BA950 combined
  and complete factory backup/restore remain available with case open.

## Closed-case diagnostic update attempt: failed; recovery pending
- Diagnostic PCU50928 bytes uploaded and SHA256 verified on SD, then closed.
- Two Pico-only restarts skipped maintenance while controller was briefly
  unresponsive; no controller mutation on those runs. Added bounded4sec retry
  only for failed identity transfers (responsive factory/unknown still untouched).
  New late-app and permanently absent fixtures plus12 existing cases pass14/14.
  Pico BIN1298764/libc49296 installed/verified; no ABI/app changes.
- Next boot identified app53540106 and entered resident recovery, checked source,
  prepared/wrote controller and reached VERIFYING, then UPDATE FAILED - PACKAGE
  RETAINED. Subsequent register04 probes time out, SDA1/SCL0. Do not claim installed
  build53540107 or self-update acceptance. Last application validity is uncertain
  until resident identity/flash verification or ROM readback establishes it.
- Request remains /shared/controller-update.pcu (expected SHA9354F26E…F18B8B96).
  User asked for normal full power-cycle, DIP1/2 OFF, no batteries, bothUSB after
  mainboard power button. Capture build/cks-boot-wait-live.log contains the failure.
  Factory restore and combinedBA950 image preserved. Next priority: recovery.

## Cold retry observation and sender deadline correction
- User observed WRITING on mainboard USB alone, then launcher. Read-only COM11
  capture shows repeated register04 FFFF; /shared/controller-update.pcu remains.
  Thus not accepted; no confirmation of app53540107 or functioning keyboard.
- Source review proves180sec overall sender bound is insufficient at10kHz:
  each16-byte payload uses two32-byte packets, at least59.4ms including addresses
  before software delay/stretch.50888 bytes require3181 chunks (>188sec minimum).
  Earlier generic failed-state UI incorrectly displayed VERIFYING; it did not
  establish that all bytes were written. Correct that earlier inference.
- Bound now600sec;8-exchange retry limit unchanged. Added full-capacity65ms-per-
  poll test across clock wrap, plus explicit finite overall deadline rejection.
  Updater and14 boot-maintenance cases pass15/15. Standard build guards pass,
  BIN1299028/libc49296; picotool load/verify passed. No controller resident change.
- Explicit sender failure phase/result/sent/total/elapsed log added; ten-percent
  progress log. Warm restart reached BEGIN, failed phase2/result3/sent0 at526ms.
  Existing resident retains previous incomplete session across Pico-only reset;
  this is not proof of flash corruption. Requested full cold power cycle with
  both DIP switches OFF, no batteries, USB-C+power button then PicoUSB for logs.
- Current capture build/cks-update-deadline-live.log. Keep case open until
  verified controller boot/input. Physical self-update acceptance remains OPEN.

## Cold retry failed in data transfer; ROM recovery requested
- With600sec bound installed, user cold-cycled as requested. Link entered writing,
  reached5104 bytes at23026ms, then failed phase4/result6 (IO),6912/50888 bytes,
  elapsed34404ms. Subsequent probes SDA1/SCL0. No verified manifest/app boot.
- This failure is not the overall deadline; the timeout correction is necessary
  but does not repair the remaining bus fault. No further automatic retry.
-20sec passive COM12 read at resident57600/8E1 returned no useful output.
- Requested ROM setup: power disconnected, batteries out, DIP1 ON/DIP2 OFF,
  display connected, mainboard USB-C only, press power. Plan full interrupted
  flash readback, then exact factory restoration. User setup response pending.
- Rehashed both131072-byte factory images: still identical D4B97A917A055A5B429D4FA0D9F99854F0786B2107B5F8BA5695DF44208CEC2A.

## ROM readback and factory restoration
- User confirmed ROM setup (DIP1 ON/DIP2 OFF, batteries out, only mainboard
  USB-C, power button). COM12 ROM0x22/ID0410, option status00/00 as before.
- Saved full interrupted131072-byte image as
  outputs/stm32-recovery/2026-11-23/interrupted-self-update-read-20261123.bin,
  SHA F544DCD5EE0B9181593B7A0A664650891D4A3F285B0D831DF9413B20C397F215.
- Comparison: resident first8192 bytes identical to installedBA950 combined;
  app matches53540107 exactly for6912 bytes, next byte differs. Manifest allFF,
  upper64KiB allFF. Incomplete image was not committed; resident preserved.
  Analysis saved build/cks-interrupted-read-analysis.json.
- Exact factory128KiB source rehashed D4B97A91...2A. ROM write and per-block verify
  completed100%, build/cks-factory-final-restore.log. Independent full readback
  running; do not yet mark normal boot/input restored.
- Independent full128KiB readback completed, SHA256 exactly
  D4B97A917A055A5B429D4FA0D9F99854F0786B2107B5F8BA5695DF44208CEC2A.
  File: outputs/stm32-recovery/2026-11-23/factory-final-restored-readback.bin.
  Programming finished. Requested both DIP OFF, normal USB-C power-on, grouped
  launcher/arrows/F5 check, then PicoUSB logging. Input confirmation pending.
  SD diagnostic request still needs verified removal after USB reconnect.

## Factory normal-mode recovery closed
- User replied ready to requested DIP1 OFF/DIP2 OFF, launcher/arrows/F5 check,
  then PicoUSB reconnect. COM11 file service responds normally. Passive capture
  includes keyboard worker stack margin2720 and no keyboard failure in captured
  interval; early boot identity lines were missed, so do not claim log capture
  independently proved the startup banner. Factory identity is established by
  full ROM readback matching the exact original128KiB image.
- Preserved local diagnostic PCU rehashed9354F26E...F18B8B96. Removed only SD
  /shared/controller-update.pcu with exact expected SHA safeguard. Fresh List of
  /shared confirms no queued PCU (test directories and wired cfgs preserved).
- No further flashing performed. Factory keyboard is current baseline; custom
  transport/self-update remains unaccepted. Case may be reassembled with power
  disconnected. Next development is bus fault isolation and stale-session
  recovery; do not repeat unchanged physical programming attempts.

## Ordered bus candidate — development resumed
- User explicitly requested continuing the controller repair, not stopping at
  factory restoration or reassembling as an endpoint. Factory remains the
  known-restorable baseline. Preserve the open case through grouped acceptance.
- Added a failing actual resident-driver regression for accumulated STOP/ADDR.
  Old ordering discards the preceding request and clears the new transmitter,
  holding a read stretched. New ordering drains/finishes STOP first and leaves
  ADDR pending for the next poll. Removed blocking UART traces from its live
  poll loop; startup/handoff traces remain. Test now passes.
- Independently reproduced the pinned STM32 HAL BTF missing completion using
  extracted actual RXNE/TXE/BTF functions and production IRQ wrapper. Added
  stock-app-only linker interposition, no upstream file modification. Test
  verifies32 ordered one-byte receive/rearms and exactly-once RX/TX callbacks.
  Disassembly confirms I2C1_EV_IRQHandler branches to the wrapper, which calls
  the real HAL handler. Pinned HAL hash recorded in dependencies.lock.json;
  dependency version and installation behavior unchanged.
- Sender preflights the entire source, probes existing resident status, and
  resumes only identical length/CRC/build with valid offset/phase. Handles
  retained erase/receive/verify/complete sessions and session-ID collision;
  foreign active image is rejected without mutation. Package closes before
  both initial commit and resumed verification.600sec/eight-failure bounds stay.
- Verification: updater/boot-maintenance15/15; stock/controller input tests;
  scripts/test-stm32-wire-completion.ps1; resident, stock-updatable and standard
  Pico cross-build guards. These are software checks, not new hardware proof.
- Artifacts: outputs/CKS Controller Ordered Bus Candidate - 2026-11-23/.
  Resident7160B SHA65489D0782067378DB7A145D26BF2E6BFFCF2F2453790AAF414354B323034052.
  App53540108/50976B SHA16C06648FD77D3B0A4E8D8A805ACD8983FBEA6C2651545FD1B3E83C5AC663A3D.
  PCU51016B SHA41BC9DA0620C633A1C9CF4E1AE46EEB79648C1EEE3455A149BCBBF5636EC9D05.
  Combined65536B SHAAF87902D7A4A73F994A10160D793DB904875A281BCD48CAB2ACA2BCD6F21A3A1.
  Pico BIN1299228, UF2 SHAFC60BCCDD8ECFF636E42F56B084D1351A5EBB70E377F41F7ED74EABD737E8382.
- New Pico load/verify completed successfully. Factory controller still active;
  PCU upload completed, published and closed. Independent USB STAT confirms
  51016B and exact41BC9DA0...6EC9D05 SHA. No custom controller write yet.
  Resident vectors SP20005000/PC08001725 and size7160B fit the explicit CKS
  20KiB SRAM/8KiB resident bounds. Factory source rehash still D4B97A91...2A.
- Planned grouped installation: ROM-install only the corrected resident with
  lower64KiB erased, keeping upper64KiB untouched. The resident powers Pico
  independently of a valid application. After returning DIP1 OFF, Pico writes
  the staged complete53540108 package and verifies it before input starts.
  This exercises a full real transfer, rather than skipping an already matching
  combined image. Full combined candidate and exact factory image are retained
  as recovery alternatives. Physical setup is required before ROM access.

## Corrected resident ROM installation
User confirmed DIP1 ON/DIP2 OFF, batteries out, only mainboard USB-C and power
button. ROM COM12 reports0x22/device0410/options00/00. Corrected7160B resident
written with requested pages0..63 erase, per-block verification100% successful.
Full131072B readback ordered-resident-initial-readback.bin caught that the tool
limits erasure to the short file's occupied pages: bytes at offset7168 still
contain factory data. Loader itself matched. Do not claim app area erased from
the write flags alone. No option-byte or read-protection changes.
Prepared resident-only-64k-NOT-ACCEPTED.bin: exact7160B loader followed by FF to
65536B, SHA6D22C967A0AAF6FE0C0A086D50248AA195B28BE99AA780A02F838440867B4639.
Writing/verifying the explicit whole lower64KiB image, followed by another full
readback, before asking user to leave ROM mode. Original partial read preserved.
Application will be supplied by Pico's staged53540108 transfer after this
correction; not normal-input ready yet.
Explicit64KiB write/per-block verification completed. Independent131072B readback
ordered-resident64-readback.bin SHA F68361DF3B036FBB1311EB58A247B5FD73055F6411DC6D4ED15A84487681C9A2:
PASS exact lower64KiB padded image (resident exact, app/metadata FF), upper64KiB
identical to factory. Requested both DIP OFF and normal USB-C power-on followed
promptly by PicoUSB. Passive COM11 capture started before handoff. Awaiting full
app transfer; no keyboard input acceptance yet.
Normal-switch boot observed through COM11: actual transfer10%/5104B at22981ms,20%/10208B at43572ms, beyond previous6912B failure point. Full transfer/verification still pending. Evidence build/cks-ordered-first-transfer.log.

## Full transfer passed; ordinary polling still faulty
New resident received all50976 app bytes,208121ms through100%, then reported
CONTROLLER VERIFIED and UPDATE VERIFIED - STARTING. Pico identified protocol1.3,
build53540108, synchronized physical input; display/keyboard/SD ready and no
boot fault/safe mode. This is actual full-transfer and application-boot evidence.
Normal polling still fails intermittently:3182 transactions343 write errors,
7 read errors after several minutes, recoveries recurring. Each read failure
followed by about49 NACKed writes until stock bus recovery. Both lines high
when write failures logged. No grouped input acceptance requested yet.
Passive normal-mode COM12 capture produced no text. Preparing a bounded
Pico-only1ms post-read STOP spacing experiment to distinguish transaction
handoff timing; remove it if comparison does not improve errors. Resident
and application remain unchanged for this comparison.

## Read-spacing comparison and read-only recovery snapshot
1ms post-read delay did not resolve normal polling:4173 attempts371 write errors,
8 read errors, repeated recovery. Removed experiment, not retained as workaround.
Added private read-only register0x10 in app53540109: CRC16-protected32-byte copy
of last pre-recovery HAL state/error/count, SR1/CR1/CR2 and receive/request ages.
Snapshot taken only once recovery already committed; never reads SR2. No PMU,
input translation or recovery policy change. Pico queries only exact build09
and reports through USB, under the existing bus lock; raw failed-read result and
prefix now logged too. Ordinary controller build identity05, relocated09.
Both cross-builds pass: app51204B/globals3648; Pico BIN1299876/libc49292.
Artifacts outputs/CKS Controller Recovery Snapshot - 2026-11-23/; hashes.json.
PCU51244B SHA34891A47766C75021A1944BC7D1870A32EAF2CA8E9F7BD0FD9919D8416FE0BFE.
Pico load/verify complete. App PCU uploading; resident remains unchanged and
current controller still08. No disassembly/switch changes requested for09.
PCU09 upload/publish/hash verification completed. Pico reboot entered application53540108 recovery without cable/switch changes; source preflight/session probe/erase passed and actual write started. Capture build/cks-recovery-snapshot-live.log. This additionally demonstrates the application-to-resident entry path; full09 transfer pending.

## Normal polling root cause captured and reproduced
09 full51204B transfer verified at209030ms. BOOT reply was not confirmed;
startup initially keyboard-failed, then bounded startup recovery identified09
and started polling. Do not call that handoff clean. No power/switch action.
Four saved faults agree: state2A/BUSY_RX_LISTEN, error0, remaining1, SR1=0,
CR1=1 (ACK OFF), CR2=720, rx_age about2506ms/tx_age2489ms.
This matches actual pinned HAL STOPF: when final RXNE and STOP co-pend, it calls
Wire's RX completion callback, which rearms one-byte RX. HAL then misses its
LISTEN-state completion branch and never restores ACK. New test extracts actual
I2C_Slave_STOPF; before correction it fails with the exact missing-listen state.
New targeted RX callback wrapper identifies STOP context by slave/LISTEN with
EVT disabled, preserves the real callback/byte, then restores LISTEN so HAL
finishes the transaction and invokes its ordinary ListenCplt. No SR1/SR2 polling
added. Actual HAL BTF, RXNE/TXE and STOP/RXNE tests now pass. Build identity0A
(relocated),06 (ordinary); linker wraps both event and RX-completion symbols.
Controller build running; matching Pico BIN1299876 cross-build passed. No
claim of corrected physical input before installation. Snapshot retained.
Compiled-image audit caught callback wrap not reaching same-translation-unit
weak HAL calls:0A would be ineffective on actual STOPF despite host callback
substitution. Do NOT install0A. It was uploaded but not booted; queued file
removed with exact SHA guard before any reboot. Controller remains09.
Reworked correction at the already-proven event-handler wrapper: after actual
HAL event processing, recognize the captured slave/BUSY_RX_LISTEN/count1/ACK-off,
no-error state and invoke normal listen completion exactly once. No additional
byte callback and no SR1/SR2 sampling. Test now dispatches actual STOPF through
the production event wrapper; fails before correction, passes after. Only event
linker wrap retained, avoiding the ineffective callback interposition entirely.
New relocated build0B; prior0A artifacts marked DO-NOT-INSTALL and preserved.
0B final build passes: app51268B/globals3648, appSHA67960FC715B21FE5C06FF6B71775F57E9187C0FAF2CCF6073B1CF4B752935FD6.
PCU51308B SHA AA0AE06B7CE7F2E162624225B4F3C1C6CE33B3A94E8EFED8964E367B7DEA2551.
Compiled I2C1 event vector branches to wrapper08004D6C; its STOP-state branch
calls real Wire HAL_I2C_ListenCpltCallback08007706. No ineffective RX callback
wrap remains. Snapshot/normal key paths retained; no power-policy changes.
Matching Pico BIN1299876 load/verify completed. Upload0B in progress; current
controller09 until explicit Pico restart. Artifacts: outputs/CKS Controller
STOP State Fix - 2026-11-23, with full hashes.json.
0B PCU upload/hash verified and file closed. Pico restart entered09 application recovery; actual0B transfer underway without any switch/power action. Matching full combined ROM fallback also packaged with verified65489D... resident, not flashed. Capture build/cks-stop-state-live.log.

## STOP-state fix physical result and handoff correction
Application5354010B fully transferred/readback-verified:51268B at209309ms.
Initial BOOT acknowledgement lost; startup eventually identified0B. Subsequent
ordinary polling reached5754 attempts with zero write/read errors, unlike09's
repeated recovery. Evidence: build/cks-stop-state-live.log. Grouped human input
and cold-start still pending. Archived PCU independently STAT/hash matches
AA0AE06B...DEA2551, queued path absent.
Pico handoff previously returned immediately on lost BOOT reply and released
bus ownership before application identity settled. A failing regression
reproduced that admission gap. New path tolerates an absent reply, retains
exclusive startup ownership, waits at most10sec for the exact expected app
build, and stops on missing/wrong identity. An explicit boot refusal remains
an error.17 maintenance host cases pass including lost-boot, wrong identity
with lost reply, and missing app. Per-BOOT reply/result/duration logging added.
No unproven CRC-timeout hypothesis promoted to a fix;500ms transaction bound
and controller code unchanged. Pico BIN1300044 cross-build passed; installing
for a same-image handoff check (no intended application erase/rewrite).

### Whole-image response deadline
Same-image hardware check unexpectedly entered a full rewrite: the old500ms
INSTALLED response did not admit the existing image. Let rewrite finish; no
power interruption. Both INSTALLED and BOOT synchronously CRC up to56KiB on
8MHz resident, unlike small packet commands. Added a focused750ms response
regression: old path unnecessarily rewrites, corrected path preserves image.
Only INSTALLED/BOOT now get3sec per transaction; identity/data remain500ms,
sender total remains600sec.18 boot-maintenance tests pass. Additional installed
response/current-image/duration log exposes physical result. Pico BIN1300236
cross-build passes; NOT installed while the previous physical rewrite runs.
Handoff correction physically passed after the repeat full transfer:51268B
verified at209258ms, boot_reply=no elapsed_ms=532, then CONTROLLER STARTED,
identity5354010B, keyboard ready immediately (no startup failure), boot_fault0,
safe_mode=no. Evidence build/cks-handoff-finish-live.log. This confirms the
lost-reply identity path; longer CRC deadline remains to be checked physically.

## Clean same-image verification and BOOT acknowledgement — PASS
Final Pico BIN1300236 installed/load-verified; UF2 SHA
49F8097AD5E20F91F42F6C78D486D91E3ECE0D16020CA87A7B1EE4C2471D6592.
PCU0B requeued after exact-hash removal of its archived copy (local copy retained).
Physical boot log build/cks-crc-deadline-live.log:
- installed_reply=yes current=yes elapsed_ms=532; no erase/write states.
- boot_reply=yes result=0 elapsed_ms=533.
- CONTROLLER STARTED; keyboard identity5354010B immediately ready.
- Display/keyboard/radio/storage ready, boot_fault0, safe_mode=no.
This establishes the checksum-response deadline issue: the previous500ms read
budget plus32ms command transfer expired just before a valid full-image reply.
The3sec bound fixes both same-image detection and final BOOT acknowledgement;
normal data/identity deadlines remain unchanged.18 focused host cases pass.
Grouped human brightness/input/repeat/sticky/F10 plus cold-start check requested.
No firmware update remains running; controller/ROM images unchanged.

## Grouped human acceptance — PASS
User replied "good" to the entire grouped check: KB/LCD brightness change and
restore; Calculator typing123, held Backspace, sticky Shift yieldingAb, F10 exit;
full10sec power removal with batteries out/both DIP OFF; mainboard USB-C + Power
startup, launcher and arrows, then PicoUSB reconnect. Post-cold-start capture
shows fresh counters524 exchanges, zero write/read errors (startup beforeUSB
attachment not captured). build/cks-grouped-input-coldboot-live.log.
Fresh USB listing confirms no controller-update.pcu queued; only applied08/09/0B
archives remain. Basic input, brightness, cold startup and complete self-update
are physically accepted on this CKS32F103RBT6 unit. Optional RTC/graceful power
and deliberately interrupted physical update remain separate open gates.
User can reassemble with all power disconnected and both DIP switches OFF.
No controller update or serial capture remains running.

## Grouped RTC/power/recovery acceptance started
User requested all three remaining checks, grouped. Added candidate-only RTC
observation through existing restricted USB test: optional validated2000..2099
UTC argument seeds the normal WallClock synchronization; no argument only
admits/observes. Prints actual controller oscillator/valid/pending/seconds and
requires two advancing seconds within12sec. USB session closes before test.
Malformed/out-of-range seed regression checks pass; standard Pico BIN1301476
built/load-verified, controller0B and resident unchanged. No dependency change.
RTC admission succeeded. Seed/write/tick proof: build/cks-rtc-tick-live.log;
LSE ready, valid, seconds1795455507..5509. A queued time update caused a one-
second adjustment within the seed test; subsequent no-seed test is monotonic.
Pico-only restart then NO-SEED RTC test passed:1795455557..5559, actual retained
counter advancing. Evidence build/cks-rtc-warm-restart.log and
build/cks-rtc-retained-live.log. Power admission accepted; physical effect is
not yet proven. Grouped Settings cancel, app/button cancel, actual soft-off,
30sec wait/button wake and clock/input check requested with Pico USB removed
only for actual off/wake, mainboard USB-C retained, batteries out.
SD sentinel uploaded/verified: /shared/controller-power-check.txt,54B,
SHA b1ca45f44863fb0b77e87572f706fabfc2d88303a6ae0f82313be3d9d4e242a5.

Recovery fixture prepared but NOT staged: recovery-check-padded-0B.pcu in current
candidate directory; same51268 executable bytes and build0B, plus one trailing
0xFFFF halfword. Payload51270,CRC33D341F0, PCU SHA
06ebd03a1c772dbd3ee9563070a0eaeae0f83f91a718c3bc049decfe1a85484b.
Source exact SHA and both header/payload CRC validated; byte comparison proves
no executable byte changed. This forces a real image replacement without a
new keyboard implementation. Original PCU/combined ROM fallback retained.
No interrupted-update acceptance claimed until actual interruption/recovery.

## Physical soft-off failure and diagnostic preparation
User reports POWERING OFF stayed visible, both backlights stayed on, and brief
Power did nothing, with Pico USB disconnected as instructed. This is a failed
shutdown, not an accepted wake/RTC-retention check. RTC read/tick and Pico-reset
retention above remain valid. No physical interrupted-update test performed yet.
Application5354010C adds a private read-only PD1/CRC16 snapshot at legacy0x11:
phase, quiesce checkpoint, PMU/admission flags, power state, EN ODR/IDR, uptime
and GPIO configuration. It changes no intended power policy. Matching Pico
shutdown loop logs this every2sec while retaining the closed-writer barrier.
Controller application51504B SHA B05AEC41BAB82A5FD26291ECB29289B3F98B11E5403319E4ED8E36564BA1D8F6;
PCU51544B SHA B0811C2EC2472BE3911F47E211E2392E70536657B673828E52E51805E6BF3B04.
Pico BIN1301900 cross-built and load/verify passed. PCU uploaded and independently
STAT/hash verified. Artifacts: outputs/CKS Controller Power Diagnostic - 2026-11-23.
First warm restart found updater peer unresponsive, SDA0/SCL1; no erase/write
began (build/cks-power-diagnostic-install-live.log). Full power cycle requested
without switch changes to clear the retained bus state and install diagnostics.

## Shutdown hang localized; logging correction staged
Cold start installed0C fully:51504B/210261ms, BOOT acknowledgement535ms,
keyboard/storage ready and no fault. RTC seed/read/tick passed. USB SHUTDOWN
reproduced the failure with both USBs connected. Diagnostic repeatedly reports
phase1/checkpoint2/PMU1/admitted1/STOP0/state2/ENout1/ENin1, advancing uptime.
Evidence: build/cks-power-diagnostic-cold-install-live.log,
build/cks-power-diag-shutdown.log, build/cks-power-diag-state.log.
Checkpoint2 is inside PMU.enableIRQ, before any lights/EN change. Actual0C ARM
code calls Print::printf using Serial2; generic board Serial is USART2, but
stock setup initializes only Serial1. Pinned HardwareSerial::write waits forever
when its unopened TX ring fills. This matches repeated startup PMU logs followed
by the shutdown log. A local picoos_pmu.h suppresses XPowers log_e/i/d in every
including TU; upstream files, serial wiring, PMU thresholds and operations stay.
Two focused host tests compile the actual pinned XPowers code with an unopened
UART-ring trap: unadapted code reproduces blockage; adapted code performs100
IRQ updates without serial writes, preserves factory IRQ bits and reports
write failure. Both pass. Corrected ARM disassembly retains read/write calls
and has no Print::printf call in setInterruptImpl.
Application5354010D:49348B SHA BF348C2F1087824211343717493F8A6ADA0E9810798FCA5D8EBC339AA63A9074.
PCU49388B SHA38AC46DD87E8789E8C17A368CC6605D5D385F8C5A01FF92D3F1634CB85486BBD
uploaded/verified; matching Pico BIN1301900 flashed/verified. User cold cycle
requested because hung0C cannot run foreground update entry. No DIP changes.
Physical correction acceptance remains pending. Short-Power suspend/resume
requirement clarified meanwhile; see docs/SUSPEND_SERVICE.md. Graceful shutdown
cannot preserve Pico SRAM and must not be reported as that feature passing.

Correction0D physically installed/readback-verified49348B in201616ms; BOOT
acknowledged515ms, keyboard/storage ready, no fault/safe mode. RTC reseed/tick
passed. USB shutdown now reaches phase2/asleep,checkpoint6,ENout0/ENin0 with
STOP disabled, instead of hanging at phase1/checkpoint2. This physically
confirms the sequencing stall is corrected (both USB cables attached).
Evidence: build/cks-power-log-fix-install-live.log,
build/cks-power-fixed-shutdown.log, build/cks-power-fixed-off-wake.log.
Requested grouped human lights-off, PicoUSB removal,30sec wait,brief Power
wake,launcher/arrows and PicoUSB reconnect. Awaiting that result; no wake,
soft-off retention or interrupted-recovery acceptance claimed yet.
Recovery fixture for0D prepared but not staged: same49348 executable bytes plus
0xFFFF halfword, payload49350/CRC4550D6A9, PCU SHA
40602BE4219189420127EBC175D34D2CB042C28DC1A9DCE3D6EE370C760D7EE3.
Previous0B recovery fixture must not be used to downgrade the logging fix.

User replied good to grouped lights-off,disconnect PicoUSB/mainboardUSB retained,
30sec wait,brief Power wake,launcher/arrows,reconnect PicoUSB. Postwake logs show
normal key events and525 exchanges with zero errors. No-seed actual RTC:
1795458130..8132,valid1/pending0/oscillator1, PASS. Saved SD sentinel remains54B
with exact original SHA b1ca45f44863fb0b77e87572f706fabfc2d88303a6ae0f82313be3d9d4e242a5.
Evidence build/cks-power-wake-rtc-retained.log and USB STAT. Normal graceful
soft-off/button wake/RTC retention accepted for mainboardUSB power arrangement.
No STOP/current/battery-life or app-state-preserving suspend claim.

### Deliberately interrupted update: accepted

User confirmed cutting both supplies during the write of padded-identical0D
(49350B payload; final extra halfword0xFFFF, executable prefix unchanged).
`build/cks-interrupted-update-recovery-live.log` records the first transfer to
20%, then a fresh recovery pass through all49350B in201750ms, complete verify,
BOOT acknowledgement516ms and clean0D startup. Display/keyboard/SD ready,
watchdog_reboot=no,boot_fault=0,safe_mode=no;2093 subsequent bus exchanges had
zero errors. `/shared/controller-update.pcu` absent, applied archive present.
`build/cks-recovery-sentinel.log` preserves the54B sentinel hash quoted above.
No switches, case opening or factory restoration were needed.

### Foreground suspend candidate0E

Application49424B SHA F1A058920D13C3B0CD0E42A6403D8E067F64FD39932E04293BA9D5365D04ACAC.
PCU49464B SHA46EA8DC048469557AA30E4F678EB2E638B95726165514C29A901BE6A77B7CD41.
Matching Pico BIN1304164B built, flashed/verified; PCU uploaded/hash-verified.
No resident update. Initial-install recovery binary and exact artifacts saved
in outputs/CKS Controller Foreground Suspend - 2026-11-23 with hashes.json.
Seven focused host cases pass: real Keyboard HAL worker/input/Power deferral,
admission independence, USB HID callback/inflight release and retained handle,
Bluetooth HID neutral reports/retained session, owner/controller/key models.
A nested bus mutex was caught and corrected before installing the candidate.
See build/foreground-suspend-host-tests.log and build logs of the same prefix.
Physical app-state suspend acceptance pending; installation running.

Installation completed:49424B verified in201831ms, BOOT reply accepted517ms,
exact5354010E identity, display/keyboard/SD ready, boot_fault=0/safe_mode=no.
Startup watchdog_reboot=yes followed the host-requested picotool reboot; there
was no intervening restart in the captured continuous write/verify/start flow.
Grouped unsaved Notepad/caret/lights/Power/no-sleep-typing-replay check requested.
Evidence:build/foreground-suspend-install-live.log. No human acceptance yet.

## 2026-11-23 — suspend acceptance and wake-delay correction

User accepted the grouped unsaved-Notepad suspend/wake behavior, including caret,
text, backlight blanking and no sleep-time typing replay. Three captured cycles
retained the app with zero bus errors, but each logged lights=failed: the OS
compared requested KB brightness against the stock controller's rounded32-step
PWM and unnecessarily held input through the3sec restore retry.

Corrected only the Pico readback comparison, preserving the existing requested
setting and controller behavior. Actual Keyboard HAL tests now emulate stock
rounding and cover all256 request values; both HAL/admission targets pass.
Pico build1304164B passes; exact UF2 archived with hash in the0E artifact folder.
User saved/closed Notepad, Pico load/verify/restart completed. Controller0E was
not reflashed. Passive log build/suspend-wake-pwm-live.log/session71082; one
focused prompt asks for immediate typing after wake. Human latency confirmation
pending. No new controller update, disassembly, or broad OS retest required.

## 2026-11-23 — foreground suspend acceptance closed

User wake-and-immediate-typing recheck: "perfect!" Earlier grouped Notepad check
already accepted unsaved text/caret retention, backlights and no sleep-time key
replay. Corrected Pico log records foreground_suspend=paused followed by
foreground_suspend=resumed lights=ready, with9936 controller exchanges and zero
read/write errors. Evidence: build/suspend-wake-pwm-live.log. Controller5354010E
unchanged; Pico1304164B correction installed. No further update or human retest
for this issue. Leave the user's Notepad open; do not reset or close it.

This closes the scoped state-preserving foreground suspend/wake check, alongside
the prior RTC-retention, graceful soft-off and interrupted-update observations.
Normal automatic RTC/power admission remains separate implementation work;
controller STOP/current-saving acceptance is not implied.

## 2026-11-23 — normal RTC and shutdown startup policy

User requested removing the test-enable requirement. Controller5354010F now
selects an explicit rtc_soft_off startup policy: RTC and ordinary power-off
permission are true on each boot; STOP remains false. Physical SOFT_OFF still
requires ready RTC/no pending write, online PMU and a healthy power sequencer.
The operator-admitted policy remains for isolated fixtures, and explicit STOP
admission remains volatile. No changes to PMU thresholds, charging, GPIO or
power-token ordering. Short Power remains the accepted state-preserving suspend.

Pico confirmation refreshes actual power readiness every500ms with partial
redraws, and no longer consumes Power before the suspend handler. Its RTC
observation no longer sends admission: it checks ticking and OS-clock agreement,
then reports power readiness. Fresh network/manual time still seeds RTC through
the normal clock service; saved old time remains only a fallback.

Five focused host targets pass: updater/startup policy, RTC registers, actual
wall-clock/network-time, power sequence, shutdown transaction. Controller49428B
SHA49A78116C266CEEF45159D5977FC565B49F24EFC20E4B2D0889FFCB1F89C6BB5;
Pico1304372B builds. Exact artifacts/recovery initial image/hashes archived in
outputs/CKS Controller Normal RTC and Shutdown - 2026-11-23. User closed Notepad;
Pico flashed/verified, PCU49468B uploaded and SHA verified668377D5...A09E828.
Existing resident is installing the new application; no DIP changes. Next:
observe automatic RTC/OS-clock/shutdown readiness without enable commands, then
one grouped normal Settings shutdown/wake check. No completion claimed yet.

Normal-startup0F installation completed:49428B verified in201882ms; BOOT accepted
516ms. Display/keyboard/SD ready, boot_fault=0/safe_mode=no. Restricted read-only
RTC observation (no SetCurrentTime and no admission code in the observation)
reported valid/pending0/oscillator1 and1795461190..1192. OS time1795461192;
power_ready=yes; admission_sent=no. Thus automatic startup, retained RTC, OS
clock restoration and shutdown capability are physically observed. Evidence:
build/normal-rtc-power-install-live.log and normal-rtc-power-observation.log.
One grouped normal Settings shutdown/PicoUSB removal/30sec wait/Power wake
check requested. Capture66592 ownsCOM11, normal-rtc-power-shutdown-wake.log.
No power-test enable commands sent and STOP remains disabled.

## 2026-11-23 — normal Settings shutdown/wake accepted

User answered good to the grouped normal F5 Shutdown confirmation, removal of
Pico USB, lights-off,30sec wait, short Power wake and launcher/arrows/clock check.
No test-enable command was sent. The normal-use RTC/shutdown check is passed.
Final read-only clock observation could not open COM11; Windows serial inventory
shows only COM1/6/7. Capture66592 was stopped and released. Asked only for Pico
USB reconnection, explicitly no physical test repeat. Post-wake clock readback
remains pending connectivity; do not conflate this with a shutdown failure.

## 2026-11-23 — corrected time retained; clock shutdown barrier installed

User clarified the original clock looked hours off (~18:06, date unknown), then
set time and repeated normal shutdown/wake: correct. Post-wake read-only check
PASS: RTC1795461807..1809, OS1795461809, power_ready=yes/admission_sent=no.
The original offset is not attributed to any confirmed cause.

Separate code inspection found a fresh-time sync/shutdown race. Shutdown now
waits up to3sec for the normal maintenance owner to obtain RTC write readback,
then joins it and checks the revision again before save/close/unmount/commit.
Unconfirmed time refuses shutdown safely, resumes maintenance and preserves the
current OS time. A saved fallback never overwrites retained RTC. Actual device
clock and shutdown transaction host targets pass; Pico1304684B cross-build and
flash verification pass. Controller0F unchanged. After reboot, read-only RTC
1795461995..1997/OS1795461998/power_ready=yes/admission_sent=no PASS.
Artifacts: outputs/CKS Controller Normal RTC and Shutdown - 2026-11-23/PicoOS RTC
shutdown sync fix.uf2 and clock-sync-fix-hash.json. Evidence uses build/shutdown-
clock-barrier-* logs. No serial capture/session remains open. User's clock was
not reseeded or altered by these observations. No new human retest requested.
Normal RTC/shutdown is enabled and accepted; standby current/STOP remains deferred.
