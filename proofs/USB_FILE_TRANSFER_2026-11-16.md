# USB SD transfer: 2026-11-16

Target: standard Raspberry Pi Pico 2 W fitted in PicoCalc, factory keyboard
firmware, original SanDisk 32 GB FAT32 card. Batteries out; mainboard USB-C
power and Pico USB data both connected. COM11. No partition changes.

User requested implementing/flashing this now to avoid further card swapping
and allow work while away. No new app ABI or dependency. Plus remains deferred.

## Build and host evidence

Printing validation UF2 deployed SHA-256:
`F1E70B05F0DBEFE38FA691F9598249C4F9F701D99B960B1B7394F6162AACCD4D`.
BIN 1,027,392 bytes, +11,672 over previous printing image; measured resident
libc headroom 51,496 bytes, down 5,704. Shell frame 1,640 bytes, gates pass.
The same change includes printer model-first display labels.

106 host tests pass. Protocol tests cover sequence/session errors, path
restrictions, malformed frames, checksums, offsets, empty files, timeout and
cancellation. Actual UsbFileStore adapter compiled against fake FAT tests all
14 durable commit mutations as simulated interruption points; recovery retains
the complete old or new file, cleans staging/journal and is idempotent. Tests
also cover corrupted staging/copy, invalid package, corrupt journal, sync errors
and full-card short writes. These simulate API-level interruption, not arbitrary
torn FAT sectors or hardware power loss. No deliberate power cut on user's card.

Logs: `build/usb-files-host.log`, `build/usb-files-printing-build.log`.

## Physical results

- Directory listing works at /apps and /apps/PicoOS/Diagnostics.
- Create /shared/usb-transfer-test succeeds.
- 65,537-byte deterministic file uploads, downloads and SHA-256 matches:
  `d96db8728920b0bbbf53048193bce0238a30a7d7d01b16ecd1c1c892d972bedb`.
- File/hash survives controlled restart. Replacing it with an empty file and
  downloading that empty file succeeds; original 65,537-byte test data then
  restored successfully. Test fixture remains only in /shared/usb-transfer-test.
- Wrong checksum, explicit cancel, disconnected partial upload plus reconnect
  after 22 seconds all preserve that exact prior file. Protected Wi-Fi config
  and traversal requests are denied. `build/usb-transfer-device-check.log`.
- Loader Check (1,320 bytes) and Resource Check (3,365 bytes including packaged
  resource) downloaded/backed up and reuploaded to their original paths with
  identical hashes. Real package validation succeeds; no app execution implied.
- A 65,537-byte invalid .capp is rejected as VALIDATION_OR_IO and never appears
  in /apps. Subsequent session recovers its unused stage.
- Printer catalog downloads with checksum verification after firmware restart:
  two profiles, HP ENVY 5530 series at 192.168.2.29 and Brother MFC-L3720CDW
  series at 192.168.2.54. Default index 1 (Brother), matching user's selection.
  Catalog hash `63eadc18622bfd86675861412417fbf75e0c11782df2de3c2cea91e028c773cc`.
- Controlled USB reboot after transfers: display, keyboard, radio, storage,
  usb_files all ready; boot_fault=0, safe_mode=no. The reported watchdog_reboot
  accompanies the requested software/BOOTSEL restart, not a spontaneous fault.
  `build/usb-files-post-tests-COM11.log`.
- Before restart the shell's stack low-water free was 3,968 bytes after actual
  transfers, heap free/minimum 27,232, keyboard stack free 2,744. No reset during
  transfer. This measurement does not cover concurrent app/network workloads;
  transfer ownership excludes a foreground app and busy network worker.

The USB client is scripts/usb-files.ps1; user guide docs/USB_FILE_TRANSFER.md.
No general remote-control/launch feature, no printer job, no STM32 flash, and
no claim that remaining firmware acceptance gates are complete. Physical Escape
cancel, full-card media behavior and power-loss sector failure remain untested
on hardware. Printer label appearance needs user visual confirmation.

Later unattended work on the same day closes the 4 MiB checksum roundtrip and
controlled incomplete-upload reset checks, including rejected oversized PUT and
wrong-hash REMOVE preserving the original. Large-file testing found/fixed repeated
FAT traversal and completion-versus-idle timeout problems. Final image
0210BD6F...E59A8068, clean close on 4 MiB upload, no data corruption. See
UNATTENDED_HARDWARE_2026-11-16.md for exact images, timings, logs and limitations.
