# Isolated PC BOOTP client / link comparison — 2026-11-20

## Setup and scope

User reports the requested 100 Mbps half-duplex TRENDnet comparison had “no
luck,” then authorized a local BOOTP requester on the PC USB Ethernet adapter.
Batteries were removed; mainboard USB-C and Pico USB were connected. No flash
or firmware change: everyday UF2 remains SHA256
45E2C85F456EEBAA9173327B286CDA63C8499EC617A3B573C6907AE91D05B2A1.

Ethernet 2 / interface12 / F8-E4-3B-6C-F7-E3 retained 192.168.50.1/24.
Calc retained 192.168.1.237/24 with zero gateway/DNS. Normal Wi-Fi4 stayed
192.168.2.6/24; Renishaw UCC T3 Plus stayed10.0.0.1/8. No address/route/service,
ICS, normal firewall-policy or CMM changes. The old DHCP server was not started.

Added `scripts/bootp-test-client.cs` and `scripts/bootp-test-host.ps1`, using the
existing optional Windows .NET Framework compiler. Synthetic client MAC
02:50:49:43:4F:01, transaction5049434F, BOOTP op1/ethernet/6-byte MAC, zero
ciaddr/relay, broadcast flag, RFC1048 cookie/END, padded300 bytes, no DHCP type.
Roughly one request/sec on UDP68→limited broadcast67. Replies are logged only,
never applied to Windows. Runtime bounded≤300sec; stop marker allows early exit.
Temporary executable/adapter-scoped rules are removed in finally, and outbound
traffic on other PC adapters is blocked. Packet self-test passes.

Limit: IP source is Windows' existing192.168.50.1, not an unconfigured client's
0.0.0.0. This is a real BOOTP application/UDP round trip, not an exact Keyence
raw-frame or electrical/PHY peer emulator. Two receive sockets can both observe
one broadcast; logged reply totals are observations, not unique wire packets.

## Physical observations

- User connected the short PC cable: link settled after11 changes.
- Baseline LCD:100Mbps FULL,04/BF/00,MATCH(bad0),changes11,errors0,H1/S1/P0,AUTO.
- First bounded60sec run,20:53:56–20:54:56Z:55 requests,zero send errors,
  no listener/replies expected while Link details remained open. During/after
  screenshots show exactly the same link/reset/error counters.
- User opened BOOTP Assign and started listening. Second run began20:56:56Z;
  actual screenshot immediately shows synthetic MAC in the device list.
- User explicitly assigned192.168.1.114 (rather than the suggested.238), mask
  /24 and zero gateway/DNS. Windows received300-byte BOOTP replies from
  192.168.1.237:67 with matching transaction/MAC and yiaddr192.168.1.114 on
  interface12. Retransmissions received replies as well; UI reports REPLY SENT.
- Stopped early20:58:37Z after97 requests,152 reply observations,zero send
  errors. The dual bound sockets account for duplicate broadcast observations.
- Final LCD and user confirmation: changes still11,errors0,H1/S1/P0,
  MATCH(bad0),100Mbps FULL,AUTO. Windows confirmsUp100Mbps.
- Cleanup independently verified: zero helper processes,zero UDP68 listeners,
  zero temporary BOOTP rules. Three relevant adapter addresses unchanged.

Evidence: `build/bootp-client-20261120/` quiet/during/after/final-link PNGs,
discovery/assigned PNGs, client-155356.log, client-155656.log, stopped.txt.

This closes local simulated-client BOOTP discovery/reply and repeated-request
handling on this link. It does NOT close actual Keyence commissioning or the
TRENDnet link-flap problem. BOOTP traffic did not reproduce the failure here.
User compared the same short18-inch cable at the failing setup: direct DL-EN1
stays down; TRENDnet connection resumes the previous flapping. Cable replacement
alone did not resolve it. Same-cable PC success does not establish the cause:
peer and power arrangement also differ. Next bounded comparison is10Mbps HALF
through the switch, not directly to the100BASE-TX-only DL-EN1. Switch model is
still unknown. Actual Keyence commissioning remains pending.

## UI finding

User noticed repeated REPLY SENT status flicker. App alternated SENDING and
REPLY SENT on each retransmission. Version0.1.1 reserves SENDING for explicit
user assignment; automatic retries retain successful status, with actual
send/network errors still replacing it. Focused protocol/UI tests pass including
three retransmissions with no extra paint or changed pixels after success.
Native hybrid SRAM/XIP package after clearer same-IP/subnet errors validates:
107,984 bytes (same size as0.1.0), SHA256
F1BFDBE8E13F71D7F668CED363895567BF02BE558BB2C418B45C0E8374AE019B.
Stack entry7432 + helper192 + OS headroom8192 fits16384. Windows app DLL built.
No app ABI change. Subsequently installed and hash-verified when the Calc returned:
`/apps/bootp-assign.capp`, backup `build/bootp-client-20261120/bootp-before.capp`.
The later default10 firmware installation is recorded separately in
`ETHERNET_DEFAULT10_2026-11-20.md`. Artifact:build/apps-pico2w/packages/bootp-assign.capp.
