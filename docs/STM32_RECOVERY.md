# STM32 Factory Recovery and First-Contact Record

Current2026-11-23 (supersedes chronological entries below): corrected resident
65489D07... remains installed; ordinary input, full self-update/readback and
deliberately interrupted update recovery have passed. Controller5354010F now
installed/readback-verified and enables RTC/ordinary soft-off automatically;
normal-boot RTC/OS-clock/power-ready observation passed. Exact factory128KiB
backup and independently verified ROM restore remain preserved. No further
ROM/DIP-switch operation is required for these application-only updates.

Recovery closed2026-11-23: user returned both DIP OFF and replied ready to normal
launcher/arrows/F5 check. COM11 is responsive; queued diagnostic PCU was removed
only after its SHA matched the preserved local copy; directory listing confirms
absence. Factory controller restored/readback-verified; custom transport/update
acceptance remains open. Case may be reassembled with all power disconnected.

Factory restore completed2026-11-23 after the interrupted self-update. ROM write
and independent131072-byte readback match original D4B97A91…2A exactly. New
readback: outputs/stm32-recovery/2026-11-23/factory-final-restored-readback.bin.
User normal-boot/input check pending. Interrupted image preserved separately;
resident unchanged,6912 app bytes written, manifest erased, upper64KiB unchanged.
No further custom self-update until physical bus fault resolved. Supersedes the
pending-ROM setup paragraph below.

Latest2026-11-23: diagnostic app53540107 self-update failed mid-transfer even
after correcting Pico's too-short deadline. Exact telemetry:6912/50888 bytes,
34404ms, sending phase4, IO6, SCL low. Stop retries. User asked to enter ROM
(DIP1 ON/DIP2 OFF, batteries out, mainboard USB-C only and power button) for
fresh full readback and exact-unit factory restoration. Both preserved factory
images were rehashed and still match D4B97A91…2A. Restoration is pending setup;
do not call current keyboard operational. See latest proof for chronology.

2026-11-23 tooling update: official stm32flash 0.7 was downloaded through the
browser, checked against the SourceForge-published SHA-256, extracted locally,
and its help command executed successfully. The archive/executable hashes and
path are in dependencies.lock.json. This supersedes the failed provisioning
attempt below.

Status2026-11-23: **Exact unit identified as CPI2.0 / CKS32F103RBT6, 128 KiB.
Two full independent reads match. Factory write/verify and a third full readback
have passed. User confirmed restored launcher/arrows/F5 and COM11 runtime responds.
Corrected custom image F3E92520…7FAF128 was written/verified; first normal
custom boot FAILED. UART startup diagnosis in progress; grouped acceptance
remains pending. Factory restoration is proven and available.**
See `../outputs/stm32-recovery/2026-11-23/observations.md` and its verified archive.

The photographed RB part, electronic capacity register and CKS datasheet agree.
The pinned ClockworkPi schematic labels U201 CKS32F103Rx. This resolves the
initial size mismatch for read-only backup, not custom self-programming support.
The previously packaged resident admits only64KiB and CANNOT boot its application
on this unit. Source now has an explicit CKS RB target, unchanged lower64KiB
write bounds and focused tests. Replacement: `outputs/CKS Controller Candidate -
2026-11-23/initial-NOT-ACCEPTED.bin`; see `../proofs/CKS_CONTROLLER_2026-11-23.md`.
Factory recovery and physical acceptance remain required; do not use old images.

This is the mandatory first-contact procedure for the user's development
PicoCalc. It applies to the separate F103-family keyboard/power controller,
not the removable Pico 2 W. Do not use the brother's PicoCalc for this work.

The pinned upstream source documents the STM32 ROM serial loader through mainboard
**DIP 1**, a USB-C connection, and either `stm32flash` or the official
STM32CubeProgrammer. ClockworkPi's documented factory read covers 65,536 bytes
starting at `0x08000000`. These instructions are evidence to verify on the
user's exact board, not permission to assume its revision, port, protection
state, or factory image.

## Non-negotiable rules

- First hardware contact is read-only. Do not flash a PicoOS controller image
  before the backup/restore gates pass. Offline candidate builds are authorized
  by the user's2026-11-20 stock-derived development request.
- Never assume COM10; that port identified the loose Pico 2 W laboratory board.
- Photograph the exact mainboard, controller markings, DIP positions, cable
  orientation, and compute module before moving a switch.
- Preserve the device-extracted image even if it differs from ClockworkPi's
  published binary. Never overwrite the sole copy.
- Obtain two independent reads and require byte-identical SHA-256 hashes.
- Prove that the extracted image can be written back, verified, and booted with
  complete stock behavior before trying a diagnostic image.
- Keep DIP 1 in its original/off position during ordinary use. Record every
  transition into and out of the ROM loader.
