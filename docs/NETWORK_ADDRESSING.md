# Wi-Fi and Ethernet address settings

2026-11-20 follow-up: delayed-reply lease timing is corrected and the actual
resident Ethernet backend has focused host lifecycle coverage. That correction
was installed in everyday FF0AB3EA; later image identity and sizes are maintained
in [EVERYDAY_FIRMWARE.md](EVERYDAY_FIRMWARE.md). SMB/printing and the saved static
shop configuration are retained.
Physical initial DHCP acquisition and SSH traffic passed on 2026-11-20:
the user reported address 192.168.2.20 within the router's DHCP pool and
successful SSH during the away-from-PC Ethernet test. Physical T1 renewal also
passed against the isolated PC server below (150 seconds, confirmed ACK and
Renewals1 on the actual LCD/user report). Physical expiry/rebinding and an
active-stream renewal check remain separate; see
[evidence and remaining checks](../proofs/DHCP_LIFECYCLE_2026-11-20.md).

2026-11-19 implementation, standard Pico 2 W everyday profile.

## User workflow

- **F5 → WI-FI → select a saved network → Edit → IP settings**.
  Automatic (DHCP) is the default for each new network. Uncheck it to enter
  IP address, subnet mask, gateway and DNS. Save the address draft, then Save
  the network. Escape cancels the address draft without changing the network.
  Each of the eight profiles owns its own address settings. Changing a
  different profile preserves the current connection; changing the connected
  profile's address settings reconnects that profile.
- **F5 → ETHERNET** opens the same DHCP/static editor for W5500. Save persists
  and applies the setting while no foreground app is open. The main Settings
  row reports NO LINK, DHCP WAITING, the acquired/static address, or a module
  error. An absent accessory does not prevent saving settings for later use.
- Tab/Alt+Tab navigate; fields accept typing immediately. Enter advances;
  Save commits. Backspace only edits. The shared Form painter repaints changed
  controls, not the screen. Disabled DHCP fields retain the saved static values.
- Static IPv4 settings accept contiguous /1 through /30 masks and usable host
  addresses. A nonzero gateway must be another host in that subnet. Gateway
  and DNS may be `0.0.0.0` for an isolated network. The editor validates syntax
  and subnet consistency; it cannot reserve a manually chosen address.

## Observing an Ethernet lease

**Link diagnostics:** F5 → ETHERNET → F2 opens a read-only physical-link page;
the Lease status page also has a Link details button. It shows decoded link,
raw chip/PHY/mode bytes, network-register agreement, observed link changes,
read-error count and OS-requested reset counts (H=pin, S=software). Counters are
volatile since boot. Sampling is once/second, not an exhaustive event trace.
Only changed values repaint. Viewing it neither saves nor resets/reconfigures
Ethernet. Settings distinguishes chip read/identity/config errors and bus
contention from a successfully read NO LINK. See
[observer evidence and limits](../proofs/ETHERNET_LINK_OBSERVER_2026-11-20.md).

The resident W5500 default is **10Mbps HALF**, selected explicitly for both
static and DHCP initialization. This is a general policy, not switch/vendor
detection. It follows user-confirmed stable TRENDnet link, DL-EN1 BOOTP assignment
and TCP M0 exchange where AUTO/100Mbps failed. That is a working mode, not proof
of the underlying failure's cause. Wi-Fi and saved IP/subnet/gateway/DNS are unchanged.

The Link details page also offers a **temporary link-mode test**: F3 stages
AUTO/100Mbps HALF/10Mbps HALF; Enter explicitly reconnects, Escape cancels the
choice. Ordinary viewing remains read-only. Mode changes retain saved IP settings
and restart any DHCP lease. Save or normal OS startup restores10Mbps HALF;
the temporary choice is not persisted. AUTO explicitly enables all-capability
negotiation. P counts initialization and explicit mode-change PHY resets in
addition to H/S. See [test procedure and evidence](../proofs/ETHERNET_LINK_MODES_2026-11-20.md).

From **F5 → ETHERNET**, press **F1** or select **Lease status**. This read-only
page uses the live saved configuration, not unsaved editor fields. It shows the
connection/address, lease length, lease time left, time until renewal, confirmed
renewal count and DHCP state. Times are `days HH:MM:SS`, rounded up to the next
second; only changed value regions repaint. Escape returns to the untouched
address draft. Opening/closing the page does not save, reconnect or force renewal.

