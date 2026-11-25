# Controlled physical Ethernet DHCP renewal — 2026-11-20

Target: actual PicoCalc, standard Pico 2 W, factory keyboard controller,
everyday DD602794 (unchanged). W5500 directly connected to this PC's Ethernet 2
USB adapter; both Calc USB cables connected, batteries removed.

## Setup and correction

The user explicitly authorized temporary PC DHCP service. Ethernet 2 already
had192.168.50.1/24. Its address, other adapters, CMM networking, DNS and routes
were not changed. No Windows service or Internet Connection Sharing installed.

New scripts/dhcp-test-host.ps1 and dhcp-test-server.ps1/.cs implement a bounded
fixture for interface12 and Calc MAC26:19:CF:68:2D:0D only, offering192.168.50.2/24.
Lease300s, renewal150s, rebinding262s; no gateway/DNS. The host wrapper installs
three temporary program/port/adapter-scoped firewall rules, including outbound
isolation from other present adapters. It cleans up on completion/error and
the server ends after45 minutes or when the workspace stop marker appears.

The initial in-process PowerShell server received no packets. Captures verified
DHCP requests arriving at the adapter/TCPIP with valid IPv4 and UDP checksums.
Existing Public-profile inbound PowerShell block rules override allow rules.
Those blocks were preserved. Compiling a standalone helper with the existing
Windows .NET Framework compiler and scoping the temporary rules to its executable
resolved delivery. No Calc firmware change was necessary.

## Observed result

- 17:32:08.650Z: initial DHCP ACK, xid505D3814, address192.168.50.2.
- Actual LCD: AUTO192.168.50.2, five-minute lease, Renewals0, BOUND.
- 17:34:38.718Z: unicast DHCPREQUEST from192.168.50.2:68 to192.168.50.1:67,
  new xid505D3815; server sends renewal ACK back to192.168.50.2:68.
- Actual LCD: same address, BOUND, Renewals1; remaining lease4:43 and renew2:13
  at screenshot time. User independently reported one renewal.
- Initial broadcasts reach both Windows receive bindings and generate duplicate
  OFFER/ACK logs; the Calc counts initial grants as zero. The renewal is one
  unicast transaction, about150 seconds after initial acquisition.

Physical T1 renewal passes. Expiry/rebinding and a foreground TCP stream spanning
renewal were not exercised here; do not count those as passed. Existing router
DHCP/SSH acceptance and host lifecycle tests remain valid and need no repeat.

## Evidence and remaining PC state

`build/dhcp-server-20261120/` contains server.log, lease-bound.png,
lease-renewed.png, device.log, scoped packet captures/hex text and firewall
inspection. Protocol-only self-tests and helper build passed. No firmware/app
build, flash write, SD write, printer output or injected device key occurred.

Final wrapper PID3712 / server PID15628 began17:31:40Z. Automatic stop is
18:16:40Z (13:16 Eastern). Stop early by creating
`build/dhcp-server-20261120/stop`; wrapper removes only its three named rules.
Do not kill the wrapper/child to stop normally. Check running.json/stopped.txt
timestamps and server.log: old failure.txt is retained from an earlier failed
rule setup, not evidence that the current session failed.

## Cleanup requested and completed

The user subsequently requested removal of the temporary Windows DHCP server.
Created its stop marker; server stopped17:38:58Z and wrapper cleanup completed
17:39:00Z. An elevated verification at17:47:51Z confirms zero temporary firewall
rules, zero UDP67 listeners, zero helper processes, no active packet capture or
capture filters. Original PowerShell block rules remain enabled; Ethernet2 still
has its pre-test192.168.50.1/24 configuration. No installed service, ICS or route
changes required reversal. Removed the generated picoos-dhcp-test.exe; retained
source/logs/proofs for reproducibility. The stop marker remains to prevent an
accidental test restart. Evidence: cleanup-verified.json in the same build folder.