- Stop on an unexpected device ID, read protection, size, option byte, power
  behavior, port, tool message, or board revision. Do not improvise around
  protection or erase warnings.

## Record header

Fill this in without guessing:

| Field | Observed value |
|---|---|
| Date/time and operator | |
| PicoCalc serial/label | |
| Mainboard revision and photos | |
| STM32 top marking | |
| Installed compute module | |
| Battery installed / charge | |
| SD card removed or write-safe | |
| USB cable and host port | |
| Windows device/COM port | |
| Loader tool and exact version | |
| DIP 1 original position | |
| Reported bootloader version | |
| Reported device ID | |
| Reported flash/RAM size | |
| Option/protection bytes | |

## Stage A — stock behavioral baseline

Before entering the ROM loader, record ordinary factory behavior:

- every physical key, modifiers, representative chords, rollover, and a held
  key long enough to observe the factory repeat/HOLD behavior;
- LCD and keyboard backlight range and persistence;
- battery percentage, charging, USB insertion/removal, and low-battery warning;
- headphone insertion/removal;
- short and long power-button behavior, ordinary shutdown, and restart; and
- any displayed firmware/controller version or diagnostic information.

Save logs, photographs, and observations under a new dated directory in
`outputs/stm32-recovery/`. Do not store credentials or unrelated personal data.

## Stage B — enter the documented ROM loader

Use the pinned ClockworkPi sequence as the starting point:

1. Power down and disconnect USB.
2. Photograph the current DIP positions.
3. Set **DIP 1 ON** only.
4. Connect the PicoCalc mainboard through USB-C.
5. Long-press Power as documented by ClockworkPi.
6. Confirm which new Windows serial device appeared. Record it; do not select a
   port merely because it was previously used.
7. Connect read-only with STM32CubeProgrammer or an independently verified
   `stm32flash` installation. Confirm the reported device before any read.

ClockworkPi's pinned guide reports device ID `0x0410` for an STM32F10xxx
medium-density part and uses base `0x08000000`, length `65536`. Treat a mismatch
as an abort condition, not as a reason to change the range casually.

## Stage C — extract and verify the factory image

Use the reviewed exact-unit capacity: STM32F103R8T6 =65,536 bytes;
CKS32F103RBT6 =131,072 bytes. Never infer the model from the shared0x0410 ID.
Any other observed part requires a separate review before selecting an extent.

1. Read the full reviewed capacity from `0x08000000` into `factory-read-a.bin`.
2. Disconnect the tool without erasing or programming.
3. Re-enter/reconnect to the loader and independently read the same range into
   `factory-read-b.bin`.
4. Confirm both file lengths equal that full capacity, including erased bytes.
5. Calculate SHA-256 for both files. They must match byte-for-byte.
6. Copy the verified image to at least one second storage location before any
   write test. Retain the original names as immutable evidence.
7. Record the hashes, tool logs, device identity, protection/option information,
   and any warnings below.

| Artifact | Bytes | SHA-256 | Storage locations |
|---|---:|---|---|
| `factory-read-a.bin` | | | |
| `factory-read-b.bin` | | | |
| Pinned upstream factory binary | | | |

The extracted and upstream binaries may be compared, but a difference does not
authorize replacing the device image with the upstream file.

## Stage D — prove restoration before custom development

This is intentionally a write operation and occurs only after Stages A–C pass
and the verified extracted image has a second copy.

1. Program a disposable copy of the verified device-extracted image back to
   `0x08000000` using the official serial-loader route.
2. Require the tool's verify operation to pass.
3. Read the full exact-unit capacity back into a new verification file and require
   its SHA-256 to match the preserved extraction.
4. Disconnect USB, return DIP 1 to OFF, photograph the final switch positions,
   and boot normally.
5. Repeat the complete Stage A stock regression. Any difference blocks custom
   controller development.
6. Repeat the extraction/restoration exercise once more only if the first pass
   revealed a procedural ambiguity; do not create gratuitous flash wear.

## Combined PicoOS controller installation gate

Only after restoration is proven may the first custom image be flashed. That image
must:

- retain stock keyboard scanning, debounce, PMU safety, charging, backlights,
  headphone behavior, power button, and shutdown behavior;
- advertise only implemented capabilities and keep unaccepted optional
  features disabled until their grouped acceptance step;
- retain stock power/charging safeguards. New Stop, graceful shutdown and
  optional GPIO actions stay disabled until separately admitted. The updater
  must supply its own checked Pico-power/startup path; a model HardwarePolicy
  is not evidence of that board implementation;
- perform no internal-flash event logging and use no runtime heap;
- provide an unmistakable build ID and version response;
- build with the pinned toolchain and produce recorded binary size and SHA-256;
  and