The count increases only for an accepted ACK during renewal or rebinding. The
initial grant, retransmissions, duplicate/invalid replies and NAK do not increase
it. Counters reset on reboot, link disconnect/reconnect, reinitialization (such as
Save), or backend shutdown/error. They are volatile and do not write to SD/flash.
During an active renewal, Renew in shows IN PROGRESS. Without a valid lease the
durations show `--`; static configuration shows STATIC ADDRESS and no counter.

For physical acceptance away from the PC, leave the Calc powered and Ethernet
connected, with Wi-Fi disabled. Open this page, note Renewals, and let Renew in
reach zero. A confirmed renewal increases Renewals and refreshes Lease left and
Renew in. Check SSH still works afterward. Avoid Save or restarting during the
wait, because that restarts acquisition. If the wait is long, report the displayed
duration and defer it; the page is instrumentation, not proof of router renewal.

## Temporary isolated PC DHCP test

The user authorized a temporary server on the direct USB Ethernet adapter on
2026-11-20. `scripts/dhcp-test-host.ps1` runs as Windows administrator, checks
the approved Ethernet 2 adapter (F8-E4-3B-6C-F7-E3) and its existing
192.168.50.1/24 address, and compiles/starts the bounded standalone C# helper
using Windows' existing .NET Framework compiler. It does not change
adapter addresses, routes, DNS, Internet Connection Sharing, or the CMM adapter.
Only the Calc MAC 26:19:CF:68:2D:0D may receive 192.168.50.2/24. Grants last
300 seconds, with T1=150 and T2=262 seconds; no gateway or DNS is advertised.

The host helper installs temporary program/adapter/UDP-port firewall rules,
including an outbound block for its DHCP server on other present adapters.
It removes its own rules on normal completion/error and stops after 45 minutes.
Create `build/dhcp-server-20261120/stop` to stop earlier; wait for cleanup before
removing that stop file and starting another session. Do not forcibly terminate
the host: that may bypass cleanup. `running.json` identifies its PID and exact
rule names. Inspect/remove only those rules if a process crash prevents cleanup.
Protocol-only checks: `scripts/dhcp-test-server.ps1 -SelfTest`.

Current setup evidence is in `build/dhcp-server-20261120/`. A server READY line
does not establish acquisition or renewal: require matching OFFER/ACK exchanges
and the Calc's lease page. Initial inspection found FINDING SERVER despite a
100 Mbps link; a scoped packet capture confirms the Calc's DHCP broadcast reaches
the PC adapter with valid IPv4/UDP checksums. Existing Public-profile inbound
PowerShell block rules overrode the first helper's allow rule. The standalone
executable has its own scoped rules; the existing block rules are preserved.
No firmware change or renewal acceptance is implied by host setup alone.

The controlled test subsequently passed: initial ACK at17:32:08Z, unicast
renewal ACK at17:34:38Z, actual LCD BOUND/.50.2/Renewals1 with refreshed timers,
and user confirmation. See [physical proof](../proofs/DHCP_PC_SERVER_2026-11-20.md).

The user then requested removal: server stopped, generated executable removed,
and administrator verification confirms no temporary rules, UDP67 listener,
helper process or packet-capture filters remain. Original Ethernet2 .50.1/24
and existing PowerShell blocks are intact. Source/proofs remain in the project;
the helper is not running or installed as a Windows service.

## Persistence and ownership

Wi-Fi catalog v2 is 1008 bytes with eight 120-byte records and SHA256 integrity.
Each record extends SSID/password with DHCP flag, IPv4, mask, gateway and DNS.
Validated v1 catalogs migrate explicitly to DHCP per profile and are atomically
saved as v2. Corrupt/unknown versions fail closed rather than resetting saved
credentials. The emulator reads the same format and editor; Windows continues
to own its actual network configuration.

The Wi-Fi maintenance task applies DHCP stop/start, interface addresses and DNS
under the radio/lwIP lock. Address changes participate in the active-profile
comparison, so saving a changed static configuration cannot silently keep the
old address. DNS state is cleared when switching networks. Saved passwords
and settings remain outside the USB/app filesystem allowlists.

