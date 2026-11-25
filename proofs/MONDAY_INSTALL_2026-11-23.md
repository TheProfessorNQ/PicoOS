# Monday installation — 2026-11-23

Standard Pico 2 W serial D386A372154FB6FE, RP2350 A2, 4 MiB flash.
User confirmed batteries out, both USB connections, launcher available.

- GPIO candidate set independently verified: 45 checksummed files,27 ABI0.27
  apps, full clean flash and matching controller payload.
- Installed `PicoOS - CLEAN INSTALL - Pico 2 W.uf2` from the GPIO candidate
  with picotool load -v -x -f and explicit serial selection. All4MiB written
  and verified successfully; Pico rebooted into the application.
- `build/monday-install-boot.log`: display, keyboard, radio and storage ready;
  stock-fifo input, boot_fault0, safe_mode=no. General preferences rejected
  intentionally (version change); header inactive pending save/restart.
- USB upload verified BOOTP, Calculator and Character Map. User chose SD reader
  for the remaining set. Interrupted upload safely; a fresh PFT OPEN/LIST/CLOSE
  succeeded before instructing power disconnect/card removal.
- Verified G: contained the Calc layout. Renamed only apps to
  apps-before-20261123; copied complete candidate apps and compared all27 hashes.
  data/shared/picoos left intact. No card format or recursive delete.
- User reinserted card, cold powered mainboard then Pico and reported ready
  after launcher/arrows request. `build/monday-install-after.png` confirms
  launcher with valid personal app icons and Diagnostics folder.
- No controller image has been read, erased or programmed. No PCU staged.

## Programmer provisioning

Direct downloads returned HTML and were not executed. Browser download from
the official SourceForge release succeeded. Archive SHA-256, matching the
published page:8402E0202B096119A1F7D1F53D3D6058982DA553FDFD8412B89E5A9572D7F6BF.
Windows executable:0CC4686635AA7E83F9EB556FD71C693427578147E8E04D9E7A9212E5DC7DC210.
Extracted in .deps/stm32flash-0.7; help invocation works (no port opened).
Pinned as optional manual maintenance tool; bootstrap unchanged.

## Remaining

Exact mainboard/controller/switch evidence; factory double-read and restoration
under STM32_RECOVERY.md; combined controller install and grouped acceptance.
Save current general settings/header mode after the intentional reset. Existing
controller/Bluetooth/GPIO physical gates are unchanged by this OS installation.

Controller first contact: COM12 CH340, ID0x0410/ROM0x22. Electronic flash-size register reports128KiB rather than the expected64KiB. Stopped read-only; exact chip marking required before selecting backup extent or programming. No controller flash read/write yet. See outputs/stm32-recovery/2026-11-23/observations.md.

## Verified complete factory backup
- Two separate stm32flash invocations completed reads of0x08000000..0x0801FFFF.
- Both131072-byte files SHA256:
  D4B97A917A055A5B429D4FA0D9F99854F0786B2107B5F8BA5695DF44208CEC2A.
- Initial stack0x20005000, Thumb reset0x08007F59. Upper64KiB entirely0xFF.
- First40604 bytes exactly equal pinned ClockworkPi Bin/PicoCalc_BIOS_v1.7.bin.
- Offline verifier explicitly supports reviewed STM32F103R8T6/64KiB and
  CKS32F103RBT6/128KiB records. Focused synthetic tests pass: both sizes,
  mismatch in upper half, truncated CKS file, unknown/mismatched model,
  reset outside flash, same-file and overwrite refusal.
- Verified archive: verified-factory-128k (two BINs, device record, manifest).
- No controller erase/write, protection change or execution command performed.
- Resident updater F103Flash rejects128KiB, including reads needed by bootable().
  Existing combined candidate would not enter keyboard application; keep blocked.
- CKS datasheet establishes1KiB page erase and16-bit programming, but detailed
  CKS flash-register/algorithm review remains pending. Do not substitute CHIPSEA
  CS32 documentation simply because the part names resemble one another.
- Factory restoration/readback/stock boot still pending. Screen disconnected;
  reconnect only with power removed. No need to disassemble/reassemble per feature.

## Factory restoration completed; stock boot pending
- Original recovery ZIP verified on F: before any write.
- Initial write invocation was rejected locally because -e and -S cannot be
  combined; its log contains only the options error, no device write.
- Reviewed bundled stm32flash manual, then used -c -b57600 -w factory-read-a.bin
  -v -n0 -s0 -e128 COM12. All128KiB wrote and verified successfully.
- Independently read full128KiB to factory-restore-readback.bin. Hash matches
  both original images. verified-restoration-128k/manifest.json records the
  matching readback and leaves physical_stock_regression_verified=false.
- No protection changes, reset/go commands or custom image installation.
- User asked to disconnect USB, reconnect screen, restore DIP1 OFF (DIP2 OFF),
  boot via mainboard USB-C, check launcher/arrows/F5, then reconnect Pico USB.
  Awaiting response; no further serial operation is running.
- CKS resident correction/build/tests complete; see proofs/CKS_CONTROLLER_2026-11-23.md.
