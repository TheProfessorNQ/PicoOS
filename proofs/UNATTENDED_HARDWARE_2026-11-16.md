# Unattended PicoCalc tests — 2026-11-16

User authorized tests without hands-on assistance. Standard Pico 2 W inside
their PicoCalc; factory keyboard firmware; original backed-up SanDisk 32 GB
card, batteries out, mainboard USB-C power plus direct Pico USB on COM11.
No STM32, CMM/COM1, Ethernet configuration, partition or Plus changes.

## Test support and findings

Added explicit named PFT1 TEST commands to printing/combined validation images.
Ordinary firmware rejects them. PDF/FILES/RESOURCES/LOADER close file-transfer
ownership first, resolve only fixed fixture paths, audit identities, check safe
mode and the existing full-digest/placement allowlist, then use the existing
automated-test flag. No ABI change or general remote execution.
PRINT/PRINT_CANCEL exercise the resident print API from the shell with one
fixed semantic page and a 30-second deadline; they are explicitly requested,
never boot/upload side effects. Logs correlate queue/completion with session
and sequence. Unknown tests, unenabled tests and active uploads are denied.

First PDF test was correctly blocked by duplicate application identity. Earlier
printing-kit staging added Diagnostics/pdf-maker.capp even though the main bundle
already had PicoOS/pdf-maker.capp. Both physical files were downloaded and have
identical SHA-256 C3AAF7A6F8C464B58EE04E3EE8A4A9621B6AE185E0810CD4562DC10093C89F4B.
Backups: build/unattended-original-pdf-maker.capp and
build/unattended-duplicate-pdf-maker.capp. Added hash-preconditioned single-file
REMOVE, then removed only the redundant Diagnostics copy. Original app/private
data remain. Kits now use the canonical PicoOS/pdf-maker.capp path. The first
failure was not waived or bypassed.

Native repeats exposed shell stack low-water of 1,360 free bytes. Arm reports
showed validate_package_stream used a 7,264-byte frame, including a 4 KiB metadata
buffer although only four unique fields totaling at most 320 bytes can validate.
Derived the bounded scratch size from the existing field limits; reject impossible
sizes before reading. Frame now 3,488, no heap/static allocation increase and
no validation weakened. Both parsers accept all four maximum-length fields;
oversized metadata, source failures, resources, malformed inputs and package fuzz
tests still pass. Added a 4 KiB validator-frame build gate.

## Physical acceptance

- Corrected native PDF Maker launches in SRAM, returns status=0/app=0, and writes
  a 21,981-byte PDF to its private reports/picoos-sample.pdf. USB retrieval hash
  6535FA13314BF513E1CA7EB75C0BEF6574040C0ABBBB0BDE30D267BECE7A85FE.
  build/picocalc-generated-report.pdf; Poppler confirms PDF 1.4, one Letter page;
  rendered PNG visually inspected: colored heading, intact table, lowercase,
  metrology and math glyphs, no clipped/overlapping content.
  An independent headless Windows PDF Maker run produces the identical SHA-256
  and byte count (`build/unattended-host-pdf/reports/picoos-sample.pdf`).
- Five cycles of PDF, Files, Resource and Loader Check (20 native launches) pass
  before the stack fix. Each returns status=0/app=0. XIP Loader transitions to
  cache reuse; packaged-resource and private-file checks pass between launches.
  build/unattended-repeat-tests.log. Repeat after fix recorded separately.
- After stack fix, another 20 native launches (same five cycles) pass after the
  print worker was exercised. Shell stack free minimum is 5,000 bytes, heap
  free/minimum 18,904, network-worker stack free 7,048, keyboard about 2,736+
  bytes. Stable through repeated launches and subsequent transfer. The one-time
  heap change from 27,232 is the persistent network worker allocation, not a
  per-launch leak. build/unattended-final-repeat-tests.log.
- Integrated PRINT_CANCEL: Wi-Fi up, synchronized clock, job total 16,644 bytes;
  transitions CONNECTING -> CANCELLED, sent=0, result=-16, diagnostic returns0.
- Immediately following PRINT: CONNECTING -> SENDING -> COMPLETED, sent=total=
  16,644, result=0, diagnostic returns0. Uses saved Brother default 192.168.2.54
  and automatic PDF output. Production Wi-Fi backend waits for acknowledgement
  before completion. This proves integrated SD spool/network worker/transport
  and reuse after cancel; it does not prove printer output appearance.
  build/unattended-print-tests.log. One completed page was requested.

Earlier printing UF2 used for print/cancel and repeated native tests:
7C2A269D3C60EBD6F35197261832E5700519658F55D6E5A967B399957BA189BA.
BIN 1,033,680 bytes; libc headroom 51,480; shell frame 1,176;
print diagnostic frame 104. Clean boot, all four devices ready, fault=0,
safe_mode=no. Host suite: 106/106, including diagnostic completed bytes,
cancellation, bounded stalled transport, recovery and metadata-bound regression.
build/unattended-host.log and build/unattended-printing-build.log.

## Large USB transfer failure, correction and recovery

The first 4 MiB upload on 7C2A269D completed publication but the Windows client
timed out waiting for a response. This was a failed transfer test, not a pass.
Resource logs remained stable, with no observed reset. Reopening/listing found
maximum.bin at exactly 4,194,304 bytes. The old adapter reopened and sought from
the beginning for each 512-byte read/write, repeatedly walking the FAT chain;
the shell also delayed 10 ms between small USB input batches.

