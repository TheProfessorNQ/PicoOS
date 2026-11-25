# Restricted PicoCalc feature tests

These are intentionally restricted test-build instructions, not the current
everyday feature status. Everyday native/storage/W5500/print/SMB admission is
enabled; see [current readiness](FIRMWARE_READINESS.md) and
[everyday profile](EVERYDAY_FIRMWARE.md). Preserve completed evidence below;
do not repeat accepted pin/defrag/edge checks for unrelated work.

These are test candidates for the **standard Pico 2 W**, using factory keyboard
firmware. They are not evidence that a feature passed hardware testing. First
complete Stage 1, Stage 2 and recovery in `HARDWARE_TEST.md`. Keep the Stage 1
UF2 and a tested BOOTSEL route available throughout.

## Prepared build modes

Run from PowerShell after `scripts/verify.ps1` has built current packages:

```powershell
.\scripts\stage2-kit.ps1 -Feature storage
.\scripts\stage2-kit.ps1 -Feature printing
.\scripts\stage2-kit.ps1 -Feature file-exchange
.\scripts\stage2-kit.ps1 -Feature combined
.\scripts\package-bringup.ps1 -IncludeFeatures
```

Each creates `build/validation-<mode>-kit/`, with its own standard-board UF2,
exact package allowlist, instructions and SHA-256 manifest. Builds live in
separate directories and cannot change the ordinary firmware's activation
defaults. Ordinary builds still expose none of these gated features.
The file-exchange route admits the named USB FILES, RESOURCES, LOADER, CLOCK,
WIFI_RECOVER, SHARED and SMB diagnostics. It does not admit physical printing,
printer capture/transport tests or PSRAM activation. Test-only screenshots and
key taps are available through a separate `-RemoteUiTest` build; see
`REMOTE_UI_TEST.md`. Existing memory budgets and exact package seals still apply.
The final packaging command also requires existing Stage 1, Stage 2 and recovery
builds. It verifies archive contents/checksums and writes the four additional
`outputs/PicoOS Feature Test - <mode>.zip` files alongside the core test ZIPs.

| Mode | Enabled for testing | Still locked |
|---|---|---|
| storage | Pin/unpin/refresh/defrag UI | Printing, SMB, Bluetooth, accessories |
| printing | Wi-Fi printer discovery and app print jobs | Pin mutations, SMB, Bluetooth, accessories |
| file-exchange | SD Shared and SMB import/export; saved-share Test | Pin mutations, printing, Bluetooth, accessories |
| combined | Printing plus file exchange for coexistence | Pin mutations, Bluetooth, accessories |

Every kit includes exact Display + Input, Loader Check, Controls Demo,
Resource Check and Files packages. Printing adds PDF Maker; file exchange adds
Network Files (`network-export.capp`). Combined includes both. No unrestricted
app launcher is enabled. Each launch still checks the complete package seal,
SD path and permitted SRAM/XIP placement. These are not general app-test kits.

Storage and combined kits now also permit the exact bundled **Calculator 0.9**
at `/apps/PicoOS/calculator.capp` for ordinary-app hardware acceptance. It is
relocatable XIP-only; the combined kit permits its transient-cache execution,
and the storage kit additionally permits pinned execution. This does not unlock
other apps or bypass package validation. Test arithmetic, editing, return and
cached relaunch before larger forms/graphing and persistent-pin checks.

The storage kit also admits the exact bundled **Notepad** at
`/apps/PicoOS/notepad.capp` for multiline controls and local-file acceptance,
in SRAM or a managed pin. Export remains disabled in this kit. Preserve existing
notes and use a separate test filename. Verify wrapping, caret/scroll redraw,
symbol-picker restoration, local save/reload and safe cancellation before marking
these checks complete. Other app packages remain restricted.

The storage kit also admits the exact current Thermal Adjust, Gage Worksheet,
and Grind Tracker packages for controls/local-data acceptance, in SRAM and XIP
placements. Keep their existing app-private data; the kit supplies no replacement
data files. Universal Remote remains outside this admission. Network export is
not enabled by the storage route; use the file-exchange route for transport tests.

### Changed-package pin refresh (storage kit only)

The disposable **Pin Update Check** uses one identity and the single SD path
`/apps/PicoOS/Diagnostics/pin-update-check.capp`. Version 0.1.0 is bundled in
`sdcard/`; version 0.2.0 is in `optional/pin-update/`, outside the staged SD tree.
Both exact seals permit transient and pinned XIP execution. These are small
return-only fixtures, not normal apps; no visible page is expected on launch.
Their executable instructions and pointed-to revision differ, and the newer
image grows from 256 to 65792 bytes (one to two allocation units).

1. Pin the base version into an empty logical slot, then launch it. Require a
   successful PINNED-XIP return in USB logs.
2. Exit all apps. Replace that one SD package with the optional updated version
   through verified USB transfer, preserving the existing pin and all other apps.
   Never copy the second version alongside the first: their IDs intentionally match.
3. Launch the new version before refreshing its pin. Require successful XIP
   execution of the new package; it must not execute the stale PINNED-XIP copy.
4. Explicitly pin it into its existing logical slot. Require PIN INSTALLED and
   a two-unit allocation, followed by successful PINNED-XIP execution. Repeating
   pinning should report ALREADY CURRENT. Existing neighboring pins must survive.
5. Remove this disposable pin/package after recording results; preserve user
   apps and data. Interruption tests are separate and are not part of this sequence.

### Last physical flash unit (storage kit only, standard board)

