# Bounded SMB enumeration — 2026-11-20

**Final status: continuation fix passes; everyday SMB/printing enabled and
installed.** The initial failed attempt below is preserved as history. See
the resumed-session section at the end for final results and device state.

Scope: standard Pico 2 W in the actual PicoCalc, factory keyboard, temporary
combined printing/SMB validation. No Plus build, W5500 test, physical printing,
app ABI change or user-input test. Existing Windows SMB_TEST/Automation folder
and saved PC TEST profile were reused; old files were preserved.

## Implementation and build

Replaced cached-all-entry opendir with raw CREATE/4096-byte QUERY_DIRECTORY/CLOSE,
bounded UTF-16 decoding and immediate visitation of borrowed reply data. Actual
raw-adapter host tests cover 260 reverse-ordered entries, later sorted pages,
Unicode, oversized/malformed records, allocation failure, cancellation and
timeout teardown. See [implementation notes](../docs/SMB_DIRECTORY_ENUMERATION.md).

Standard everyday BIN: 1,142,348 bytes, initial libc headroom 55,756 bytes.
Combined BIN: 1,152,140 bytes, initial libc headroom 49,776 bytes. Firmware
stack/flash checks pass. SMB client translation uses -Os. Engineering check is
1136 KiB; the 1152 KiB journal boundary and 1.25 MiB protected region are
unchanged for these images. The user explicitly authorizes further TOTAL OS
region growth; that permission is not restricted to the engineering reserve.

Combined UF2 SHA256:
`D2ACA5586F366396708454B92C4D1EA8E53CD8F1D6F4AC2FD67D8FAD243D261C`.

## Actual result: matrix FAILED, no panic observed

- Synthetic invalid-account rejection and saved-profile recovery pass.
- Eight export/import/content-hash/conflict cases pass: 0, 1, 4095, 4096, 4097,
  65537, 2097153 and 257 bytes. The last uses the Unicode tolerance filename.
  The 2,097,153-byte transfer took about 47 seconds out and 54 seconds in.
- Name lookup in the populated Automation folder lists offsets0–12 successfully.
  Offset13 returns -15 (timeout) after 10,038 ms. The diagnostic returns
  `SMB TEST FAILED` normally instead of panicking/rebooting.
- No automatic retry. The 160-byte-name case, cancellation/staging and Wi-Fi-loss
  recovery sections were not reached; no new pass is claimed for them. Device
  hash comparisons are recorded; the complete independent server-verification
  script was not run because the matrix did not finish.

The diagnostic asks for one entry per page. The existing stateless sorted-page
selector repeats all skipped windows on every request, so offset13 can require
fourteen full scans. This explains unnecessary work; it does not prove every
observed network delay came from that algorithm. Next work is bounded sequential
listing with correct invalidation, not deleting old test data or removing timeouts.

## Initial-attempt restoration (superseded below)

Original everyday UF2 restored:
`4D2B53D7E965E1C961BA44A9A958B29FFED9DD16B34967A4699E84D925A4BA94`.
Readback verification passes. SHA256 of flash from offset0x120000 onward is
unchanged for both deployments:
`31D3DD2098E6D899C616BD26C87C567E81B0B101459D873D1C223849896675E0`.
Startup reports display/keyboard/radio/SD ready, fault0, safe_mode=no, everyday
native admission and wired enabled (link down). SMB/printing remain gated in
this everyday profile. A post-restore LCD screenshot is captured. All serial
operations completed; no test remains running. No temporary firmware promoted.

Evidence: `build/smb-bounded-20261120/` holds matrix/client/build logs, exact
fixture header, firmware backup, full flash backups/readbacks, restored startup
and screenshot. Host logs: `build/smb-bounded-host-{build,test}.log`.

## Resumed session: cursor fix and everyday promotion

