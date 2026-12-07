# Developer Setup

For the standard Pico 2 W, the [developer handoff](docs/DEVELOPER_HANDOFF.md)
lists the matching firmware, controller, SD apps and portable Windows simulator.

For a confirmed 64 KiB **STM32F103R8T6**, use [the R8 build and installation instructions](controller/variants/STM32F103R8T6/README.md).
`./scripts/stm32-updater-build.ps1 -Controller STM32F103R8T6` selects the separate
`build/stm32-resident-updater-r8` directory. The default build and coordinated
release packaging still target the 128 KiB CKS32F103RBT6.

For developer enrollment and independent app releases, see the [App Repo publishing guide](docs/APP_STORE.md).

2026-11-24 `scripts/test-smb-session.ps1` extracts and compiles the production
SMB connect/test methods against deterministic radio/protocol boundaries and
the real share validator. Covers wake-before-socket, anonymous/named login,
root stat, cancellation, failures and lease/session cleanup; it does not
replace real-server/device interoperability checks. No dependency change.

2026-11-24 firmware builds now validate the linked USB descriptor chain with
`scripts/check-usb-descriptors.ps1`: ordered zero-based interfaces, IAD placement,
unique endpoint addresses, lengths and counts. The gate caught HID3 before CDC0
in the prior configuration. Uses the existing pinned Arm nm and PowerShell;
no dependency change. USB class/endpoint identities remain unchanged by the fix.

2026-11-24 sleep indicators: `calc_sleep_indicator_tests` compiles the actual
controller battery handlers and the Pico heartbeat owner, testing sleep/wake,
callback masking, unavailable radio and retained critical-battery cutoff.
The stock-derived build permits the deliberate battery indicator adapter but
still compares low_bat/start_chg/stop_chg against pinned upstream. No dependency
version, bootstrap or loader change.

2026-11-24 standby uses the existing pinned Pico SDK `pico_low_power` library
for its post-ROM-reboot sleep workaround; the resident supplies its own bounded
SMP/FreeRTOS sleep sequence. No dependency download/version change. Focused
`calc_standby_hal_tests` compile the production HAL against register stubs;
they prove sequencing and restoration, not actual power consumption. See
proofs/STANDBY_2026-11-24.md for the standard-board build and physical gates.

2026-11-23 PMU integration uses local `picoos_pmu.h` in the controller sketch:
it suppresses the pinned library's implicit Serial2 logging, which otherwise
blocks after filling an unopened UART buffer. No upstream/dependency changes.
When the pinned XPowers dependency is present, host targets
`calc_controller_pmu_fixed_tests` and `calc_controller_pmu_reproduce_tests`
exercise its actual IRQ implementation with a serial-ring trap and fake PMU.

2026-11-23 controller bus correction: stock-derived builds link a project-owned
wrapper around the pinned F1 HAL event handler to complete zero-count slave
LISTEN transfers reached through BTF and finish STOP reception when Wire rearms
RX with ACK off, bypassing HAL's listen completion. Upstream files stay unchanged;
the exact HAL file hash is checked from dependencies.lock.json before building.
Run `scripts/test-stm32-wire-completion.ps1` for the focused host check: it extracts
the actual pinned TXE/RXNE/BTF/STOPF functions and demonstrates both failures,
then checks production event-wrapper ordering and single byte/listen completion.
Do not rely on wrapping the weak RX callback itself: internal HAL calls bypass
that linker interposition. Inspect the compiled event-handler branch and its
call to the real Wire listen callback when changing this adapter.
No dependency download/version/bootstrap installation change is needed.

2026-11-23 controller maintenance: optional stm32flash 0.7 is now recorded in
dependencies.lock.json. Download the official SourceForge Windows binary archive
through a browser, verify its archive_sha256, and extract into the listed install
directory. Direct HTTP clients returned HTML here; never execute that response.
Verify executable_sha256 before use. Bootstrap behavior is unchanged: this manual
maintenance tool is not required for builds and is not installed automatically.
Its help command runs locally; actual controller access remains gated by
docs/STM32_RECOVERY.md.

2026-11-21 GPIO support uses `hardware_adc` from the existing pinned Pico SDK;
no new external dependency or toolchain version. Rebuild all native packages
for ABI0.27. See docs/APP_GPIO.md and docs/GPIO_INSTALLATION.md.


Latest coordinated set: ABI0.26 in `outputs/PicoOS Extended Candidate - 2026-11-21`.
`scripts/package-coordinated.ps1` prepares a new folder without flashing; verify it
with `.deps/python-build/python.exe -X utf8 scripts/verify-coordinated.py <folder>`.
The earlier Monday folder remains an independent ABI0.25 baseline.

Coordinated Monday candidate: build the standard everyday profile with
`-ScreenCapture -BluetoothData -ControllerUpdate`, rebuild native apps, run
`stm32-updater-build.ps1` and `stm32-firmware.ps1 stock-updatable-proof`, then
`package-coordinated.ps1`. Packaging validates apps and creates a clean4MiB UF2,
combined STM32 initial BIN, later PCU, hashes and grouped instructions. It never
accesses hardware. `test-clean-pico2w-uf2.py` checks the clean-image encoder.
`everyday-firmware.ps1` now selects both resident services; its publish step
should only be used deliberately. No dependency versions changed.