`optional/flash-edge/` contains two disposable, distinct-ID packages, admitted
only as PINNED-XIP at `/apps/PicoOS/Diagnostics/flash-filler.capp` and
`flash-edge.capp`. Filler spans31 allocation units; Edge spans exactly one.
Both execute a return-only check in their final16 bytes, loading marker77
through a relocated pointer to their final word. Edge therefore exercises
instruction fetch on the final physical page and reads address0x103ffffc.

Prerequisites: verified flash backup, exact current package seals, all apps closed,
only the four-unit Calculator pinned in logical Slot2 at units1-4, all other
pins empty. Inspect actual allocation before proceeding; never infer addresses
from logical slot numbers. Keep power connected throughout; no interruption
test is included in this procedure.

1. Upload both optional packages with checksum verification. Pin Flash Space
   Filler in empty Slot28, allowing up to three minutes. Require PIN INSTALLED,
   no reset, and a31-unit extent at0x10200000 (units5-35).
2. Pin Flash Edge Check in empty Slot29. Require one unit at0x103f0000, entry
   offset65520. Launch Edge; require PINNED-XIP and successful return. Capture
   the installed address and verify the flash record/payload independently.
3. With all36 pin units occupied, attempt to pin Resource Check in empty Slot1.
   Require NEEDS CONTIGUOUS FLASH SPACE and no changes to existing allocations.
   Check Edge and Calculator still execute normally. The transient head remains
   separate; this is a full persistent-area test, not a full SD-card test.
4. Remove only the disposable Slot29/Slot28 pins, back up/hash-match both SD
   packages before USB removal, and preserve Calculator Slot2 and user files.

Host coverage uses these exact fixtures through Loader/FAT/NOR: validates physical
addresses, final-word relocation, verified pinned prepare, no-space without any
flash mutation, and cleanup preserving the four-unit neighbour. Physical results
must be recorded separately; a generated kit is not acceptance.

PDF Maker is a demonstration/diagnostic app, not a required PDF/printing service.
Its chosen location is now `/apps/PicoOS/Diagnostics/pdf-maker.capp` (2026-11-19).
New printing/combined kits admit that path; older preserved images may still
require the old `/apps/PicoOS/pdf-maker.capp` path. Use matching test firmware.
Keep only one copy: duplicate IDs block both. Back up and verify the destination
before removing the old copy; do not remove its private data. USB's hash-checked Remove command
can perform this without a card swap. See `USB_FILE_TRANSFER.md` for explicit
named unattended tests in printing/combined validation firmware.

Everyday apps may use the main screen instead of folders; see
`LAUNCHER_LAYOUT.md`. The current storage image permits their exact packages
at both supplied folder and root locations, with one installed copy per app.

## Setup and evidence

1. Use a disposable FAT32 test card, preserve personal data, and merge the kit's
   `sdcard/` into the Stage 1 card. Remove an existing copy of the same app at
   another path rather than keeping duplicate IDs. Use only the exact kit copies.
2. For network modes, create `/picoos/wifi.cfg` locally from the example. The
   kit contains no credentials. Configure a disposable share through Settings.
3. Flash only the standard-board UF2, using the removable Pico's USB connection.
   Leave the STM32 firmware and DIP switches unchanged.
4. Capture USB output with `scripts/capture-serial.ps1` on the observed port.
   Require `native_launch=feature-<mode>-validation-only` and the expected
   `validation_features storage=... printing=... file_exchange=...` line.
5. Record kit SHA-256, board revision, SD card, firmware hash, observations and
   resource reports. Capture idle and active stack/heap low-water values. A
   build or a displayed menu is not a pass for the underlying operation.

## Test order

- In each kit, verify Controls Demo's direct text entry, editing-only Backspace,
  sticky modifiers, Escape and F10. Exercise Resource Check and Files, including
  returning to the shell repeatedly. Compare input latency while work is active.
- **Storage:** on the disposable card, pin, launch, refresh and unpin the exact
  fixtures; exercise a confirmed defrag and reboot. Validate multi-unit/edge
  allocation and deliberate power-interruption separately under supervision,
  using the detailed persistent-store matrix. The small fixtures alone do not
  prove every geometry or interrupted-write case. Do not interrupt arbitrary
  writes or use this kit against irreplaceable data.
- **Printing:** Settings → Printers → Scan, inspect the detected capabilities,
  save/select a default, reboot and confirm it remains. PDF Maker first writes
  a local PDF; inspect it on the PC, then explicitly submit a test print. Follow
  `PRINTING.md` for offline printer, cancellation, interrupted transfer, retry,
  profile persistence, spool cleanup, larger jobs and memory acceptance. No
  print is submitted merely by flashing or booting this image.
- **File exchange:** test local `/shared` first, then a disposable SMB root via
  Settings and Network Files. Run the complete `NETWORK_EXPORT.md` physical
  matrix: imports/exports, conflicts, multiple profiles, authentication failure,
  cancellation, disconnect/reconnect, incomplete-file cleanup and exact bytes.
  The conformance app supplies a small fixture; larger and unusual-name test
  sources must be staged as specified in that matrix.
- **Combined:** only after the separate modes pass, alternate printer scans and
  file browsing/transfers, cancel operations, launch/exit the fixtures and
  record resource low-water and responsiveness. The shared worker must recover
  from failures without leaking files, jobs or connections.

Restore Stage 1 through BOOTSEL after testing. Save a pass/fail result for every
row; leave production gates locked for any incomplete or failed matrix. These
modes do not implement or validate the custom STM32 firmware, Bluetooth profile
services, physical IR/W5500/I2C/SPI accessories or future serial hardware.
