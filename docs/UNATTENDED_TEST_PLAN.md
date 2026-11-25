# Current unattended OS work queue

Updated 2026-11-21.

Current implementation queue: [ACTIVE_DEVELOPMENT.md](ACTIVE_DEVELOPMENT.md).
RS-232 remains deferred. The dated completed checks below are retained evidence.
 Historical app/UI work and earlier session details are in
[UNATTENDED_TEST_HISTORY.md](UNATTENDED_TEST_HISTORY.md). Completed test evidence
remains valid. Current acceptance: [FIRMWARE_READINESS.md](FIRMWARE_READINESS.md).

## Current session

- [x] Replace accumulated contradictory readiness paragraphs with a current
      feature/test inventory; preserve all historical evidence separately.
- [x] Add safe libc allocation snapshots, separate from FreeRTOS heap figures;
      compile/link audit the lock path and preserve the existing SDK allocator.
- [x] Install only after build/flash/stack/headroom checks, preserving app flash.
- [x] Run a bounded mixed-service recovery check with recorded before/after
      memory, byte-verified capture-only printing, SD exchange and a small native
      SMB workflow. Stop on failure; do not repeat the entire accepted matrix.
- [x] Finish capture-only deployment checks, promote only the verified image,
      and record exact evidence and next task.

## Further independent work

- Screenshot-only capability is implemented and device-verified independently
  of test key injection. Windows capture app is implemented and offline-checked; live GUI capture remains.
- Generic GATT and public HID output are integrated in the preserved candidate.
  BLE client, HID host and Classic adapters remain implementation work. For each role
  and preserve explicit target selection/alias/consent; host proofs alone do not
  enable a profile on the user's device.
- Broader long-duration testing needs a stated workload and duration. The current
  bounded recovery check cannot honestly close all soak/outage scenarios.

## Do not repeat or perform unattended

- Completed pin/unpin/refresh/defrag/flash-edge/storage, keyboard/controls or
  full SMB/printing matrices without a new relevant change/failure.
- Physical power interruption, SD removal, battery/cable changes or STM32 flash.
- USB HID output into an unprepared Windows window, new BOOTP target assignment,
  accessory profile enablement without verified wiring, or interactive pairing.
- Physical printer jobs: use the established PC capture endpoint, no toner.
- Universal Remote or user-deferred Gage appearance work.
- Broad network scans, PC adapter/firewall changes or CMM-process interference.

The normal LAN cable cannot reach the PC/USB-connected Calc. Physical Ethernet
DHCP requires a later battery-powered user check elsewhere; do not ask for the
same impossible hookup again. Keep one serial owner, inspect screen state before
remote input, never replay an unacknowledged action automatically, and leave the
Calc at the launcher with all tools closed when the work session ends.

Current session evidence: [OS_READINESS_2026-11-20.md](../proofs/OS_READINESS_2026-11-20.md).
USB keyboard output, selected DL-EN1 BOOTP and Ethernet DHCP/renewal were
subsequently accepted; do not repeat them without a relevant change. Next grouped
physical work is in MONDAY_INSTALLATION.md; overall implementation continues in
ACTIVE_DEVELOPMENT.md.