Current source uses ABI0.26 and flash layout4 (1.5 MiB resident reservation).
The preserved Monday package is ABI0.25; do not mix its apps with current builds.
Hostname routing and the additional Bluetooth clients are documented in
`docs/HOSTNAME_LOOKUP.md` and `docs/BLUETOOTH_CLIENT_SERVICES.md`.
BTstack core memory remains static. Firmware CMake enables dynamic optional HID
host pools only for `btstack_memory.c`; do not define HAVE_MALLOC globally.
Do not install it with old app bundles or reinterpret an old pin journal.
Use the clean development installation in `docs/FLASH_LAYOUT_UPGRADE.md`;
the user has authorized discarding test data and pins without migration.
`-BluetoothData -ControllerUpdate` together builds the combined standard-board
candidate; app-defined BLE and radio demand are described in
`docs/APP_DEFINED_BLUETOOTH.md` and `docs/RADIO_DEMAND.md`.

This document is the complete handoff for setting up a new Windows development
machine. Exact downloaded versions and integrity values live in
`dependencies.lock.json`; that file is the source of truth.

Restricted PicoCalc W5500 acceptance uses `scripts/firmware.ps1
-ValidationFeatures wired -Stage2FixtureHeader <exact-current-header>` with
optional `-RemoteUiTest`. It uses the aligned PIO transport, disables Wi-Fi and
the PSRAM app provider, and leaves ordinary firmware activation unchanged.
See `docs/W5500_RESIDENT_TEST.md`. No new dependency is required.

The standard Raspberry Pi Pico 2 W is the only active compute-module target.
Pimoroni Pico Plus 2 W work is deferred by user decision (2026-11-15). Routine
verification, SD bundles, Stage 2/recovery kits and their ZIPs use only the
standard target. Retained Plus source/configuration is for a future resumption;
do not spend routine development time maintaining or validating that target.
The Plus-only simulator lifecycle test is also off by default
(`PICOOS_TEST_DEFERRED_PLUS=OFF`); shared allocator/ABI model tests remain active.

## What is required

Optional isolated DHCP acceptance uses `scripts/dhcp-test-host.ps1` from an
administrator PowerShell. It compiles a small standalone program with the
Windows-supplied .NET Framework 4.8 C# compiler (verified file version4.8.9232.0).
No download or bootstrap change is needed. The executable has narrowly scoped
temporary firewall rules; existing PowerShell firewall blocks remain unchanged.
See `docs/NETWORK_ADDRESSING.md` for adapter/MAC restrictions, stop and cleanup.
This helper is not a prerequisite for firmware/app builds.

The optional `scripts/bootp-test-host.ps1` request generator uses that same
compiler and isolated adapter. It emits BOOTP requests, logs replies without
applying addresses, stops automatically and removes its temporary firewall
rules. See `docs/BOOTP_AND_USB_KEYBOARD.md`; it is not the DHCP server helper.

ABI0.22 USB HID uses TinyUSB already pinned by the Pico SDK submodule; no new
download/runtime dependency is needed. The resident target supplies a custom
CDC+reset+keyboard descriptor and enables the HID class. The copied SDK
descriptor retains its original MIT notice. See `docs/BOOTP_AND_USB_KEYBOARD.md`.

Resident Wi-Fi setup is available through F5 → WI-FI; see
`docs/WIFI_SETUP.md`. Its eight-profile store uses existing libraries and adds
no dependency or app ABI change. The firmware compiles the human-paced Wi-Fi
form and address/lease UI with `-Os` to keep shared editor/Form code within the existing flash budget;
radio, display and SRAM flash-lockout optimization settings are unchanged.

For connected PicoCalc maintenance, `scripts/usb-files.ps1` transfers SD files
through the Pico USB CDC port using the existing PowerShell/.NET installation.
See `docs/USB_FILE_TRANSFER.md`; close serial capture clients before transfer.
The script and guide are included in every hardware-validation kit. No new
dependency or application ABI is introduced by this maintenance service.

Firmware builds audit the linked SRAM flash-lockout worker as well as stack and
memory budgets (`scripts/check-flash-safety.ps1`). Its source always uses `-O3`
so atomic operations stay inline even in Debug builds. A failed instruction
audit requires reviewing the worker's IRQ-disabled interval; do not bypass it.

Firmware builds also check both scratch SRAM banks against the SDK's reserved
stack boundaries. Display and screenshot row buffers occupy their otherwise
unused lower regions; overlap must fail the build. See `docs/RTOS_PLAN.md`.

`scripts/check-libc-memory.ps1` checks the linked newlib allocator and `mallinfo`
use the resident recursive lock hooks. The SDK allocation wrappers and pinned
allocator are retained. Shell/worker memory snapshots report libc separately
from FreeRTOS; they measure sampled availability, not every transient peak.

For the isolated first-boot LCD diagnostic, run `scripts/lcd-lab.ps1` after the
normal bootstrap. It requires no additional dependencies and outputs a clearly
named test UF2 under `outputs/`; see `docs/LCD_DIAGNOSTIC.md`. It does not replace
the normal firmware build or close the physical display gate.