- include the independently usable resident updater and a verified matching
  application layout before being presented as the one-install solution.

The2026-11-21 batching decision supersedes the former mandatory extra factory
restore after the diagnostic stage and separate input/RTC reflashes. The first
factory restoration above remains required. Repeat restoration after a custom
install only when recovery is actually needed; preserve the verified fallback.
Do not enable unproven power changes merely to avoid another installation.

The hardware-independent restricted runtime/proofs remain non-flashable. A
separate stock-derived first-contact candidate now retains actual stock board
support and adds physical-key diagnostics consumed by the matched RP image.
The preserved input-only build3D803818 enables no RTC/power/GPIO commands.
The newer66AFD335 RTC candidate is another reference/fallback, not a required
second reflash. Neither includes the resident updater; neither is the planned
combined initial installation. Its
cross-build does not satisfy any physical recovery row below. See
`STM32_STOCK_ROADMAP.md` and `../controller/stock/README.md`.

The new build-only combined image is
`build/stm32-combined-candidate/initial-NOT-ACCEPTED.bin`, SHA prefix2AEF271A.
It contains the actual resident reset/power/I2C updater, relocated53540104
application and initial committed metadata. It has not passed this document's
physical factory recovery or board gates. Do not substitute the application-only
BIN or application `.pcu`. The matching RP boot-maintenance candidate and grouped
acceptance plan are in `CONTROLLER_UPDATE.md`. Ordinary output files remain intact.

## First-contact outcome

### Offline backup verifier

After obtaining the two independent reads, prepare a JSON device record with
the observed `device_id` (`0x0410`), `controller_model` (`STM32F103R8T6` or
`CKS32F103RBT6`), `flash_bytes` (`65536` or `131072` respectively), `board_revision`,
`controller_marking`, `tool_version`, `port`, and `independent_reads_confirmed`
(`true` only after actually performing independent reads). Keep tool logs/photos
beside it. Do not populate an observation from an assumption.

```powershell
.\scripts\stm32-backup-verify.ps1 -ReadA factory-read-a.bin -ReadB factory-read-b.bin `
  -DeviceRecord device-record.json -ArchiveDirectory outputs/stm32-recovery/verified-original
```

The destination must not exist. The verifier checks the model-specific full length, initial stack/
Thumb reset vectors, matching SHA-256 and required device observations, then
creates and reads back an immutable archive/manifest. It refuses same-file
inputs, mismatches and overwrites. Optional `-Readback restore-readback.bin`
requires a third matching file from an actual independent restore read.
Use a different new archive destination for that later record. It does not
prove the reads were independently acquired, identify hardware, perform restore,
or mark stock behavior accepted. Copy the verified archive to separate storage
before any write. Tests are offline synthetic images only.

Loader status2026-11-21: stm32flash's official ZIP mirror returned HTML and
failed its published SHA-256. It was not extracted/executed. Neither it nor
STM32CubeProgrammer is installed/verified; this particular acquisition is parked.
The offline verifier does not remove that prerequisite.

| Gate | Result / evidence |
|---|---|
| Exact board/controller identified | CPI2.0 / CKS32F103RBT6, photo +128KiB register,2026-11-23 |
| Stock regression recorded | |
| ROM loader entered without erase | COM12, ROM0x22/ID0x0410, initial contact read-only |
| Two identical factory reads |131072 bytes each, D4B97A91…08CEC2A |
| Recovery image stored twice | Verified archive on C: and checksum-matched ZIP on F: |
| Extracted-image write/verify passed |2026-11-23, explicit128 pages, factory-restore-write-pages.log |
| Readback hash matched | Full131072-byte independent read matches both original images |
| DIP 1 restored OFF | User confirmed completion of power-off/display reconnect/DIP1 OFF and normal boot procedure |
| Stock regression passed after restore | Launcher/arrows/F5 confirmed, COM11 runtime alive; this is the grouped restoration smoke check, not a new certification of all power/headphone behavior |
| Combined candidate/software evidence checked | CKS-specific F3E92520…7FAF128, focused tests/cross-build pass; physical custom acceptance pending |

Until every applicable row is complete, the custom STM32 image remains
non-flashable and PicoOS continues to use the stock controller path.

2026-11-23 programming-tool range observation: stm32flash0.7 can limit a write's
erasure to pages occupied by its input file despite a larger -e limit. A7160B
resident write with -s0/-e64 left factory bytes after offset7168. Independent
full readback caught this before normal boot. For a deliberately empty app
area, use an explicit65536B lower-image padded with FF, verify the write and
independently compare the entire lower range plus unchanged upper64KiB.
Do not infer erased bytes merely from requested erase flags. Never expand the
write beyond the admitted lower64KiB or alter protection/option bytes.
