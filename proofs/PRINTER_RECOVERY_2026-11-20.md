# Home printer restart and safe-mode launcher — 2026-11-20

## 2026-11-23 current-network follow-up

Standard Pico1305100B/controller5354010F: user performed one requested scan
on work Wi-Fi and reports no error. Log build/printer-discovery-recheck-20261123.log
records joined192.168.2.21,11 discovery packets,2 candidates,2 saved profiles,
result0, raw_fail0, ipp_fail0. No print job sent or Windows network changes.
Post-scan network-worker free-stack low-water5152B; RTOS heap free15480B,
libc used1100B and combined free+unclaimed48168B (same sampled availability as
before scan). Worker allocation persists; these are sampled margins, not a
continuous peak or endurance proof. Controller12576 exchanges/zero errors.

This accepts this scan on the current network. It does not reproduce or explain
the original home incident, and safe-mode denied-launch repaint was not invoked.
PRINT-1 remains open for those specific conditions; no repeated generic scans
are required absent new evidence. Historical build/deployment notes below are
superseded by this installed-image observation.

## Report and limits

User reports scanning for Wi-Fi printers at home on installed979C8356 ran for
about one second then rebooted into safe mode. A second scan saved their Brother
printer, advertised with HL instead of the shop MFC name, though the user says
it is the same model. Exact model and exception record are not available.
Launching an app then showed the safe-mode denial page; arrows painted individual
icons over it without restoring the launcher.

The Calc is away from the computer. No device writes, printer jobs, network
changes, crash reproduction or physical validation occurred in this follow-up.
The restart remains unresolved (PRINT-1), independent of the confirmed UI bug.

## Implemented correction

`main.cpp` used `draw_launch_error`, which cleared the LCD without entering an
error-modal state. Incremental launcher navigation then assumed the original
page was still present. Safe-mode denial now uses the existing bounded footer
notice; the catalog or details page stays intact. Removed the unused full-page
error renderer. App execution remains blocked; no safety gate was loosened.

F1 system Diagnostics now shows the current boot record's reason, OS/app flag,
program counter, status and app fingerprint below its title. This is a read-only
view of the already-consumed boot record. It enables a phone photo after a future
fault away from USB, without an extra storage write or changing recovery rules.
The record is held for this boot only: power cycling/restarting can lose it.
Cache-related safe mode can have no exception record; USB boot_fault/cache output
is still needed to distinguish that case. No claim that all resets are captured.

## Scan investigation

Inspected mDNS receive/collection, phase scratch lifetime, TCP/SNMP probe teardown,
lwIP locking and Arm stack reports. Packet/name bounds are present; discovery
callbacks detach under the lwIP lock before their scratch is repurposed. The
pinned SDK uses the same async-context lock for raw lwIP calls and core locking.
CYW43 task has1024 words (4096 bytes), network-job task2048 words (8192 bytes).
The parser's Arm frame is720 bytes; that number alone cannot establish stack
exhaustion or rule it out across the complete driver call chain. No evidence
justifies a speculative stack-budget change or discovery rewrite yet.

Existing mDNS/candidate, IPP and printer-SNMP host suites pass3/3 (0.21s).
They do not reproduce home traffic, establish runtime stack margin or explain
this restart. No scanner behavior changed in this patch.

## Build and next action

Standard everyday capture firmware builds; all flash/stack/scratch/allocator
guards pass. BIN1,158,692 bytes (+8 versus prepared3A4F478A), initial libc headroom
49,256 unchanged. No app ABI/package, dependency, budget or flash-layout changes.
No Plus build. Safe-mode UI source path reviewed: notice stays in264x8 footer,
44-character maximum; message is shorter; no clear or modal state mutation.
Diagnostic lines fit at y53/y62 above the first status panel at y72.

Initial prepared recovery build (superseded by19B8F1E9; see STM32_STOCK_2026-11-20.md), SHA256:
`2DBB566002CBD54D646918D713419AD4AF6D363780A588C0FF889A4CF5A98F03`.
Prior prepared3A4 image retained at
`build/printer-recovery-20261120/previous-prepared-3A4F478A.uf2`;
build log in that same directory. Installed remains979C8356.

Next: when connected, capture `boot_fault`, PC/status and cache result before
flashing/restarting if the affected boot is still running. Deploy pending update
with normal backup/readback; one blocked-launch/arrows/Escape visual check,
alongside pending Settings brightness/wrap and NET-4 checks. For another scan
fault, preserve its record and resolve PC against the matching ELF before making
further changes. Do not rerun pin/defrag or a broad app acceptance matrix.