Updated the shell's active-session budget to 1,280 characters/1 ms (ordinary
256/10 ms behavior unchanged). The SD adapter now retains one bounded session
file cursor; sequential reads/writes avoid repeated opens/seeks. Every upload
chunk still syncs, staging still undergoes checksum readback and recoverable
publication. EOF, changes, commit, error/recovery and session exit release the
cursor; named tests release it before executing. Adds 904 resident bytes, with
no new heap buffer. Regression tests cover sequential operation counts,
nonsequential seeks, cursor cleanup and pre-test release; all 106 tests pass.

Before reflashing, physical wrong-hash REMOVE and size 4,194,305 PUT were denied;
the original 65,537-byte roundtrip.bin retained SHA-256
d96db8728920b0bbbf53048193bce0238a30a7d7d01b16ecd1c1c892d972bedb.
Started an eight-byte replacement, wrote four bytes, then invoked USB BOOTSEL
with CDC still open, without sending CLOSE/CANCEL. Windows Dispose reported
the expected disappeared device after the successful reset. After firmware
update, recovery retained the original destination's exact size/hash.
This was a controlled software reset, not an arbitrary physical power cut.

Intermediate cursor-fix printing UF2:
C9C6B6B3C6B6947F01BCB61FADDA65FBC6E23FB470AE6245162B4827D1C11D0C.
BIN 1,035,280; libc headroom 50,576; shell frame 1,168; validator frame 3,488.
All device/USB services ready, boot_fault=0, safe_mode=no.
The previous 4 MiB file's complete STAT hash now finishes in 8.46 seconds and
matches source SHA-256
553641de82adf5eed17af8efcd8991b0366bf7978df4e2fbad0e9cf2a5f850ad.
This verifies the old publication after timeout; it does not retroactively make
that original command a pass.

On the corrected firmware a 262,144-byte upload/download passes with SHA-256
8536089bfcb4a6c1879ae6d670c4821f68c7680b9ca3d5a3ab19479362ffc3e1:
27.27 seconds upload, 9.20 seconds download, including verification/connection
overhead. Removed that disposable file by exact hash. PDF/FILES/RESOURCES/LOADER
all pass after recovery, bringing the recorded native launches to 44.
Logs: build/unattended-cursor-startup.log, unattended-post-reset-results.log,
unattended-post-reset.log, unattended-final-host.log.
The corrected adapter completed a 4 MiB upload and download with that same
source hash: 375.39 seconds up, 130.67 seconds down. Removed maximum.bin only
after checksum verification. The upload's final CLOSE emitted a warning:
long synchronous commit work could exceed the 20-second idle window measured
from request receipt. Data verification passed; session closure did not.
Logs: build/unattended-4mib-fixed-results.txt, unattended-4mib-fixed.log.

Fixed the idle accounting to refresh once after a sequenced request finishes
the input poll. Incomplete/malformed input has its own frame timestamp and
cannot extend an active session's idle timeout. Added long-command and garbage
input timeout regressions; all 106 tests pass in unattended-idle-host.log.
Flashed 0210BD6FE70C607C2ECE450B2548DD3CBBBB50F0B7A8E83F4A6931B0E59A8068,
BIN 1,035,296, libc headroom 50,568, shell frame 1,168, clean boot/no fault.
Final full-size upload **passes with warnings-as-errors**, including clean CLOSE,
in 379.18 seconds. A fresh STAT confirms all 4,194,304 bytes and source hash;
hash-preconditioned REMOVE cleans the disposable file. The earlier 4 MiB full
download passes in 130.67 seconds; its source/download files remain on the PC
as evidence. These timings include request/verification overhead and are not
an SD throughput benchmark.

Final PRINT_CANCEL reaches CANCELLED with zero bytes sent and returns success.
Four more PDF/FILES/RESOURCES/LOADER tests pass after worker allocation: 48 native
launches total across the recorded cycles. Final PDF download is unchanged at
21,981 bytes/hash 6535FA13...7A85FE. The 4,096-byte printer catalog retains its
original hash 63eadc18622bfd86675861412417fbf75e0c11782df2de3c2cea91e028c773cc,
confirming the two profiles/Brother default survived all updates and tests.
Health: shell minimum free 5,008; heap free/minimum 18,904; network worker
minimum free 7,168; keyboard 2,744; no fault/reset observed. Final script exits0.
Device left at launcher; no active serial reader/test or pending upload.
Logs: build/unattended-final-hardware-results.log,
unattended-final-hardware-serial.log, unattended-final-health.log.

All 106 host tests pass (unattended-idle-host.log), all seven standard firmware
build gates pass (unattended-final-artifacts.log), and downloadable kits are
refreshed with the final images, scripts, docs and verified hash manifests.
PowerShell minimum is now explicitly 7.4; installed/tested host is 7.6.9.
No new firmware library or app ABI change. Windows emulator was refreshed earlier
in this session; subsequent changes affect firmware USB maintenance only.

## Still open

Human inspection of printed page and model-name UI; PDF Maker's physical Print
button/native-task job path, active-input responsiveness during network work,
offline/reconnect/mid-send loss, larger/multipage jobs, all missing printers,
power-loss/full-card media failures and other readiness matrices remain open.
No ordinary production feature gate was enabled by these diagnostics.
