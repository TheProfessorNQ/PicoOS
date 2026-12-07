# PicoOS

![PicOS wordmark](assets/branding/picos-wordmark-master.png)

**Installing on an older PicoCalc?** Check the controller marking first. The [STM32F103R8T6 image and instructions](controller/variants/STM32F103R8T6/README.md) are separate from the 128 KiB CKS image in the [developer handoff](docs/DEVELOPER_HANDOFF.md).

PicoOS is a native application shell under active development for the ClockworkPi PicoCalc
using a standard Raspberry Pi Pico 2 W. Its interaction model is inspired by calculator
shells such as Cesium: applications live on the SD card, appear in an icon-based
launcher, run as compiled native code, and return to the launcher when finished.

Pimoroni Pico Plus 2 W development is deferred. Its existing source support is
retained for later, but current builds, verification and bundles target only the
standard Pico 2 W.

The project has a reproducible toolchain, a Windows launcher/application
simulator, a real RP2350 `.capp` build pipeline, and a cross-built PicoCalc
firmware image with a package loader, launcher, application services, settings,
and recovery plumbing. The standard-board beta launches native apps from the SD
card. The app sources include both everyday applications and diagnostics.

## Getting started with a shared checkout

Clone this repository once and open the checkout as the AI workspace. Start
each session with [AGENTS.md](AGENTS.md). To bring a clean local `main`
up to date, run `git pull --ff-only`. Use a topic branch for app development
so work in progress can be reviewed and merged independently.

For the current standard-board setup, follow the [developer handoff](docs/DEVELOPER_HANDOFF.md).
It links to the private Preview 12 downloads, covers updating an existing Calc,
and gives the commands to build an app, transfer it and capture its screen.

Start with
[`PROJECT_TRACKER.md`](PROJECT_TRACKER.md) for current status, decisions, and the
next concrete task.

Application authors should then read
[`docs/APP_DEVELOPMENT.md`](docs/APP_DEVELOPMENT.md) and
[`docs/APP_ABI.md`](docs/APP_ABI.md).

For a new developer or Codex session, read [`DEVELOPMENT.md`](DEVELOPMENT.md),
[`docs/FIRMWARE_READINESS.md`](docs/FIRMWARE_READINESS.md),
[`docs/RECOVERY_AND_UPDATE.md`](docs/RECOVERY_AND_UPDATE.md), and
[`AGENTS.md`](AGENTS.md). Exact dependencies are pinned in
[`dependencies.lock.json`](dependencies.lock.json).

The planned device controls are summarized in
[`docs/SHELL_USE.md`](docs/SHELL_USE.md).
Future sensors, serial devices, waveform hardware, and other accessories share
the OS-owned boundary in
[`docs/ACCESSORY_IO.md`](docs/ACCESSORY_IO.md); infrared is its first proposed
client rather than the definition of the whole interface.
The bounded diagnostic TCP service, TCP Terminal workflow, and W5500 hardware
validation status are documented in
[`docs/TCP_TERMINAL.md`](docs/TCP_TERMINAL.md).

## Planned repository layout

```text
apps/                 First-party and example native applications
assets/               Shell-owned icons, fonts, and themes
cmake/                Shared CMake modules
docs/                 Architecture and file-format specifications
firmware/             Resident multi-board RP2350 shell firmware
scripts/              Developer setup and build helpers
sdk/                  Public application ABI and C/C++ SDK
sdcard/               Staging tree for a ready-to-copy SD card image
simulator/            Desktop shell and application-development simulator
tests/                 Host-side tests and binary fixtures
tools/capp-pack/       Host tool that creates and inspects .capp packages
```

## Guiding constraints

- Applications are compiled C or C++, not Python scripts.
- The shell owns hardware and exposes a versioned C-compatible ABI.
- A `.capp` is a self-contained application package with embedded metadata,
  icon data, and optional immutable resources that remain on the SD card.
- The SD card is the source of truth for applications and assets.
- Native code may be loaded into SRAM or installed into a managed flash/XIP
  cache without changing the application-facing API.
- The first release runs one trusted foreground application at a time.

## Host development

Visual Studio 2022 with Desktop development with C++ is sufficient for the host
tools and tests. The helper locates Visual Studio's bundled CMake automatically:

```powershell
.\scripts\dev.ps1 doctor
.\scripts\dev.ps1 all
.\scripts\dev.ps1 simulate
.\scripts\package-emulator.ps1
.\scripts\apps.ps1
.\scripts\verify.ps1
```

`dev.ps1 simulate` opens the PicoOS home screen. Its `.capp` entries launch the
matching Windows builds of the apps, so the complete browse/run/return workflow
can be tested before PicoCalc hardware arrives.
`package-emulator.ps1` produces a self-contained shareable Windows showcase at
`outputs/PicoOS Emulator.zip`; it contains no firmware or development toolchain.

The Arm cross-compiler and Pico SDK are installed repository-locally under
`.deps/` and are intentionally excluded from version control.

To install the pinned Pico SDK and Arm cross-compiler locally, then build the
active hardware target:

```powershell
.\scripts\bootstrap.ps1
.\scripts\firmware.ps1
```

The UF2 is written to `build/firmware-pico2w/picoos.uf2`. The verified bundle
names it `firmware/picoos-pico2w.uf2`; it must not be flashed to a Plus board.
Native reference apps are written to `build/apps-pico2w/packages/`.
The firmware contains drivers and diagnostics for the display,
keyboard/power MCU, FAT32 SD card, USB logging, wireless-radio initialization,
and watchdog. Follow
[`docs/HARDWARE_TEST.md`](docs/HARDWARE_TEST.md) before claiming hardware
support is complete.

Create a native app skeleton with `scripts/new-app.ps1`; app directories are
auto-discovered and packaged from strict `app.toml`. `scripts/verify.ps1`
produces the shareable `build/sd-bundle` with sorted SHA-256 checksums.
