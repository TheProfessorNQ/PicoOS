# PicoOS Recovery and Update Guide

Status: host-tested procedure draft. Steps involving the PicoCalc remain
unverified until the user's hardware arrives.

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
