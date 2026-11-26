# Radio demand and idle policy

Launch-time demand is opt-in through the package manifest. During normal launch
the loader begins preparing the interface from the catalog header before package
verification and placement, and reconciles it with the validated package before
entry. Restricted test fixtures start only after admission. With automatic TCP
routing, a ready, linked W5500 takes priority; otherwise the loader requests
Wi-Fi association. Wi-Fi-only skips the wired probe and Ethernet-only keeps
Wi-Fi asleep unless some other owner needs it. Explicit Ethernet demand advances
the configured port's existing DHCP work or checks its static link. It never
resets the module, takes GPIO ownership, or invents an address.

Launch demand holds a Wi-Fi lease or requests Bluetooth controller power while
the app is open. Bluetooth enable and standby preferences still apply. Apps
choose when to open sockets, listen for BOOTP, discover peers, advertise, or
pair. Exit and failed launch release their demand through the normal idle policy.

2026-11-24 standby override: a short-Power suspend temporarily inhibits Wi-Fi
station/NTP and Bluetooth demand even when a paused app retains service leases.
The active network worker finishes before socket cleanup. TCP/SMB connections
are retired, no data is replayed, and Bluetooth profiles receive cleanup before
radio-off. Wake restores permission; explicit app activity can reconnect.
W5500 PHY power-down is independent of wireless policy; wake restores its saved
mode and acquires a new DHCP lease. See SUSPEND_SERVICE.md for quiescence,
USB-connected fallback and pending physical/power checks.

Decision, 2026-11-21: enabled means available for use, not permanently connected.
The prior Wi-Fi implementation kept reconnecting indefinitely; the gated
Bluetooth manager powered its controller at initialization. These are replaced
by resident ownership of demand. No app manages CYW43 or BTstack directly.

Wi-Fi maintenance owns station changes. Startup gets a 60-second time-sync
window; success releases that demand. Another bounded window is scheduled six
hours later. A service lease keeps Wi-Fi available through association and the
entire operation/session. The last release allows a 15-second idle grace period
before leaving the network and disabling the station. Failed startup joins do
not keep the radio retrying forever without demand. Nearby-network scans and
explicit profile connect/reconnect operations also wake it. Settings displays
`IDLE - CONNECTS WHEN NEEDED` rather than pretending to be connecting.

TCP opens retain an asynchronous CONNECTING handle while Wi-Fi joins, within
the caller's original timeout. Ethernet-first routing therefore wakes Wi-Fi
only when it actually tries the Wi-Fi route. Established connections never
migrate or replay. Printer connections also wait asynchronously; printer
discovery and SMB use cancellable worker waits. Their leases survive until
sockets/jobs close. Releasing one owner cannot shut down another owner's work.

Bluetooth initialization registers the resident stack without powering the
controller. A profile/scan/pairing request starts it; asynchronous startup returns
busy to app opens, which may retry while yielding. Scan/pair requests are queued
through startup. Active profiles, links and pairing/scanning retain power.
After 15 idle seconds the manager requests controller power-off. Demand arriving
during power-off waits for the OFF event and then restarts; unexpected loss is
still reported as a fault. The coordinated candidate has a saved F5/Bluetooth enable preference (off by
default), explicit host pairing, app-defined GATT and public HID. Foreground
service yields also poll idle/release deadlines; an open non-Bluetooth app does
not indefinitely prevent idle handling. Physical acceptance remains pending.

Wi-Fi station shutdown does not deinitialize the shared CYW43 chip or stop
Bluetooth. Bluetooth power-off does not disable Wi-Fi. These are software
lifetime policies, not a claim that the whole board reaches a measured sleep
current. Battery-current and real association/coexistence behavior need hardware
measurement. First-use network operations may take several seconds to join;
they remain subject to timeout/cancellation rather than promising instant access.
