# Integrated PicoCalc printing validation — in progress

Standard Raspberry Pi Pico 2 W in user's PicoCalc, factory STM32, SanDisk Ultra
32 GB FAT32 SD. Batteries out; mainboard USB-C power and Pico USB COM11 logging.
This is integrated resident service testing, separate from the prior loose-Pico
printer lab. Production printing activation remains locked.

## Preparation and boot

- User confirms Controls Demo Slot 1 removal/EMPTY before transferring card.
  The earlier Files Check Slot 2 pin was also removed; no intentional pins remain.
- Backed up and SHA-256 verified 29 files in
  `build/hardware-card-backups/20261116-160854-before-printing`. Windows System
  Volume Information excluded; secondary partition untouched.
- Full printing-kit SHA256SUMS verified. Copied only PDF Maker to
  `apps/PicoOS/Diagnostics/pdf-maker.capp`; hash
  C3AAF7A6F8C464B58EE04E3EE8A4A9621B6AE185E0810CD4562DC10093C89F4B.
  Other backed-up files unchanged; five core fixtures match kit copies.
- User safely returned card and reconnected. Identified RP2350 bus 3/address 2,
  entered BOOTSEL, confirmed G:/INFO_UF2.TXT model RP2350, copied printing UF2:
  `build/validation-printing-kit/firmware/picoos-pico2w-validation-printing.uf2`.
  SHA-256 5AB4E98F963393E2D467BFFF728654A9F68A7B0328C6A7D524BC3EA7F857D032.
- USB confirms feature-printing-validation-only; storage=0, printing=1,
  file_exchange=0; display/keyboard/radio/storage ready; settings sequence 105;
  print_activation=enabled/service=0; boot_fault=0, safe_mode=no,
  watchdog_reboot=no. Initial network_time=connecting.
- Capture continues in `build/storage-controls-pinned-COM11.log`, session 42976.

## Next check

Requested wait for Wi-Fi then F5 Settings > Printers > Scan Wi-Fi for Printers.
User to report exact result/name and responsiveness. No discovery success,
profile persistence, local PDF or integrated print job is accepted yet. No
print is submitted merely by booting or scanning. Follow FEATURE_VALIDATION.md
and PRINTING.md for remaining success/failure/cancellation/coexistence checks.

## First integrated scan FAILED — network timer pool exhaustion

User reports reboot on Scan. USB captures the explicit panic:
`sys_timeout: timeout != NULL, pool MEMP_SYS_TIMEOUT is empty`.
Restart reports watchdog_reboot=yes, boot_fault=1, app=no,
pc=0x100393ac and safe_mode=yes. This is a resident failure, not an app fault
or a successful scan. Asked user to leave connected and not repeat yet.

Pinned lwIP sntp.c explicitly requires one timeout beyond the default core
count. Our lwipopts.h did not supply that extra slot. Core TCP starts its timer
lazily, allowing SNTP to use the idle reservation until the first TCP probe.
Corrected MEMP_NUM_SYS_TIMEOUT to LWIP_NUM_SYS_TIMEOUT_INTERNAL + 1 and added
an assertion to NetworkTime so alternate configurations must also supply it.
No SDK edits, dependency changes, watchdog relaxation or ABI/package changes.

Initial rebuild caught an assertion include dependency: lwIP's count references
PPP_NUM_TIMEOUTS, provided by netif/ppp/ppp_opts.h. Added that upstream header;
corrected rebuild in progress in build/printer-timeout-printing.log. Physical
retest is still pending; no profile/discovery or integrated print acceptance.

## Timer correction deployed; discovery still incomplete

Built and deployed F549C94AA6E840788B4F37251F87527338C188E5034C56EA1CDB1EE0E1282FFD.
Printing build: BIN 1,015,200; libc headroom 57,216; shell frame 1,624;
compaction frame 1,160. Firmware gates pass. Timer pool map grows 0x73 to 0x83
bytes (16 bytes); no SDK or dependency changes. Added bounded scan-result USB
statistics. Fresh capture build/printer-timeout-retest-COM11.log, session 73461.
Startup all ready, print service=0, no fault/safe mode/watchdog reboot.

User reports NO NEW PRINTERS FOUND and expects at least four printers. USB
records successful completion but zero packets/candidates/saved, and another
scan with one packet/zero candidates. Neither scan proves discovery or exercises
TCP/SNTP concurrency; the timer fix still needs a scan reaching TCP probes.
Network worker now exists: heap free/min 18,904, worker stack free 5,212,
shell stack free 7,672. The decrease from 27,232 is worker creation, not evidence
of a per-scan leak; repeat scans must verify it stabilizes.

PC comparison: initial sandboxed simulator scan saw zero packets, so reran with
network permission. Authorized scan on Wi-Fi 192.168.2.6 received 21 packets,
two raw advertisements, three descriptive matches, two candidates, one raw-port
failure and one saved profile: Brother MFC-L3720CDW at 192.168.2.54, languages
0x1. No print job submitted. This establishes a reachable supported printer,
not that all four expected devices advertise the currently supported services.