- Windows 10 or Windows 11, x64.
- PowerShell 7.4 or newer. USB maintenance uses modern .NET hex conversion and
  stream hashing APIs; Windows PowerShell 5.1 and early PowerShell 7 releases
  are not the supported host baseline. Hardware transfer tests used 7.6.9.
- Git 2.40 or newer.
- Visual Studio 2022 with:
  - MSVC x64/x86 C++ build tools;
  - a current Windows SDK;
  - CMake tools for Windows;
  - Ninja.
- The repository-local Pico SDK and its pinned BTstack submodule, Arm GNU
  Toolchain, picotool, build-only Python interpreter, FreeRTOS Kernel, libsmb2
  and libssh2 sources, and separate STM32 controller build tools installed by
  the bootstrap script.

Python is not an application language or PicoOS runtime. A pinned, local Python
interpreter is nevertheless a build-only dependency of the official Pico SDK for
generating RP2350 boot-stage artifacts. PicoOS and its applications do not use
Arduino. The separate keyboard/power-controller image follows ClockworkPi's
upstream STM32duino build recipe, so the pinned Arduino CLI and STM32 core are
build tools for that second chip only; the graphical Arduino IDE is not needed.

## First-time setup

For SD startup recovery testing, `firmware.ps1 -StorageProbeFailures 5` requires
the standard board, restricted `storage` validation and an exact fixture header.
It writes to a separate `-sd-retry5` build directory. Restore the non-injected
image afterward; see `docs/SD_STARTUP_RECOVERY.md`. No dependency change.

For the explicitly enabled standard-board USB screenshot/key testing build,
see [REMOTE_UI_TEST.md](docs/REMOTE_UI_TEST.md). `firmware.ps1 -RemoteUiTest`
requires restricted storage validation and uses a separate output directory;
ordinary firmware excludes these hooks. The PC client uses existing PowerShell
/.NET SerialPort and System.Drawing, adding no downloaded dependency.

Open PowerShell in the repository root and run:

```powershell
.\scripts\bootstrap.ps1
.\scripts\dev.ps1 doctor
.\scripts\dev.ps1 all
.\scripts\stm32-firmware.ps1 doctor
.\scripts\stm32-firmware.ps1 baseline
.\scripts\stm32-firmware.ps1 logic-proof
.\scripts\stm32-firmware.ps1 diagnostic-proof
.\scripts\apps.ps1
.\scripts\firmware.ps1
```

`bootstrap.ps1` downloads pinned official dependencies into `.deps/`, verifies
all archive SHA-256 values, checks every Git commit, and initializes the exact
BTstack and FreeRTOS RP2350 community-port submodules. Both `.deps/` and the download cache
are excluded from version control. Production firmware links the pinned
FreeRTOS and libsmb2 versions for network file exchange.
The official libssh2 source archive is pinned for the app-owned SSH Terminal;
only the isolated hardware lab links it into a resident image. BTstack remains
the Pico SDK-provided Bluetooth Classic/LE foundation; its resident integration
is designed in `docs/BLUETOOTH.md` and is not yet advertised to applications.

Expected successful results:

- Host tests report `100% tests passed`.
- `build/host-debug/tools/capp-pack/capp-pack.exe` exists.
- `build/host-debug/simulator/picoos-sim.exe` and the compiled Hello app exist.
- `build/apps-pico2w/packages/hello.capp` exists and passes strict validation.
- `build/firmware-pico2w/picoos.uf2` exists.

The current UF2 contains the PicoCalc drivers, full `.capp` validator,
SRAM-first hybrid loader, managed XIP fallback installer, application services, launcher,
settings, fault recovery, and optional Wi-Fi time support. The native call is
deliberately gated until the user's PicoCalc validates display, keyboard, SD,
flash installation, launch/return, and recovery. Follow `docs/HARDWARE_TEST.md`
for that first hardware run; a successful cross-build is not physical proof.

The first-boot SD bundle is built with `scripts/bundle.ps1`. After building
the Release host tools and apps, `scripts/stage2-kit.ps1` prepares separate
test UF2s and the two exact packages used for the initial native launch proof.
See the Stage 2 section in `docs/HARDWARE_TEST.md` for the acceptance order.

After Stage 1, Stage 2 and recovery acceptance, restricted feature builds are
available without changing ordinary firmware defaults:

```powershell
.\scripts\stage2-kit.ps1 -Feature storage
.\scripts\stage2-kit.ps1 -Feature printing
.\scripts\stage2-kit.ps1 -Feature file-exchange
.\scripts\stage2-kit.ps1 -Feature combined
```

Each uses a separate `build/firmware-pico2w-validation-<mode>` directory and
`build/validation-<mode>-kit`, and binds allowed app paths, complete seals and
placements to that image. Firmware configuration rejects feature activation
without an exact fixture allowlist or with a bare-board/other-target build.
`docs/FEATURE_VALIDATION.md` describes the test procedure; the cross-feature
implementation inventory is `docs/PREHARDWARE_AUDIT.md`. Dependencies are
unchanged. A prepared test image is not a completed physical test.

`scripts/stage2-kit.ps1 -Recovery` prepares the later recovery-only build in
separate directories. It adds exact XIP fixtures for an SD package update,
a controlled fault, and watchdog recovery. Use these only after Stage 2 passes.
After generating all three kit directories, run `scripts/package-bringup.ps1`
to validate the ZIP contents against their checksums and publish them in `outputs/`.
Run `scripts/capture-serial.ps1` with the Calc's COM port to save a text log
over USB while it boots or enters diagnostics.