Added a fixed-memory cursor holding the last entry, next offset and exact path /
filter in SmbClient. Sequential pages need one scan; random/backward requests
rebuild their sorted prefix. Offset0 refreshes. Session teardown, namespace
writes and failures invalidate it. No directory-wide name cache, larger timeout
or test-data deletion. Host generic-paging and actual raw-SMB adapter tests pass,
including260 sequential one-entry pages with exactly one scan apiece.

Combined image160A1BA49EB92FEE429872C7476955EEBDBD8477F99EB15111B88FEB30D50B82
passes the COMPLETE unchanged matrix. All9 sizes/names, conflicts/staging,
cancellation and upload/download interruption/recovery pass. All43 enumeration
calls succeed:62–623ms, average194ms. Server verifier independently confirms
nine files and the recovered export, Unicode/160-byte names, pattern hashes,
cancelled-final absence and unchanged staging-directory sentinel.
Logs: cursor-matrix.log and cursor-server-verification.json in the evidence
folder. Post-matrix PRINT_CAPTURE is16644 bytes and exactly matches reference
1B462EB57FB143CD860D67337D1ED19DCB11A63D066143D422331B2C97F61ADF;
Shared65537/conflicts/cancellation and CLOCK pass. No physical paper sent.

Everyday integration initially failed its RAM guard (47936 bytes); that image
was NOT installed. Moved the separate960-byte display and screenshot row buffers
into otherwise-unused lower scratch SRAM banks, initialized by the pinned SDK
startup table. Added build checks against both unchanged2KiB SDK stack regions;
1088 bytes remain before each. This frees1920 general-SRAM bytes without changing
transfer chunks, task stacks, DMA policy or the48KiB minimum libc-headroom guard.

Final everyday F959C76AA1AB0FB7E37FAA387E341EB26FE5FB8A2B2AE226E1D9FD981836AB2C
passes build gates and is INSTALLED AND PROMOTED to
`outputs/PicoOS Everyday - Pico 2 W.uf2`.
BIN1,156,628 bytes, initial libc49,856; +10,912 executable bytes from4D2B53D7.
Enables Wi-Fi printing and SD/SMB exchange beside existing Wi-Fi/W5500/USB
services. No ABI, package, pin geometry or settings-format changes. The PDF
named-test route now points to the actual Diagnostics package location.

Final-image actual-native check: Network Files launches from SRAM and shows
Shared, PC TEST and PC NESTED. Export into PC TEST/Automation succeeds; import
from PC NESTED/pattern-65537.bin succeeds, app returns status0/app0. Independent
PC/USB comparison: import SHA256
3123AFCA912E156E19BCD2055EB92E944CF6E6FDB0EEF16D65464342AD1F5A1A;
16-byte export matches expected PicOS export OK payload, hash
8731EF43F5D16EB9D6DBB4A84E6ADC8C8CD9DB1264D3CC6B08971457BD633BD1.
Final-image PRINT_CAPTURE again matches the reference exactly. LCD screenshots
verify rendering/capture after scratch-bank relocation; they do not prove panel
flicker timing. Post-native stack free: shell6560, network2440, keyboard2736,
maintenance2688; RTOS heap free15688/min15416. These are not libc high-water
measurements. USB-maintenance pauses are not interactive-latency measurements.

Startup: devices ready, fault0/safe_mode=no, native_launch=everyday, printing /
file_exchange enabled; W5500 enabled with link down at this PC. App flash remains
31D3DD2098E6D899C616BD26C87C567E81B0B101459D873D1C223849896675E0.
Printer catalog and SMB selector hashes match the pre-session copies. Normal
recent-app settings progressed from sequence220 to221 after the native run.
All serial/listener commands have completed; final-launcher.png shows root home.
Backup4D2B53D7 remains available. No new request for human SMB/print acceptance.

The known current-directory panic/timeout blockers are closed for this Windows
server. Other NAS, sustained network outages and physical media/power loss are
not generalized from this proof. BOOTP target assignment, prepared-editor USB
keyboard, Ethernet DHCP on a reachable LAN, Bluetooth and shared PSRAM retain
their separate acceptance status.
