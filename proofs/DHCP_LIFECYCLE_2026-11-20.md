# Ethernet DHCP lifecycle — 2026-11-20

## Corrected behavior

A focused test failed against the previous client: a delayed ACK started the
lease clock at receipt instead of request transmission. This extended address
use beyond the server's grant. Renewal had the same error. The client now
records the first successfully submitted DHCPREQUEST in each transaction and
computes T1, T2 and expiry from that time, following
[RFC 2131 sections 4.4.1 and 4.4.5](https://www.rfc-editor.org/rfc/rfc2131).

Retransmissions keep the earliest send time because replies with the same xid
cannot reliably be assigned to a particular retry. Backpressured sends do not
start the clock; ACKs before a submitted request or already expired grants are
ignored. A poll that skips T1 and enters rebinding still creates a fresh
transaction and resets its elapsed-request seconds. No public ABI, app package,
saved configuration, dependency or flash-layout change.

## Host evidence

- `build/dhcp-lifecycle-before-test.log`: failing-before assertion,
  `T1 starts at request transmission, not delayed ACK arrival`.
- `build/dhcp-lifecycle-20261120/host-tests.log`: all four focused CTest targets
  pass: DHCP client, actual resident DHCP backend, existing aligned backend,
  and W5500 protocol tests.
- The new `calc_w5500_dhcp_backend_tests` compiles the actual resident backend,
  DHCP client, W5500 packet/ring implementation and aligned PIO HAL together.
  The only substitutes are the clock and chip wires/registers. It checks:
  acquisition and chip IP application; renewal preserving foreground TCP/UDP;
  DNS-only updates preserving sessions; rebinding to a different server;
  address-change revocation; NAK; expiry when polling skips renewal points;
  link loss/reacquisition; and app cleanup retaining the OS lease.
- Client regressions cover delayed initial/renewal ACKs, send backpressure,
  unsolicited pre-request ACK, already expired ACK after retransmission, and
  a fresh transaction when T1 is skipped. Existing malformed/foreign reply,
  socket coexistence and wrapped/oversized UDP coverage remains passing.

## Build and device handoff

- Standard Pico 2 W everyday build passes stack, flash-worker, scratch-bank and
  libc-headroom guards. BIN **1,156,676 bytes** (+48); initial libc headroom
  **49,840 bytes** (-16). Engineering cap 1136 KiB and hard boundary 1152 KiB
  remain unchanged. Neither Plus nor app binaries were rebuilt unnecessarily.
- Installed, verified by picotool and promoted to
  `outputs/PicoOS Everyday - Pico 2 W.uf2`:
  `FF0AB3EAF0A09A215F88F75333E066F3C3C12F09CBD996EB347906904D1380AB`.
- Previous enabled-SMB/printing image F959C76A is retained at
  `build/dhcp-lifecycle-20261120/restore-everyday.uf2`.
- Full flash before/after and startup evidence are under
  `build/dhcp-lifecycle-20261120/installed/`. All flash from offset 0x120000
  (journal, app storage and later data) is byte-for-byte unchanged, hash
  `31D3DD2098E6D899C616BD26C87C567E81B0B101459D873D1C223849896675E0`.
- Startup: everyday mode; display, keyboard, radio and SD ready; fault0 and
  safe mode off; saved settings sequence221; Ethernet backend0/link down;
  printing/file exchange still enabled. CLOCK test passes. Before/after LCD
  captures show the root launcher. Serial clients close after each operation.

## Remaining acceptance

This is host lifecycle coverage plus physical installation/startup evidence,
**not physical Ethernet DHCP-server acceptance**. The connected accessory had
no link; saved static shop configuration was not changed. Acquisition and
renewal against a real router, static routing/DNS, second Wi-Fi-network joins,
prepared-editor USB keyboard and real BOOTP-target acceptance remain separate.
Do not request a simultaneous PC/normal-LAN hookup the user cannot reach.
No repeat of completed pin/defrag/SMB/printing matrices was needed for this fix.

## Subsequent user physical acceptance — 2026-11-20

With everyday C7DFB99A installed, the user performed the instructed Ethernet
DHCP test away from this computer. They reported address192.168.2.20, confirmed
it belongs to the router's limited DHCP pool, then confirmed SSH worked.
Initial DHCP acquisition and useful Ethernet TCP traffic are accepted. This
supersedes the initial-acquisition pending statement above. No attached USB log
was available; this is user-reported physical evidence, not an automated trace.
Physical lease renewal/expiry/rebinding was not observed by this check and remains
separate from the passed host lifecycle tests. No new firmware was installed.

Later the same day, [controlled PC-server T1 renewal](DHCP_PC_SERVER_2026-11-20.md)
passed on everyday DD602794. Server ACK plus actual LCD and user report confirm
one renewal after150 seconds. Physical expiry/rebinding remains separate.
