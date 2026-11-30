# PicoOS Recovery and Update Guide

Keyboard controller updates have an independent release channel starting in PicoOS Preview 5. See [controller downloads, ROM installation and recovery](CONTROLLER_UPDATE.md). Installing a PicoOS update alone does not write the keyboard controller.

Individual apps can also be installed or updated from [App Store](APP_STORE.md), available in Preview 3.

## Signed updates for the standard Pico 2 W

The public [PicoOS-Releases repository](https://github.com/TheProfessorNQ/PicoOS-Releases/releases) distributes compiled releases. The source repository stays private. The Calc needs a working network route, a set clock for HTTPS and a writable FAT32 card. Use mainboard power for installation.

**First installation.** Back up the SD card and keep the previously working standard-board UF2. Install the release's **first-install-pico2w.uf2** once using Pico BOOTSEL. For a fresh card, extract the separately distributed [starter apps](https://github.com/TheProfessorNQ/PicoOS-Releases/releases/download/os-11/sd-apps.zip) to its root. On an existing card, retain each app's current folder and avoid duplicate copies of the same app ID. The existing `/data` tree contains app settings and documents. Leave it in place. The keyboard controller keeps its existing firmware.

**Updating from Preview 11 onward.** Open F5 → System Update. PicoOS includes the downloader and installer in flash. A writable SD card holds the verified update under `/picoos/updates/`. Use F2 to select Stable or Preview and F3 to select PicoOS or Controller. Enter checks for an update. Review the offer and press Enter to download. When verification finishes, Settings shows the downloaded release and asks **Install and restart?** Press Enter to install, or Escape to keep it for later. If you return with a package ready, Enter opens confirmation and F1 checks for another release. Keep mainboard power and the SD card connected through the restart. For releases that bundle apps, the loader verifies each package, preserves its custom folder by ID, and places new diagnostic apps in `/apps/Diagnostics`.

**Firmware-only updates (sequence 12 candidate onward).** Ordinary updates contain a signed header and the resident firmware. They do not enumerate, download, or write installed apps. Use App Store for individual app updates. A release that changes the app interface can explicitly include coordinated apps. The protected recovery loader shipped through Preview 11 requires an app archive and cannot install a firmware-only image. Install the new standard-board first-install UF2 once via Pico BOOTSEL to update that loader. Keep the existing SD card. The new firmware reads `firmware/preview.info` or `firmware/stable.info`. Older devices continue to read their original channel pointers.

**Getting to Preview 11 from builds 7–9.** Open System Updater from the launcher, select Preview with F2 and PicoOS as the target. Press Enter to check, verify it offers release 11, then Enter to download. When it reports Ready, Escape returns to the launcher. Open F5 → Update Status, press Enter to review the staged OS, then Enter to install. You can go directly from build 7 to 11. On build 10 use F5 → System Update, select Preview, check, download and confirm. If an earlier installation is missing its downloader, the Preview 10 GitHub release retains the legacy app for that one upgrade. On builds 7 and 8 the old Settings F1 shortcut opens Diagnostics. STATUS INCOMPAT on that page refers to the SD bundle metadata.

**Preview 6.** The network update adds a one-block verified resource cache to PicoOS. The faster cold-boot checks and coordinated app-install checks run in the protected recovery loader. Existing installations can keep using their original loader, or install Preview 6's `first-install-pico2w.uf2` once via Pico BOOTSEL to receive all three improvements. The change is for the RP2350 only; no controller installation or case opening is involved.

**Interrupted installation.** Restore power with the same card and signed `/picoos/armed.pup` present. The bootstrap can resume unfinished sectors and app replacements. If the package was removed or the card is unreadable after flashing began, the Pico can enter ROM BOOTSEL. Restore the package at that path on a readable card and cold-start it, or use the known-good first-install UF2 and its matching SD apps. A completed network update cannot replace the bootstrap or its public key. Keep a USB rescue image available.

**Preview 2 hardware acceptance.** On the development Calc use the local sequence-1 seed in `build/ota-hardware-seed/first-install-pico2w.uf2` and the matching System Updater app. It contains the same protected recovery loader as preview 2. Check the Preview channel, download release 2 and confirm installation. In a supervised interruption test, restore power with the same SD card; verify that Update Status shows installed release 2, open an existing app in its original folder and confirm its data. Record this once before promoting Stable.

**Publishing.** Use PowerShell 7 on the signing PC and run `./scripts/build-ota.ps1 -Sequence N -Destination build/release-N` from the source checkout. Choose a fresh, strictly increasing integer and unused output directory. This builds the standard firmware, signs it and runs the FAT/flash recovery test. Pass `-IncludeApps` only for an intentional coordinated release. That switch also produces a separate SD starter ZIP. Publish a preview with `./scripts/publish-ota.ps1 -PackageDirectory build/release-N`. Re-run with `-Promote` after hardware acceptance to update Stable. Use the original signed artifacts on a retry. Git Credential Manager supplies publisher authentication. The non-exportable Windows CNG key is named **PicoOS release signing P256 v1**. A replacement signing identity needs a trusted USB bootstrap on existing devices.

The release format signs the board/layout, increasing sequence, OS size and SHA-256, and app archive size and SHA-256 with ECDSA P-256. Public channel metadata is the signed 152-byte header. The bootstrap authenticates the package again from SD before setting its flash intent record. The OS area, two alternating signed receipts and one intent sector are its only writable flash ranges. Ordinary package validation still applies when an app launches.

## Recovery principles

The compute module's resident firmware and SD-card applications are separate. A
broken application cannot write the resident firmware or allocation metadata
through supported APIs. Managed flash extents are disposable: `.capp` files on
SD are the source of truth, and PicoOS invalidates a corrupt allocation-table
entry before cached code can run.

PicoOS records Arm faults and application-attributed watchdog timeouts in
watchdog scratch registers. On the next boot, any such record enters safe mode.
Safe mode displays the launcher and diagnostics but refuses cached execution.
The record is consumed once and printed over USB diagnostics.

## Ordinary update

### USB file transfer

The resident PFT1 service and PowerShell host tool now list/download SD files
and upload validated app packages or Shared files through the Pico USB port.
See [USB_FILE_TRANSFER.md](USB_FILE_TRANSFER.md) for commands, path restrictions,
interrupted-transfer recovery and current hardware evidence. PicoOS owns FAT
throughout; the SD card is not exposed as a concurrently mounted Windows disk.
Uploading a package does not launch it or bypass validation gates.

1. Run `scripts/verify.ps1` on the development computer.
2. Verify `build/sd-bundle/SHA256SUMS` before copying or flashing.
3. Copy the contents of `build/sd-bundle/sdcard/` to the root of a FAT32 SD card.
   Existing `/data/<application-id>/` directories are user data; do not replace
   or delete them during an app update.
   The generated `/picoos/release.info` lets Settings → Update Status compare
   the SD bundle with the running firmware and reject future ABI/package-format
   requirements it does not understand.
4. To update resident PicoOS, put the compute module in its documented BOOTSEL
   mode and copy the matching UF2 to the exposed `RP2350` drive:
   - standard Raspberry Pi Pico 2 W: `firmware/picoos-pico2w.uf2`;
   - Pimoroni Pico Plus 2 W: `firmware/picoos-pico-plus2w.uf2`.
   Never interchange the board-specific images.
5. Boot once with USB diagnostics attached. Confirm storage, settings, cache,
   and safe-mode lines before attempting an application.

An app update must retain its 16-byte application ID to keep its data. A fork or
different app must use a new ID. PicoOS package ABI ranges are inclusive; do not
downgrade firmware below an installed package's minimum ABI.

The status screen never installs firmware and does not make an unverified UF2
safe. `Available` means only that the SD metadata names a newer semantic version
whose ABI/package format is understood. `Incompatible` means the metadata asks
for a newer ABI or package-format minor/major and the update procedure should
stop until the matching release instructions are available.

## If an app package is rejected

- The launcher keeps the file visible with a red warning icon and a rejection
  details page, but disables launch.
- Copy the package back to the computer and run
  `capp-pack inspect <file.capp>` and `capp-pack validate <file.capp>`.
- Rebuild from its strict `app.toml`; do not edit `.capp` bytes manually.
- Replacing or moving the package does not affect identity-owned `/data`.

## If PicoOS starts in safe mode

1. Connect USB and save the `boot_fault`, `pc`, `status`, `cache`, and
   application-fingerprint diagnostic line.
2. Press F1 to view device diagnostics. Do not repeatedly attempt the same app.
3. Remove or replace the suspected `.capp` on another computer.
4. Reboot. The one-shot fault record is consumed, but a repeated fault will
   create a new record and return to safe mode.
5. Preserve the SD card and UF2 version when reporting a reproducible crash.

## If the SD card or settings are damaged

- PicoOS treats a missing/unmountable card as non-launchable and retains its
  diagnostic screen.
- Settings use synchronized new/old files plus CRC. Interrupted replacement is
  recovered on next access. Invalid settings are rejected rather than guessed.
- Before reformatting, copy the entire `/data` directory if the card is readable.
- Format FAT32, restore `/apps`, and restore only known-good `/data` backups.

## Resident-firmware rescue

The final physical procedure must be confirmed against the user's PicoCalc and
official ClockworkPi disassembly instructions. The intended recoverable route is
the compute module's BOOTSEL mass-storage ROM, which does not depend on PicoOS flash
being bootable. Never flash a UF2 built for a different Pico board or execution
architecture. Keep the last verified board-matched UF2 and its checksum as the rescue
image.

## Release evidence to retain

- `bundle.json` and `SHA256SUMS`;
- the SD-visible `picoos/release.info` compatibility record;
- exact `dependencies.lock.json` and Git revision;
- both board-specific PicoOS UF2 files and every shipped `.capp`;
- Release `scripts/verify.ps1` output;
- physical checklist results from `docs/HARDWARE_TEST.md` once available.