Device discovery follow-up in progress: first queries request unicast replies
(RFC 6762 section 5.4), multicast reception remains enabled, one ordinary
multicast retry after one second, then existing bounded SRV/TXT/A queries.
Explicit multicast TTL 255 and USB local-IP/extraction diagnostics added.
This is a robustness change awaiting hardware evidence, not a proven cause
of missed replies. Build: build/printer-discovery-retry-build.log.

Artifact refresh job 92880 (build/printer-timeout-package.log) started for the
timer correction before this discovery follow-up. Once investigation stabilizes,
refresh all affected kits again to include the latest scanner and docs; do not
assume the first packaging job contains the final discovery changes in all modes.

## Discovery retry image deployed; new scan requested

Built standard printing image:
1FE22A96657D710C4FE5E8AFEEEFE602AA3C7B41734023ECC848725B9CE157F0.
BIN 1,015,720; libc headroom 57,200; shell frame 1,624; all cross-build
stack/memory/SRAM-worker gates pass. Flashed through confirmed RP2350 BOOTSEL.
Startup all devices ready, print enabled/service=0, settings 105, no fault,
safe mode or watchdog reboot. Existing COM11 capture 73461 continues in
build/printer-timeout-retest-COM11.log. Requested one more scan with names and
exact final message. Waiting for physical discovery result.

Query policy reference: https://www.rfc-editor.org/rfc/rfc6762.html#section-5.4
No promise that unicast preference resolves every missing printer: replies
may still be multicast, and available printers must satisfy raw-9100/language
qualification. No subnet sweep, printer configuration change or print job.

## Integrated discovery saves two printers

User confirms 2 PRINTER(S) SAVED, listing HP1DFE2E and BRW4845E6519C2B.
USB on image 1FE22A96...9CE157F0 reports Wi-Fi IP 192.168.2.17, group joined,
packets=13, raw=2, descriptive=3, incomplete=2, candidates=2; final result=0,
saved=2, raw_fail=0, ipp_fail=0. No reboot/panic. This proves two qualified
profiles with successful TCP/raw-port and IPP queries, now exercising the timer
allocation with SNTP active. It does not prove all expected printers are found.

Worker created once: heap free/min 18,904, worker stack free 5,212, shell free
7,688, keyboard free 2,744. No new low-water drop in subsequent idle reports.
The query retry/unicast change correlates with successful discovery; this is
not an isolated proof of which network behavior caused earlier missed replies.

Requested Brother details (model/address/output language), MAKE DEFAULT and
orange star confirmation. Await response before controlled restart to test
profile/default persistence. No print job or local PDF has been produced yet.
Timer artifact refresh job 92880 completed; final affected-kit refresh is needed
because some modes were built before the latest scanner changes.

Final artifact refresh started after the confirmed two-printer scan:
`build/printer-discovery-final-package.log`. Rebuilds standard, Stage 2,
recovery and four feature modes; regenerates bundle and verifies all seven ZIPs,
then updates standalone Stage 1 UF2. No app/ABI changes or emulator rebuild.
Completion remains pending; do not treat prior mixed snapshots as final.

## Default persistence and model labels

User confirmed Brother MFC-L3720CDW, 192.168.2.54, AUTO:PDF and default orange
star. Subsequent USB-transfer firmware reboot preserves both profiles and
Brother default (index 1), verified by checksummed catalog download. HP model
is HP ENVY 5530 series at 192.168.2.29. Catalog remains unchanged on disk.
Lists now prefer detected models unless the user explicitly names a profile;
identity/IP remain available in details. Host label tests pass; user visual
confirmation is pending. See USB_FILE_TRANSFER_2026-11-16.md for deployed hash,
transfer evidence and refreshed packages. No print job or local PDF yet.

## Unattended integrated PDF and print checks

See UNATTENDED_HARDWARE_2026-11-16.md. Native PDF Maker creates a 21,981-byte
report, visually inspected after USB download and byte-identical to the Windows
reference. Duplicate staging correctly prevented the first launch; both copies
were backed up and only the redundant Diagnostics copy was removed. Kits now
use the original /apps/PicoOS/pdf-maker.capp path.

Explicit resident print API diagnostic: immediate cancellation sends 0/16,644
bytes and cleans up; the next job completes 16,644/16,644 bytes acknowledged to
the saved Brother default, with Wi-Fi up and time synchronized. One completed
page requested. Human paper inspection and PDF Maker's physical Print button/
native task job route remain pending; this is not full printing acceptance.

Final USB-maintenance image 0210BD6F...E59A8068 repeats cancellation successfully
with zero bytes sent, followed by all four native fixtures. Final catalog remains
byte-identical (63eadc18...8c773cc), preserving both profiles and Brother default.
No further completed physical print job was submitted. Current runtime/resource
measurements and final artifacts are recorded in the unattended proof.
