# Set up a second PicoOS development machine

**Check the keyboard controller marking before installing it.** For **STM32F103R8T6** use the [64 KiB image and recovery guide](../controller/variants/STM32F103R8T6/README.md) in this checkout. The Preview 12 first-install BIN is for CKS32F103RBT6 only. Leave the factory keyboard installed while confirming the older board's wiring and backup.

Use the private repository's `main` branch for ongoing development. The [Preview 12 developer release](https://github.com/TheProfessorNQ/PicoOS/releases/tag/handoff-preview-12) contains the matching downloads for a **ClockworkPi PicoCalc with the standard Raspberry Pi Pico 2 W**. Sign in to GitHub with the account that has access to the repository.

This source snapshot corresponds to PicoOS Preview 25, Keyboard 0.8.1 and D&D Companion 0.5.0. Install Preview 25 from F5 > System Update, then use App Repo for app updates. On the Preview 12 starter card, App Repo is named **App Store** until its first update. [Public Preview 25](https://github.com/TheProfessorNQ/PicoOS-Releases/releases/tag/os-25)

| What you want to do | Download from the private release |
| --- | --- |
| Run PicoOS apps on Windows x64 | Extract `windows-emulator-preview-12.zip` and run **Launch PicoOS.cmd**. |
| Install Preview 12 or upgrade an older protected loader | Use `first-install-pico2w.uf2` with the Pico's BOOTSEL drive. |
| Populate a fresh SD card | Extract `sd-apps.zip` to the card root. It contains all 31 packages, including App Store (now App Repo) and the Diagnostics folder. |
| Install the extended controller on CKS32F103RBT6 (128 KiB) | Download `controller-source.zip` and `initial-install.bin`. Read the [CKS installation guide](CONTROLLER-PUBLIC-INSTALL.md) before programming. |
| Install the extended controller on STM32F103R8T6 (64 KiB) | Use the [R8 first-install candidate in this repo](../controller/variants/STM32F103R8T6/README.md). Hardware acceptance pending. |
| Update an existing PU/1 controller offline | Use `controller-update.pcu` for build `53540114`. |
| Take screenshots with a Windows GUI or see the board photos | Extract `pc-tools.zip`. |

**Updating an existing Calc.** Check the installed release in F5 → System Update and the controller build in Diagnostics. A Calc on Preview 11 or earlier needs the Preview 12 BOOTSEL UF2 once to receive the loader that accepts firmware-only updates. Keep the existing SD card and app data. When replacing an app manually, replace the package at its current path to avoid duplicate app IDs. Subsequent compatible firmware updates use Settings. A controller already on `53540114` can stay installed. [Pico firmware and recovery](RECOVERY_AND_UPDATE.md) · [Controller first install, recovery and later updates](CONTROLLER-PUBLIC-INSTALL.md)

**Keyboard controller.** The initial BIN programs the board through its mainboard USB-C ROM programmer. The PCU updates the application through an installed resident PU/1 loader. The first-install guide covers the board markings, switch positions, factory backup, readback and return to normal boot. On a supported, previously upgraded controller, F5 → System Update → F3 selects Controller. Manual staging uses `/shared/controller-update.pcu` on the SD card. [Controller build instructions](CONTROLLER-SOURCE-BUILD.md)

## Build and send an app

Install [Git for Windows](https://git-scm.com/downloads/win), [PowerShell 7.4 or newer](https://github.com/PowerShell/PowerShell/releases) and Visual Studio 2022 with Desktop development with C++, the Windows SDK and CMake tools including Ninja. Start PowerShell 7. On a new machine, clone the repository and install its pinned dependencies.

```powershell
git clone https://github.com/TheProfessorNQ/PicoOS.git
cd PicoOS
.\scripts\bootstrap.ps1
.\scripts\dev.ps1 doctor
.\scripts\apps.ps1 all -Configuration Release -Slug calculator
```

For an existing clean checkout on `main`, run `git pull --ff-only`. Keep your own app edits on a topic branch. Open the repository root as the AI workspace and start with [AGENTS.md](../AGENTS.md), which points to the tracker, architecture, app rules and verification steps. The [developer setup](../DEVELOPMENT.md) covers the pinned toolchain and optional controller tools. The [app guide](APP_DEVELOPMENT.md), [ABI](APP_ABI.md), [controls](UI_CONTROLS.md) and [UX guidelines](UX_GUIDELINES.md) cover app creation, input and partial redraws.

For USB transfers, exit the app and leave the launcher visible. Use the **Pico's USB data port** and substitute its actual COM port below. Check the existing filename and folder first. For the starter card layout, the example updates Calculator at its original path.

```powershell
.\scripts\usb-files.ps1 -Port COM11 -Action List -RemotePath /apps
.\scripts\usb-files.ps1 -Port COM11 -Action Put -LocalPath build/apps-pico2w/packages/calculator.capp -RemotePath /apps/calculator.capp
.\scripts\remote-ui.ps1 -Port COM11 -Action Capabilities
.\scripts\remote-ui.ps1 -Port COM11 -Action Screenshot -OutputPath build/calc-screen.png
```

Everyday firmware supports screenshots. For AI-driven keypresses, use the explicit remote-input test image and the **Key** and **Text** commands in the [remote UI guide](REMOTE_UI_TEST.md). It includes the build options and examples. Use the Preview 12 bootstrap UF2 to return to this release after testing. For independent app distribution, follow the [App Repo developer enrollment and publishing guide](APP_STORE.md). For other USB file operations see [USB file transfer](USB_FILE_TRANSFER.md).

## Current verification

The shop Calc booted Preview 12 through the USB bootstrap with controller `53540114`. A subsequent firmware-only installation from Settings awaits a newer signed candidate. The shop App Store also showed **GITHUB TLS CHECK FAILED** during a demonstration. The catalog was readable from the PC. The cause on the Calc remains open. The supplied SD packages can be installed offline.