`stm32-firmware.ps1 baseline` independently rebuilds ClockworkPi's pinned
factory controller source for the Generic F103R8Tx using the specified XPowers
fork. It establishes a reproducible known-good starting point and recovery
artifact; it neither flashes a controller nor claims hardware validation. The
PicoOS controller protocol/model is host-tested. The user-authorized stock-derived
candidate can now be built offline with `stm32-firmware.ps1 stock-candidate`;
installation remains gated on device-specific factory backup/restore. See
`docs/STM32_STOCK_ROADMAP.md` and `docs/STM32_RECOVERY.md`.

The stock-candidate action checks the original per-file SHA-256 manifest and
retains stock PMU/setup plus unchanged board support. It uses the existing pinned
tools (no new dependency/version or bootstrap behavior) and writes to
`build/stm32-stock-candidate*`. It never flashes either processor. The candidate
retains the factory FIFO/register interface while adding guarded queue access,
bounded command parsing and read-only key-state diagnostics. Full RTC/power/GPIO
models are not advertised as implemented hardware. The original proof targets
remain compile-only and must not be confused with this integrated candidate.

The current pair uses private controller protocol 1.2 (debounced Caps included).
Build both `stm32-firmware.ps1 stock-candidate` and the standard everyday profile
after changing it. No native app rebuild is needed for this private protocol.
The RP keyboard/controller codec path compiles with size optimization; clock
and I2C transfers dominate its runtime. Its optional controller state is a
bounded, once-per-boot RTOS allocation, with refusal/retry on failure. Factory
keyboard operation does not allocate it. Focused checks are
`calc_controller_keys_tests`, `calc_keyboard_controller_hal_tests`,
`calc_input_policy_tests`, `calc_stm32_stock_tests`, `calc_stm32_controller_tests`.

`stm32-firmware.ps1 logic-proof` separately cross-compiles the complete portable
PicoOS protocol, model, server, transaction endpoint, and RP client for the
STM32F103R8 target. It measures language/toolchain compatibility and memory
cost, but intentionally contains no keyboard, PMU, RTC-register, rail, or sleep
adapter and must not be flashed.

`stm32-firmware.ps1 diagnostic-proof` cross-compiles the smaller restricted
first-contact runtime. It accepts only identity, status, session sync, key
events/snapshot, and diagnostic reads. State-changing service groups are
rejected before dispatch and its hardware policy cannot enable physical
outputs. This remains a non-flashable proof: it has no stock-behavior or board
adapter integration.

`stm32-firmware.ps1 backlight-proof` compiles/links the actual PA8/PC8 backlight
board adapter with the pinned F103R8 core. It uses four build jobs and writes
only to `build/stm32-controller-backlight*`. The proof retains the real driver
but never calls it and leaves output permission disabled. It must not be
flashed: keyboard, PMU, charging, I2C and power-button integration are absent.
The ordinary host suite also compiles the board driver with fake peripherals
to check output sequencing and failure handling. No dependency change is needed.

FreeRTOS, socket-mode lwIP, and libsmb2 are now ordinary production-firmware
dependencies. To reproduce the isolated transport measurement and the complete
production integration regression, use:

```powershell
.\scripts\smb-proof.ps1 -Target pico2w
.\scripts\smb-firmware-proof.ps1 -Target pico2w
.\scripts\smb-firmware-proof.ps1 -Target pico2w -BareRuntimeLab
```

The proofs are build-only and contain placeholder, nonfunctional credentials.
For a current restricted hardware kit, `scripts/package-bringup.ps1
-FeatureOnly combined` verifies and refreshes just that existing kit's ZIP.
It does not build firmware or refresh unrelated older test kits; run
`scripts/stage2-kit.ps1 -Feature combined` first when code/packages changed.
Socket-mode lwIP enables `LWIP_SO_LINGER`. SMB explicitly requests zero linger
when destroying a finished/abandoned session, after successful jobs have synced
and closed their files. This prevents unacknowledged traffic on a broken session
from retaining the server's staging-file handle. Other socket users retain their
default close behavior. The pinned libsmb2 sources are unmodified.
The second command rebuilds the same complete FreeRTOS/socket-lwIP/libsmb2 runtime
used by the ordinary release configuration in a separately named proof tree.
The final command builds a recoverable bare-Pico scheduler/CYW43 resource lab;
it skips PicoCalc-only peripherals, runs the APP_STACK probe, reports stack/heap headroom over USB, and
automatically returns to BOOTSEL after 90 seconds. It is not an SMB or PicoCalc
functional test.
See `proofs/smb-transport/README.md` for measured flash/SRAM totals and limits.

To reproduce the isolated authenticated SSH proof on a loose Pico 2 W:

```powershell
.\scripts\lab-firmware.ps1 all -Ssh
# Load build\lab-pico2w-ssh\picoos-lab.uf2, then:
.\scripts\ssh-lab-test.ps1 -Port COM10 `
  -WifiFile C:\path\to\wifi.txt `
  -PuttyShortcut C:\path\to\saved-session.lnk `
  -ExpectedHost 192.168.2.58