Ethernet uses the existing optional `/shared/wired.cfg`, now with `mode=dhcp`
or `mode=static`, `ipv4`, `subnet`, `gateway`, and optional `dns`. Settings saves
use synced atomic replacement and startup recovery. Existing static files
without DNS remain valid; the user's shop address is preserved. A DHCP file may
retain static values for the editor but those values are never used as an
automatic fallback if DHCP fails. Missing/invalid configuration does not probe
the module until an explicit valid save.

## Ethernet DHCP implementation

The bounded client follows [RFC 2131](https://www.rfc-editor.org/rfc/rfc2131)
over the [W5500 UDP interface](https://docs.wiznet.io/Product/Chip/Ethernet/W5500/Application/udp).
It implements Discover/Offer/Request/Ack, selected-server validation, transaction
and hardware-address matching, bounded options (including overloaded file/name
fields), retries, NAK, T1 renewal, T2 rebinding and expiry. DHCP packets use a
576-byte temporary scratch buffer; malformed/oversized datagrams are discarded.

Lease deadlines start at the first successfully submitted DHCPREQUEST in the
transaction, not ACK arrival. Retrying the same xid retains that earlier time;
transport backpressure does not start it. Expired grants and ACKs before the
request was submitted are rejected. A delayed poll that skips T1 still creates
a fresh transaction before broadcasting at T2.

Socket 7 owns 2 KiB RX/TX for DHCP. ABI0.22 reserves socket6 with 2 KiB RX/TX
for app UDP, and socket0 has 8 KiB RX/TX in both DHCP and static mode.
See [BOOTP and USB keyboard](BOOTP_AND_USB_KEYBOARD.md). These are W5500 on-chip
buffers, not RP2350 SRAM. Lease renewal with unchanged network addresses does
not reset the foreground TCP socket. Expiry/link loss revokes the address and
closes the stream; acquisition never silently replays an app's old connection.
An unrecoverable SPI error fails closed and is visible in Settings; Save or
restart retries initialization. DNS from Ethernet is stored with the lease;
the existing app TCP API still takes numeric IPv4 addresses, not hostnames.

Polling occurs in the shell and foreground service yield/TCP calls, serialized
on their existing owner. It does not add an SPI worker racing the application.
A CPU-stalled app remains subject to the existing watchdog. TCP now chooses
its provider at each connection open, rather than at app launch. If DHCP is
still waiting, Automatic uses Wi-Fi; after an Ethernet address arrives, the
next explicit connection can use Ethernet without restarting the app.
Wi-Fi-owned printing/SMB/NTP do not become Ethernet services.

## TCP route selection

**F5 → TCP ROUTE** cycles with Left/Right or Enter:

- **ETH THEN WI-FI** (Automatic, default): try configured, linked Ethernet first;
  if its initial TCP connection fails or times out, close it and try the same
  numeric IPv4/port on Wi-Fi. Missing Ethernet link/address skips directly to Wi-Fi.
- **ETHERNET ONLY**: never try Wi-Fi. Useful for isolated machine networks where
  the same private address may mean a different device on wireless.
- **WI-FI ONLY**: ignore Ethernet for new app TCP connections.

The preference is OS-owned and sampled for every new connection, including
reconnects inside SSH/TCP Terminal. Existing apps need no replacement package.
It is not IP forwarding, bridging, DNS routing or a reconnecting session service.
BOOTP stays explicitly Ethernet UDP; printing, SMB and NTP stay Wi-Fi-owned.

When both providers are available, Ethernet receives half the requested timeout,
capped at 2,000 ms, and Wi-Fi receives the remaining original budget. The
minimum backend attempt is 100 ms; a request below 200 ms may leave no fallback
budget. Apps must continue polling/yielding. A failed cleanup or uncertain
handshake state fails closed instead of starting a second socket. W5500 keeps
a handshake-observed latch, including connection/close events between polls.
After establishment, peer close, exchanged bytes or SSH authentication failure,
there is no automatic fallback and no command replay. Close and explicitly
reconnect to try again. Wi-Fi must already be configured/connected; this policy
does not join a different saved Wi-Fi network on behalf of an app.

Persistence: `/picoos/settings.bin` remains 512 bytes, now POS0 version3; byte314
stores route 0/1/2, byte315 stores LCD PWM16..240 in steps of16, and bytes316..511
are reserved zero. Versions1/2 explicitly migrate with LCD default32; version1
also defaults the TCP route to Automatic. All existing preferences, favorites
and recents are preserved; the next ordinary settings save writes version3.
Obsolete version0 is rejected. The simulator exposes the saved choice for UI development,
but actual Windows sockets still use Windows routing.

Build/verification and physical acceptance status:
[2026-11-20 fallback proof](../proofs/TCP_FALLBACK_2026-11-20.md).

## Verification and remaining acceptance

2026-11-20 isolated-static audit: exact192.168.1.237/24 with gateway/DNS zero
passes editor save, saved-format parsing and real backend/PIO-wire tests after
DHCP, including BOOTP receive/reply and simulated elapsed deadlines with no
unexpected reset/register rewrite. The user's physical link flapping through
a switch remains unresolved; do not equate this host pass with hardware proof.
See [static audit](../proofs/STATIC_ETHERNET_AUDIT_2026-11-20.md).

Targeted host tests cover per-profile persistence/migration, invalid masks and
gateways, masked credentials, immediate editing/partial redraw, DHCP acquisition,
foreign/truncated replies, selected-server ACK validation, renewal/rebinding,
expiry/NAK and actual W5500 UDP ring wrap/discard. Existing TCP/backend lifecycle
tests pass. Standard firmware and Windows emulator build successfully.

The DHCP-correction image BIN was 1,156,676 bytes; engineering budget remains
1,136 KiB and hard firmware boundary is 1,152 KiB. Its initial libc headroom was
49,840 bytes, above the unchanged 48 KiB gate. Current artifact metrics are in
EVERYDAY_FIRMWARE.md. File exchange and printing are
now enabled; PSRAM sharing remains gated. No app ABI change, flash-slot
migration, new dependency or Plus build for the DHCP correction.

Actual Calc LCD captures verify both editors, cancel/field enable behavior and
saved Wi-Fi DHCP reconnection at 192.168.2.17. Existing Ethernet static .237 is
preserved; saving through the actual Ethernet editor and USB readback verifies
the resulting 84-byte configuration (including DNS=0.0.0.0). No physical link is
present. USB evidence: build/ip-settings-device.log
and build/ip-settings-*.png. No claim of human flicker acceptance from stills.

Follow-up on 2026-11-19: actual Wi-Fi static configuration at the Calc's own
current DHCP lease address .17 connects and answers three initial ICMP probes.
The saved static fields are retained across restart; two of three subsequent
probes answer (first times out). Switching back to DHCP reconnects. This is
local IPv4/static persistence evidence, not proof of DNS or internet reachability.
Ethernet DHCP mode saves, survives a confirmed BOOTSEL/application restart and
initializes backend0 with link down. Restoring static .237 through the editor
produces the original configuration byte-for-byte (SHA256 fa770161...).

Testing exposed and fixed two Wi-Fi issues: pending/off/error state must take
precedence over a lingering interface address in the status text; changing an
active network's addressing must reconnect that network even when another
profile is preferred for startup. The actual NetworkTime host harness now
models DHCP/netif/DNS operations and verifies locked application, per-profile
independence, static-to-DHCP clearing and these failing-before regressions.
Clock/network and raw Wi-Fi transport suites pass. Evidence: build/ip-acceptance-*.
The corrected image's actual LCD shows WI-FI OFF when disabled and CONNECTED
192.168.2.17 after re-enable; returned to root launcher with Wi-Fi DHCP enabled
and Ethernet static .237. UF2 SHA256
5420377CD96EE32E97546FA45B6D6D700261031E0732A82B0BA05ADBB2B40E21.

Initial Ethernet DHCP acquisition/SSH and controlled T1 renewal are accepted above. Physical expiry/rebinding, DNS/static
routing, and successful joins at a second real Wi-Fi network remain separate
checks. The user is home; the LAN cable cannot reach the PC, so do not request
dual USB plus normal LAN. Plan a later battery-only human check away from the
PC, or the explicitly authorized isolated PC server above. Its temporary firewall
rules do not change adapter addressing or the production network configuration.
