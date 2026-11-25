# Resident Wi-Fi profiles — 2026-11-19

Scope: standard Pico 2 W in PicoCalc, factory keyboard, restricted storage
remote-test firmware. Eight saved networks, resident Settings editor, preferred
startup profile, asynchronous fallback, explicit connect, enable/disable and
confirmed individual deletion. Add scans nearby networks; Hidden/name retains
manual entry. No app ABI change, enterprise login or new dependency. Other
feature gates remain unchanged.

## Final scan-enabled update

User accepted the initial masked-editor test as flicker-free, then requested
nearby-network selection as the normal setup path. Add now scans asynchronously
and shows up to16 unique SSIDs sorted by strongest signal, with dBm and OPEN/LOCK.
Duplicates collapse; overflow is indicated; hidden/invalid names are excluded.
Selection pre-fills SSID, reuses a matching saved profile, focuses the password
and offers Save + connect as one durable published request. Manual entry remains
available through Hidden/name. No budget or service gate increased.

Seven affected host suites pass after this extension: Settings view, atomic
file, actual NetworkTime, Wi-Fi transports, controls, config and Wi-Fi profiles.
Tests cover strongest16/deduplication, scan completion partial updates, password
focus/save-connect, queue ownership, timeout, start failure and safe retry rules.
The original complete140-test run below also passed before this extension.

Actual Calc scan found4 networks. Selecting the existing work SSID retained its
masked password, saved/connected successfully and left exactly one saved profile.
A second scan was exited immediately; launcher remained responsive, later Wi-Fi
status stayed connected, and no reset/fault occurred. Original grid preference
was restored after a remote navigation step briefly toggled it. Hardware scan
uses OS-owned callback storage; closing the UI cannot free it. Resource telemetry:
shell stack low-water8432, RTOS heap free/min24016, maintenance stack low-water2300.
Fresh full-flash comparison still preserves the application area hash below.

| Current build | Resident BIN bytes | Static libc headroom | UF2 SHA256 |
|---|---:|---:|---|
| Installed remote storage | 1110412 | 49260 | 38F321E8C57B79B4D57B73F35FFCA8FD0F5E858D16D9A203275BB38214DC23A6 |
| Nonremote storage | 1107132 | 50852 | 4859DC1F3E72F825A2B31EFFFFE72438C1C13D20B021A74C8D0EC18EF3771EE8 |
| Ordinary gated firmware | 1075812 | 50920 | B6AAA020D90DE9D35EC2E175370EA8A4DCC035FCAA79A61D2584982152B268E6 |

Final emulator ZIP: `0A81AC2EE4AA13D3FC91828E05D81A58357BE59C263C7299474C5F5D92BAD342`.
Final storage ZIP aliases: `2D5418A691B569CA14E6BB7628E70C6CC0EC5828FF210AB2F78EF716CCCBAEA8`
(41 verified manifest entries /17 packages). Final ordinary first-boot ZIP:
`1606F0754971768F4E531F0DF05F1F9A87CC650E919EE1E69E7F7A86BEEFF27F`.
Emulator archive verification covers53 files and excludes firmware/saved
credentials. Matching loose UF2s and documentation are published under outputs.
Emulator uses Windows networking and manual profile editing; it does not claim
to scan or join networks. Logs/screenshots: `scan-*` in the evidence directory.
Images, sizes and archive hashes in the initial section below are superseded.

## Initial multi-profile implementation verification

- Host Release build and all 140 registered tests passed. New profile tests
  cover duplicate/full/invalid inputs, all-eight serialization, every-byte
  corruption, truncation, reserved bytes with recomputed digest, password masking,
  unchanged-password saving, cancel, editing-only Backspace and partial redraw.
  The all-eight roundtrip assertion was subsequently rerun successfully.
- Actual NetworkTime implementation with mocked SDK/storage passed migration,
  multiple profiles, single-mailbox busy rejection, save while connected without
  disconnect, explicit selection, fallback, failed-save preservation, preference,
  disable/enable, authoritative empty-store restart, first setup without reboot,
  and corrupt-store fail-closed/no silent overwrite.
