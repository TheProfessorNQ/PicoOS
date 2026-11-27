# Controller update candidate — 2026-11-21

## Public controller preview 53540114

PicoOS Preview 5 and System Updater 0.2.0 can fetch a signed controller release from the public [controller feed](https://github.com/TheProfessorNQ/PicoOS-Releases/tree/main/controllers). In the downloader F3 selects Controller and F2 selects Preview. Enter checks, then Enter downloads. Back in Update Status, F2 selects the controller; confirm the displayed build to queue it for the boot-time installer. A download alone does not initiate a write. [ROM and SD instructions](CONTROLLER-PUBLIC-INSTALL.md).

The preview pointer is a 112-byte `PCCTRL01` record signed by the PicoOS release authority over its build ID, PCU length and SHA-256. PicoOS checks controller capability, build ordering, target, layout and file size before queuing, and rehashes the complete PCU into a private temporary file before renaming it into the existing recovery path. The PU/1 receiver and its interrupted-write recovery protocol are unchanged. Every published build has its own directory and includes the matching ROM image, corresponding controller source and checksums. Stable promotion requires on-device acceptance.

### Cutting the next preview

Build the resident with `scripts/stm32-updater-build.ps1` and the application with `scripts/stm32-firmware.ps1 stock-updatable-proof`. Give the application a unique build identity and use the host install/update packers to put `initial-install.bin` and `controller-update.pcu` in `build/controller-public/<eight uppercase hexadecimal digits>`. Refresh the release-specific build ID and documentation. `scripts/sign-controller.ps1 -Directory <directory>` verifies both images, packages corresponding source, and signs the descriptor using the existing Windows release key. Run `scripts/test-ota.ps1 -Package <signed-os.pup> -ControllerDirectory <directory>`. Publish with `scripts/publish-controller.ps1 -Directory <directory> -Checkout <clean-public-checkout>`. This publishes the immutable files and preview pointer in one commit. Verify with `picoos_ota_download_check --controller <directory>`. The source archive includes pin information, upstream sources, the license, build instructions and the bench procedure.

## Current status — 2026-11-23, build5354010B
The corrected resident and stock-derived controller application are installed.
Full51268B self-update/readback verification passed; normal polling then reached
5754 exchanges with no read/write errors. The Pico handoff now verifies the
expected running build even when the final BOOT reply is lost; this path passed
on hardware with keyboard ready immediately. The subsequent checksum-deadline
correction physically passed in Pico BIN1300236: current image recognized in532ms, BOOT acknowledged in533ms, no rewrite and keyboard ready immediately.
Only INSTALLED/BOOT commands use3sec, because both synchronously CRC the image
on the resident's8MHz clock; ordinary packets retain500ms.18 focused boot tests
pass. No further ROM installation or switch changes for these Pico corrections.
Grouped human brightness/input/repeat/sticky/F10 and cold-start checks PASS.
Post-cold-boot524 exchanges had zero errors; queued update absent. Optional
RTC/graceful-power services and physical interrupted-update recovery remain
unaccepted. Factory128KiB backup and verified ROM restore remain available.
The chronological entries below record earlier intermediate states.

Current 2026-11-23 controller status (supersedes historical entries below):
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


2026-11-23 current development: factory controller restoration/readback and
normal input are confirmed. New candidate `53540108` fixes two separately
reproduced bus defects: the polled resident must finish an old STOP before
acknowledging a following ADDR; the stock app's pinned STM32 HAL omits the
one-byte completion callback in its BTF path. A narrowly scoped IRQ wrapper
completes that path without changing stock PMU policy or modifying upstream
toolchain files. Both reproductions and corrected tests pass; physical custom
transport and self-update acceptance remain OPEN. Candidate artifacts are in
`outputs/CKS Controller Ordered Bus Candidate - 2026-11-23`.

The sender now probes a retained resident session after validating the entire
source package. Only the same length/CRC/build can resume, at a validated offset
and phase; another active image is rejected without mutation. Warm Pico reset
no longer necessarily requires a cold controller reset. Tests cover receiving,
erase, verification and completed sessions, plus session-ID collision and a
foreign image. This is software evidence, not physical recovery acceptance.
10kHz transfers require over200sec for a maximum image; the total bound remains
600sec with eight failed exchanges. Failure reports include phase, result,
bytes and elapsed time. Launcher appearance alone never proves update success.

Current installation: corrected resident ROM write/full readback passes; app
and metadata intentionally erased, upper64KiB unchanged. Matching Pico update
and hash-verified SD package installed. Normal-switch boot/full transfer is
pending. Earlier installation history below is historical; see the CKS proof.

2026-11-23 exact-unit correction: CPI2.0 has CKS32F103RBT6/128KiB. Old packaged
residents reject it and must not be used. Source now explicitly selects CKS RB,
with unchanged lower64KiB geometry and focused admission/bounds tests. New image:
`outputs/CKS Controller Candidate - 2026-11-23/initial-NOT-ACCEPTED.bin`.
See `../proofs/CKS_CONTROLLER_2026-11-23.md` for review and build evidence.
Factory restoration/readback and normal launcher/input boot passed. The corrected
combined image is now ROM-written/verified, with full128KiB readback showing the
upper64KiB unchanged. First custom boot exposed batteryless stale-low-SOC
shutdown and an idle-check SR2 read consuming pending I2C ADDR events. Both
corrected with focused tests; current BA950366…EBC5FE53 resident installed and
UART-traced through Pico HOLD/BOOT to the application. Normal input and physical
updater acceptance remain pending; ROM programming does not prove self-updating.

Stage: implemented and software-checked **boot-only maintenance candidate** for
the standard Pico 2 W and stock-derived controller application. Corrected CKS
image installed2026-11-23; normal boot/grouped acceptance pending. Ordinary
prepared outputs and factory recovery images are unchanged.

## Architecture decision

Run controller maintenance during PicoOS startup, before ordinary filesystem
clients, keyboard polling, radio workers or apps start. This supplies exclusive
ownership without needing a live update to compete with foreground owners.
There is no live Settings update action or app-accessible controller programmer.

Only the opt-in `-ControllerUpdate` firmware consumes the explicit request
`0:/shared/controller-update.pcu`. It validates the complete header, exact length,
vectors and CRC before changing the controller. It closes the file and checks SD
sync/unmount before requesting a controller reset. The file itself preserves
intent if that reset also removes Pico power. The next boot resumes from it.

In recovery, the sender checks the package again. A matching fully verified
installed image skips erasing/writing. Otherwise it writes bounded chunks,
closes the package before committing, and waits for full flash verification.
After success it renames the request to
`controller-applied-BUILD-CRC.pcu`, syncs/unmounts, requests application boot,
and checks the returned controller identity before ordinary input starts.
An archive collision/failure retains the queued request and does not boot the
application; correct that file condition before retrying. Failed close/sync or
uncertain entry stops startup with ownership retained, rather than permitting
normal clients to reuse an uncertain filesystem.

Other failures retain the package and report a USB log message; a missing or
incomplete controller application can remain in recovery while PicoOS provides
its USB file-transfer path. There is no keyboard input in the resident updater.
The service has a progress display with partial updates; there is no interactive
cancel button during this startup operation. Interrupted updates recover by
retrying, not by automatically restoring the previous image.

## One initial controller installation

The combined initial image has these fixed ranges within documented 64 KiB:

| Offset | Purpose |
|---|---|
| 0–8191 | Independent resident updater |
| 8192–64511 | Relocated stock-derived application, maximum 55 KiB |
| 64512–65535 | Validity metadata, unused bytes erased |

The resident establishes HSI at 8 MHz, uses its own polled I2C1 receiver and
bit-banged PMU bus, keeps Pico power available without a valid keyboard app,
and preserves long-key/low-battery shutdown handling. It does not change charge
voltage/current policy or option bytes. Explicit reset entry uses backup DR9/10;
RTC DR1/2 remain untouched. A valid application normally starts after a three
second recovery window; PicoOS sends HOLD early, before USB/RTOS startup.
BOOT waits for the reply to finish and rechecks the image before transferring
control. These timing and electrical assumptions still require board acceptance.

Relocated build `0x53540108` includes updater entry, optional RTC and power admission.
RTC starts disabled; guarded PU command 9 admits it until controller reset.
The opt-in RP candidate accepts `usb-test.ps1 -Test CONTROLLER_RTC` at the
launcher. It checks current identity/capability under the keyboard bus lock,
sends the guarded command, validates session/build/CRC and refreshes the ordinary
controller session. No factory or unrecognized controller receives it. A failed
reply does not prove the command was unapplied; check the reported RTC state.
Admission is not proof that the oscillator or time retention works. No different
keyboard image is needed for this grouped check. Candidate command11 admits
soft-off or soft-off plus STOP after RTC admission. SOFT_OFF appears only after
actual RTC/PMU readiness; it remains off by default. The RP candidate now binds Settings and physical-button shutdown through
cooperative app exit and worker cleanup. Optional controller GPIO has no physical
allowlist and remains disabled; see `SHUTDOWN_SERVICE.md` for power gates.

## Build and evidence

Use the pinned tools; no dependency versions changed:

```powershell
.\scripts\stm32-updater-build.ps1
.\scripts\stm32-firmware.ps1 stock-updatable-proof
# Build host targets controller-install-pack and controller-update-pack first.
.\build\host-debug\controller\controller-install-pack.exe build/stm32-resident-updater/resident-NOT-ACCEPTED.bin build/stm32-stock-updatable-proof-output/picocalc_keyboard.ino.elf build/stm32-power-candidate/initial-NOT-ACCEPTED.bin 53540106
.\build\host-debug\controller\controller-update-pack.exe build/stm32-stock-updatable-proof-output/picocalc_keyboard.ino.elf build/stm32-power-candidate/application-NOT-ACCEPTED.pcu 53540106
.\scripts\firmware.ps1 -Configuration Release -ValidationFeatures storage -Stage2FixtureHeader firmware/profiles/everyday.hpp -ScreenCapture -ControllerUpdate
```

Packers refuse existing destinations. Never flash the application-only BIN or
the `.pcu` as an initial image. The combined BIN is still marked NOT ACCEPTED;
do not label it physically accepted. The coordinated PicoOS uses layout4:
1.5MiB full reservation, executable1408KiB hard/1392KiB engineering, journal
0x160000 and bonds0x170000. See `MONDAY_INSTALLATION.md` and the current proof
for matching artifacts and measured sizes. Older candidates remain preserved.

## Bounded first physical session

1. Establish verified loader, two exact-unit factory reads and factory recovery
   under `STM32_RECOVERY.md`; then install the combined candidate once.
2. Collect one combined report on keys/modifiers, both lights, battery/mainboard
   power and forced-off behavior. Admit RTC explicitly for oscillator/time/reset
   observations through the restricted USB command. Do not repeat accepted app tests.
3. With the verified recovery route retained, check early HOLD, one closed-case
   application update, restart/identity and targeted interrupted-update recovery.
   Measure actual power continuity and I2C timing; host simulation is not proof.
4. Only after the required baseline/RTC/power review, explicitly admit power and
   collect soft-off, button wake, retained time and sleep-current observations
   as one grouped phase on the same image. Defer unsafe/unproven behavior; no
   extra flash or repeated app matrix is needed merely to change admission.

If a phase fails, diagnose that result and batch the correction. Do not require
one controller reflash or case opening per successful feature. Updater replacement
or emergency ROM recovery may still require the switches; ordinary application
updates are the closed-case goal. Nothing has been flashed during this session.