```

The Wi-Fi file uses `SSID=...` and `Password=...`; the PuTTY shortcut must carry
`user@host` and `-pw` arguments. The test never prints those values. It verifies
the independently pinned ECDSA host key, authenticates, allocates an xterm PTY,
executes a fixed harmless marker command, and checks the response. This is an
optional lab proof, not a production credential-storage mechanism and not a
PicoCalc hardware validation.

## Daily host development

Controller updater build-only checks use the already pinned tools, with no new
dependency, installation or device access:

```powershell
.\scripts\stm32-updater-proof.ps1
.\scripts\stm32-firmware.ps1 stock-updatable-proof
# After building host targets calc_stm32_updater_tests and controller-update-pack:
.\build\host-debug\tests\host\calc_stm32_updater_tests.exe
.\build\host-debug\controller\controller-update-pack.exe build\stm32-stock-updatable-proof-output\picocalc_keyboard.ino.elf build\stm32-stock-updatable-proof-output\candidate.pcu 53540104
```

The first script retains all receiver/flash/I2C functions in an8KiB Cortex-M3
link proof using the pinned STM32 GCC14.2.1 tool. The ELF intentionally has no
reset vector and is **not flashable**. The second action relinks stock-derived
keyboard/RTC at0x08002000, reserves the final1KiB page, checks vectors and55KiB
capacity, and writes to separate `build/stm32-stock-updatable-proof*` directories.
Its upstream linker receives maximum_size64512 and subtracts8192 itself; do not
pass56320 as that property. `build.flash_offset` also sets VTOR in SystemInit.
The packer checks ELF load addresses/entry/vectors, rejects raw BIN input and
old-base images, and refuses existing output paths. Match the
build-ID argument to StockExtension::build_identity. Neither the relocated BIN
nor `.pcu` is an initial-install image. The real resident startup/power image is
built by `scripts/stm32-updater-build.ps1`; `controller-install-pack` combines it
with the relocated ELF and initial metadata. The matching RP profile uses
`firmware.ps1 -Configuration Release -ValidationFeatures storage -Stage2FixtureHeader firmware/profiles/everyday.hpp -ScreenCapture -ControllerUpdate`.
This explicit profile alone enables boot-time update requests. Full commands,
limits and remaining hardware/admission gates: `docs/CONTROLLER_UPDATE.md`.
No current everyday artifact is replaced by these commands. Dependencies stay
at their existing locked versions.

```powershell
.\scripts\dev.ps1 all
```

Other useful commands:

```powershell
.\scripts\dev.ps1 configure
.\scripts\dev.ps1 build
.\scripts\dev.ps1 test
.\scripts\dev.ps1 clean
.\scripts\dev.ps1 all -Configuration Release
.\scripts\dev.ps1 simulate
.\scripts\package-emulator.ps1
```

`simulate` builds the host modules and RP2350 packages, then opens the 320x320
PicoOS home screen. Use the arrows and Enter to launch an app. Escape performs
back/cancel navigation, F10 exits to the launcher, and Backspace remains
editing-only. Each `.capp` supplies the catalog metadata,
icon, and durable ID while the simulator runs the matching Windows DLL from the
same source. The RP2350 package remains a different binary and is never executed
by Windows.

`package-emulator.ps1` creates the portable Windows-only
`outputs/PicoOS Emulator.zip` showcase. It uses a separate statically linked
Release build, includes all host app modules and only the `.capp` catalog data
the launcher needs, and excludes firmware, source, toolchains, and debug files.
The full `scripts/verify.ps1` release pass also regenerates this archive after
building apps, preventing a successful but stale showcase from omitting newly
added applications.

## Firmware development

```powershell
.\scripts\firmware.ps1
```

Useful variants:

```powershell
.\scripts\firmware.ps1 configure
.\scripts\firmware.ps1 build
.\scripts\firmware.ps1 clean
.\scripts\firmware.ps1 all -Configuration Release
```

The active target is the standard Raspberry Pi Pico 2 W and is pinned to
`PICO_BOARD=pico2_w`. The retained, deferred `-Target pico-plus2w` option selects the SDK's
`PICO_BOARD=pimoroni_pico_plus2_w_rp2350` definition for the Pimoroni Pico Plus
2 W (PIM726). Both use `PICO_PLATFORM=rp2350-arm-s`; they are separate UF2 files
built from the same source because board flash, PSRAM, and radio configuration
are compile-time SDK inputs. Use the deferred option only after the user
explicitly resumes Plus work; its continued buildability is not a current gate.

The Plus build initializes the board-defined 8 MiB PSRAM during SDK startup and
reports its detected size over USB. PicoOS v0 deliberately keeps `.capp`
packages inside the standard board's fixed XIP/SRAM profile, so the same package
and SD-card tree work on either target. Format 0.2 carries separately linked
SRAM and XIP alternatives plus bounded installation relocations; current apps
prefer SRAM unless explicitly pinned. The unified app-flash allocator uses a
512 KiB transient head followed by 64 KiB allocation units and the existing
format-0.2 relocation mechanism. Both boards expose twenty-nine logical pin
entries. Either kind of app may span adjacent units, and the portable transient
maximum is 2.75 MiB when following units are free. PSRAM is exposed only through the explicit
optional memory ABI. See `docs/PERSISTENT_APP_STORE_PLAN.md`.

## Mainboard serial-memory candidate

The active PicoCalc mainboard's serial PSRAM is separate from the deferred Plus
QMI memory. ABI 0.21 adds an optional offset-based buffered service. The Windows
simulator models 8 MiB; `--no-buffered-memory` exercises the unavailable path.
Normal firmware does not advertise the new hardware service yet.

After `dev.ps1 all -Configuration Release` and `apps.ps1 -Configuration Release`
pass, use `stage2-kit.ps1 -Feature psram` to produce the separate matched
`build/validation-psram-kit` candidate. It does not replace the older combined
kit or installed demo. Follow `docs/PSRAM_TEST.md`; all connector admission is
operator-controlled and nonpersistent. Never mix its ABI 0.21 packages with an
older image. No new toolchain/runtime dependencies are required.

## PicoCalc STM32 controller development

Current stock-derived candidate: `scripts/stm32-firmware.ps1 stock-candidate`.
The input-only first-contact artifact is preserved separately from the newer
RTC stage; consult `proofs/LONG_HAUL_2026-11-21.md` before choosing an image.
Neither is a factory backup. The offline verifier
`scripts/stm32-backup-verify.ps1` takes ReadA, ReadB, DeviceRecord and a new
ArchiveDirectory; optional Readback checks an independently read restore image.
It never accesses serial or programs hardware. Procedure/record fields are in
`docs/STM32_RECOVERY.md`. Verified loader provisioning remains outstanding.

The keyboard/PMU controller is an independent firmware target from the RP2350
PicoOS image. Check its pinned toolchain and rebuild the untouched upstream
baseline with:

```powershell
.\scripts\stm32-firmware.ps1 doctor
.\scripts\stm32-firmware.ps1 baseline
.\scripts\stm32-firmware.ps1 logic-proof
.\scripts\stm32-firmware.ps1 diagnostic-proof
```

Generated files go under `build/stm32-upstream*`. The custom protocol library
and deterministic controller model live under `controller/` and are exercised
by the ordinary host tests. No script currently writes the STM32. Flashing will
be added only with an explicit backup/restore procedure and a connected Calc.

## Device application packages

The small standalone Windows screenshot utility builds with
`scripts/screenshot-viewer.ps1 -Test`, using the existing Windows .NET Framework
4.8 compiler, WinForms, Drawing and SerialPort. Output is
`outputs/PicoOS Screenshots/` with executable, README and SHA-256 manifest.
No downloaded dependency or installation step is added. Its self-tests are
offline; actual Calc capture/cancel/save is separate acceptance.

```powershell
.\scripts\apps.ps1
```

This cross-compiles the same Hello source twice for RP2350 Arm Secure—once for
SRAM and once for managed XIP—then embeds both alternatives, the bounded XIP
relocation table, metadata, and icon, hashes the package, and validates the resulting
`build/apps-pico2w/packages/hello.capp`. The `.capp` is a real device binary; it
cannot execute in the x64 simulator, which uses the separately compiled DLL.
The app build prints package, XIP, static/heap/stack RAM, SRAM-alternative
code/data use, and relocation count for every discovered manifest. Package validation rejects layouts
exceeding the 2.75 MiB XIP slot, 192 KiB arena, or hybrid 96/96 KiB split.
Grinding Tracker's Release native alternatives use `-Os` to keep its retained
forms/map/grid within that existing SRAM code partition; no memory limit or
toolchain dependency changes. Host Release uses the normal MSVC settings.
SSH Terminal links the pinned libssh2 and Pico SDK Mbed TLS sources on both
Windows and RP2350. Its device binary exceeds the SRAM code partition;
Both app and isolated lab builds apply `cmake/Libssh2Keepalive.cmake` to a
generated build-tree copy of upstream `keepalive.c`. The source hash is checked
before the narrow nonblocking retry patch is applied; `.deps` remains pristine.
Input/output/recipe hashes are recorded in `dependencies.lock.json`. Bootstrap
installation behavior is unchanged. Do not remove the patch without passing
the short-write/would-block/rekey regression. It changes no crypto algorithms.
On this workstation, `scripts/ssh-loopback-test.ps1 -Mode Baseline|Stress|WriteStalls`
runs the existing host-only Paramiko fixture with disposable loopback credentials.
Its preinstalled Paramiko environment is optional test infrastructure, not a
firmware/runtime dependency. `PICOOS_SSH_FIXTURE_TRACE` is OFF by default; enable
it only for the disposable fixture, never real credentials.

The command
`capp-pack pack-manifest <xip.elf> - <app.toml> <output.capp>` creates its
relocatable XIP-only format 0.4 package. Calculator 0.9 also uses XIP-only format 0.4:
its expanded calculator code exceeds the hybrid SRAM code partition. It links
`m`, `c_nano`, and `gcc` from the already pinned Arm GNU 15.2.rel1 distribution
for binary64 math, with no additional download or bootstrap change. The host
build uses its standard math library. `math_library.hpp` declares the device C
math interface because this freestanding libstdc++ configuration rejects the
hosted `<cmath>` wrapper. No Python is included in the app. Repeat the Arm
stack audit in the Calculator proof after parser or Value changes.
Firmware verification enforces a 1,392 KiB resident engineering budget and a
1,408 KiB hard stop. The following 64 KiB is the allocation-table journal;
Bluetooth's two 4 KiB banks and protected headroom complete the 1.5 MiB
resident region before application XIP begins at `0x10180000`.
The 2026-11-21 expansion changes the journal and app locations. Follow
`docs/FLASH_LAYOUT_UPGRADE.md` before installing this build over an older device.

Firmware builds also emit GCC `.su` stack reports, reject project-owned frames
above 8 KiB, and run `scripts/check-firmware-stack.ps1` for tighter shell,
journal, and recursive-directory limits. FatFs is configured in the build tree
with UTF-8 filenames (`FF_LFN_UNICODE=2`, char-based API) to match PicoOS's file
ABI and SMB names; never revert it to legacy ANSI/OEM encoding. The pinned SDK
checkout stays pristine. The linker-map check requires at
least 48 KiB between static resident storage and the 320 KiB OS SRAM boundary
for libc allocations. The scheduler has its own 48 KiB heap. These checks do
not replace call-chain review or physical stack/heap high-water testing; see
`docs/RTOS_PLAN.md`. Never raise a limit just to silence a failed check.

Device app builds emit `.su` reports too. `scripts/check-app-stack.ps1` checks
both XIP and SRAM compilations against each manifest: the entry frame plus
the largest other project frame must leave at least 8 KiB for further SDK/OS
calls and scheduler context. This conservative floor is not a full call graph;
review recursion, additional nested helpers and third-party library frames.
Increase the manifest budget only after checking the complete arena budget,
or reduce live frames. OS ABI callbacks use the application's stack.

PicoOS's dependency-free `.picon` source format contains a 16-color RGB palette
and 32 rows of hexadecimal palette indexes. It maps exactly to the embedded
version 0 icon representation. PNG import remains a future convenience, not a
build requirement.

## Starting a new Codex session

Tell Codex to work in this repository. `AGENTS.md` instructs it to read the
project tracker, architecture, format specification, dependency lock, and this
guide before acting. The tracker identifies the exact next task and records what
has already been verified.

## Dependency updates

Do not update the SDK or compiler only on one machine. Change the pinned version,
commit, URL, and checksum in `dependencies.lock.json`, update the bootstrap when
needed, then perform both the host and firmware builds. Record the change and
results in `PROJECT_TRACKER.md`.

## Troubleshooting

### CMake or Ninja is not found

The helper scripts first use PATH, then use Visual Studio Installer's `vswhere`,
then check Build Tools, Community, Professional, and Enterprise installations.
They use the selected installation's bundled CMake, Ninja, and `vcvars64.bat`.

### MSVC reports duplicate `Path` and `PATH`

Some agent hosts provide both environment variables. The project intentionally
uses Ninja and imports the Visual Studio developer environment while preferring
the uppercase `PATH` emitted by `vcvars64.bat`.

### The Arm compiler or Pico SDK is missing

Run `scripts/bootstrap.ps1`, then `scripts/dev.ps1 doctor`. Do not copy a random
compiler into the repository; use the pinned dependency manifest.

### Hardware is not connected

Host tools and tests do not require hardware. Cross-compiling either UF2 also
does not require a connected compute module or PicoCalc.

## Bare Pico 2 W pre-hardware laboratory

A separate laboratory image and native Windows tester can exercise USB serial,
Wi-Fi, exact raw-TCP transfer/reconnect behavior, and one-page port-9100 printer
output with a loose standard Pico 2 W:

```powershell
.\scripts\lab-firmware.ps1
.\scripts\package-lab.ps1
```

The distributable is `outputs\PicoOS Lab Kit.zip`. The lab UF2 is not production
PicoOS and does not support the Pico Plus 2 W. Credentials are sent only over
the USB control channel, retained in Pico RAM, and omitted from results. Read
`docs/PICO2W_LAB.md` before flashing or selecting a physical printer format.

## Restricted keyboard startup recovery proof

For the connected standard PicoCalc only, the storage validation route accepts
`-KeyboardProbeFailures 1` through `5`. For example:

```powershell
.\scripts\firmware.ps1 -Configuration Release -ValidationFeatures storage -Stage2FixtureHeader build/validation-storage-kit/fixture-allowlist.hpp -KeyboardProbeFailures 3
```

This produces a separate `build/firmware-pico2w-validation-storage-keyboard-retry3`
directory. It skips the first three probe attempts, logging each failure, then
uses the normal non-consuming keyboard probe and worker startup. It does not
change the STM32 firmware. Nonzero injection is rejected outside the restricted
standard storage route. The default is zero and is explicitly passed to CMake
on every build; restore the normal storage UF2 after collecting evidence. Do not
package an injected image as ordinary firmware or as the Controls Test kit.

## Original Pico RP2040 W5500 laboratory

A separate original-RP2040 image exercises a breadboard W5500 without enabling
the production PicoOS wired capability. It uses SPI0 on GP2/GP3/GP4, GP5 chip
select, GP21 reset, and USB serial. Build the UF2 and native Windows listener:

```powershell
.\scripts\w5500-lab.ps1
.\scripts\dev.ps1 build
```

Flash `build\w5500-lab-rp2040\picoos-w5500-lab.uf2` through the Pico's
`RPI-RP2` BOOTSEL drive. The register/link test is:

```powershell
.\scripts\w5500-lab-test.ps1 -Port COM5
```

For the isolated TCP proof, set the dedicated PC Ethernet adapter to
`192.168.50.1/24`. From an Administrator terminal, the helper can configure
only `Ethernet 2` and install firewall rules restricted to the native listener,
local address `192.168.50.1`, and TCP port 19000:

```powershell
.\scripts\w5500-lab-adapter.ps1 configure
.\scripts\w5500-lab-round-trip.ps1 -Port COM5
.\scripts\w5500-lab-adapter.ps1 restore
```

`restore` removes the two lab rules and returns only `Ethernet 2` to DHCP. The
lab image and helper are not production firmware. Read `docs/W5500.md` and
`proofs/W5500_HARDWARE_2026-11-11.md` for the exact 3.3 V wiring, current proof,
and remaining PicoCalc/J703 gates.

### Everyday standard Pico 2 W image (2026-11-19)

Run `./scripts/everyday-firmware.ps1` for the current user-facing image with
saved Wi-Fi, per-network IP settings and DHCP/static W5500 TCP. This reuses the storage/remote UI
build cache with `firmware/profiles/everyday.hpp`; it does not require a full
SDK rebuild or new dependencies. Output is `outputs/PicoOS Everyday - Pico 2 W.uf2`.
See `docs/EVERYDAY_FIRMWARE.md` for route selection, configuration, retained
integrity checks and deferred capabilities. The bare firmware command remains
the separately gated bring-up build.

## Restricted shared-memory build

`scripts/stage2-kit.ps1 -Feature shared-psram` builds a separate exact-package
standard-board kit. It uses the existing pinned toolchain and dependencies.
It is not an everyday profile; read `docs/PSRAM_TEST.md` before physical use.
The host-side admission flag is a physical wiring/cold-boot assertion, not
automatic detection. No new dependency is required.

## Controller power and Bluetooth candidate checks

The separate Bluetooth lab also builds an app-defined BLE server example. Enter
`MANAGER`, then `DATAOPEN`/`DATASTART`; see `docs/MODUS_BLUETOOTH.md` for the
complete explicit USB command set. It never auto-connects a PC or echoes RX.
One resident ATT dispatcher switches validated GATT tables between mutually
exclusive owners while disconnected. ABI0.24 accepts app-defined profiles;
MODUS UUIDs are supplied by the example, not the resident implementation.
For a separate shell candidate use `scripts/firmware.ps1 -Configuration Release
-Target pico2w -Stage2FixtureHeader firmware/profiles/everyday.hpp
-ValidationFeatures storage -ScreenCapture -BluetoothData`. This leaves ordinary
builds gated and does not publish or flash the candidate. Rebuild all packages
for0.26 before candidate installation; old prepared kits remain matched sets.
The emulator accepts `--ble-fixture` and `--ble-trace` for an explicit virtual
central, with no host radio use. See the MODUS document for script syntax.
Host target `calc_bluetooth_data_transport_tests` regenerates the actual GATT
header using the pinned build Python/SDK compiler and runs the real ATT parser
with radio I/O replaced. The upstream compiler's PyCryptodome/database-hash
warning does not affect this table: it contains no Database Hash characteristic.
No new dependency or dependency version was added.

Read `docs/CONTROLLER_UPDATE.md` and `docs/SHUTDOWN_SERVICE.md` before candidate
use. The existing `-ControllerUpdate` build also contains restricted USB
`CONTROLLER_RTC`, `CONTROLLER_POWER`, `CONTROLLER_SLEEP`, and `SHUTDOWN` commands.
They are absent from ordinary firmware. Do not run power commands merely to
check software: physical recovery, RTC and board acceptance gates still apply.
Build-only controller files are in `build/stm32-power-candidate`, marked NOT
ACCEPTED. Use the combined image only for initial install and the `.pcu` only
with its matching resident updater; neither is the everyday published output.

`scripts/bluetooth-lab.ps1 build` includes `HIDPAIR` for explicit incoming host
pairing, followed by the existing confirmation/alias and saved-host selection
flow. Host tests compile the real Manager with pinned BTstack headers when the
local SDK is present; no radio or Windows keyboard injection occurs.
No dependency version changed. The ordinary engineering flash ceiling is now
1141 KiB; controller-maintenance/BLE-data candidates use1150 KiB. They retain the unchanged
1152 KiB hard boundary, journal, Bluetooth banks and application allocations.


### Build and publish signed standard-board updates

For the optional Raytac keyboard receiver, run the normal bootstrap followed by
`./scripts/keyboard-receiver.ps1 -InstallTools` on the first build. Later builds
use `./scripts/keyboard-receiver.ps1`. The accessory uses the pinned Adafruit
nRF52 board package and its own UF2. Installation and pairing are documented
in [Keyboard receiver](accessories/keyboard-receiver/README.md).

The publishing PC uses PowerShell 7, Git Credential Manager, the pinned build environment, and its Windows CNG signing key. Run scripts/build-ota.ps1 for a release candidate. See [Recovery and Update](docs/RECOVERY_AND_UPDATE.md) for provisioning, publishing Preview and promoting Stable.