- Standard remote storage, nonremote storage and ordinary firmware pass linked
  SRAM flash-safety, stack and resident-size gates. The new human-paced Wi-Fi
  UI uses `-Os`; no budget was raised. Relevant stack frames: legacy config
  load 2128 B, startup 976 B, save 888 B, maintenance poll/apply 40 B each.
- Full 4 MiB backups/readbacks on both deployments preserve every byte from
  flash offset 0x120000 onward, including Calculator's pin. App-area SHA256:
  `106C6A98888EFA4B0DDB9F404659BD7A21E83E789A09FD1D2B569FCB131EEA8C`.
  Startup display/keyboard/radio/SD ready, boot_fault=0, safe_mode=no.
- Actual LCD captures verify the new page, old work-network import/connection,
  adding a disposable second protected network without disconnecting work,
  both profiles/password-mask length retained across firmware restart, editing
  and saving the existing test profile without changing its password, and
  explicit Connect to that unavailable SSID followed by automatic work-network
  fallback. Forget confirmation cancellation and confirmed removal preserved
  only the work profile. Wi-Fi off displayed correctly; re-enable reconnects.
- Wi-Fi setup suppresses bring-up USB keycode traces. The isolated credential
  UI log contains resource telemetry, not typed keycodes. Only dummy credentials
  were used during pre-suppression testing. Display masking occurs before
  screenshot/display callbacks. No real credential values enter these proofs.
- Observed shell stack low-water free 8472 B, FreeRTOS heap free/min 24024 B,
  maintenance stack low-water free 2388 B after fallback. These are observations,
  not a broad Wi-Fi/SMB/Bluetooth concurrency acceptance claim.

| Build | Resident BIN bytes | Static libc headroom | UF2 SHA256 |
|---|---:|---:|---|
| Installed remote storage | 1099708 | 49272 | 4148BE64AE98AA0DF263593A653A2FC9C237F184371459C6F50E54E6AAB4D2B8 |
| Nonremote storage | 1096428 | 50864 | 8CB655BB132BDB07E506D9CF4686264D9EB6EB25D7DF0665AB87D9F0E4AB5635 |
| Ordinary gated firmware | 1065108 | 50932 | D35E3BEA94571155E815EBBE443EB9FCE7C699E1FB4813288F51C619EE220C05 |

Remote resident growth from the preceding launcher-layout build: 23892 bytes;
static libc margin decreases by 100 bytes. Existing 1088 KiB engineering / 1152
KiB hard flash limits and 48 KiB minimum libc headroom remain enforced.

Evidence: `build/wifi-profiles-20261119/`, including build logs, two flash
readbacks, UI logs and controller-memory captures. Windows emulator packages
the shared editor with a separate host-side atomic store; networking still uses
Windows. Emulator ZIP SHA256:
`BBDFBAD778C5D42DCAD5DB2029A93E65DAC2EEB0002540C887B1B94C8BB5F026`.

Published storage aliases verify 41 manifest entries / 17 packages; ZIP SHA256
`23CE0A2819EA359CCDB15BBCF71DA28B0D6B6AEEE709EFC695F5D2A6B48A30FA`.
Ordinary first-boot archive SHA256
`FC4281C17C000CA8903D1AEA66C6A464DA918A09B8B7FF3C987EB3E7740F1EB1`.
Corresponding loose UF2s and remote-tool folder are updated; older feature
routes remain historical artifacts. No card credentials are packaged. Calc
left at the launcher, original Wi-Fi enabled/connected, test profile removed,
no app open and no serial client retained. Human UI question issued only after
all firmware changes and remote key tests finished.

## Remaining acceptance

User accepted masked editor flicker/input feel and replied "Very clean UI. Nice."
to the physical scan/selection/password-focus check on 2026-11-19. That visual
checkpoint is accepted. Successful joins at a second physical network remain pending. The separate
intermittent TCP M0 delay remains unresolved. This
does not change wider firmware readiness, enable accessories/Bluetooth/printing,
or validate the deferred Plus board.
