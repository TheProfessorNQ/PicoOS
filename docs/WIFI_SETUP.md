# Wi-Fi setup and saved networks

Open **F5 → WI-FI** from the launcher. PicoOS stores up to **eight** networks
on the SD card. Adding one never replaces another.

- **Add** scans for nearby networks. Choose a network and press Enter; its name
  is filled in and a protected network focuses the masked password field.
  Type the password, then choose **Save + connect**. Existing saved networks
  retain their password and are edited rather than duplicated.
- Scan results show up to 16 distinct names, strongest signal first, with dBm
  and OPEN/LOCK markers. Multiple access points with the same name collapse to
  the strongest result. A truncated list is identified. **Rescan** refreshes it.
- **Hidden/name** opens manual entry for hidden networks or other names not
  listed. Use Tab/Alt+Tab between fields; Enter advances. Choose **Save** to
  store without switching a healthy current connection, then Connect when wanted.
  Select **Open network** explicitly for a manual network without a password.
- Select a saved network and choose **Edit**, **Connect**, **Make preferred**,
  or **Forget**. Enter on the list also edits. Forget requires confirmation.
- The `*` identifies the preferred network. Startup tries it first, then cycles
  through other saved profiles if connection fails. A healthy connection stays
  active when another profile is manually saved or marked preferred. Connect explicitly
  requests the selected network; it does not change the startup preference.
- **Wi-Fi enabled** turns networking on/off without removing saved profiles.
- **Edit → IP settings** chooses DHCP or static IPv4 separately for each saved
  network. Static fields are address, subnet mask, gateway and DNS. Save the
  address draft, then Save the network. New and migrated profiles use DHCP.
  See [Network addressing](NETWORK_ADDRESSING.md) for validation and Ethernet.
- Escape cancels an unsaved form or returns to Settings. Backspace only edits.
  Editing a saved password preserves the real password, never the displayed mask.

SSID matching is case-sensitive, with a 32-byte limit. Protected networks use
8–63 printable ASCII password characters; open networks use an empty password.
This setup supports the existing personal-network radio backend, not enterprise
credentials or browser-based captive-portal login. A failed join has a 30-second
deadline; retries wait 2 seconds, increasing to a maximum of 30 seconds. The
launcher remains usable while connection attempts run in the background.
Scanning also runs in the background with a 30-second deadline. Escape leaves
the scan page immediately; the OS safely owns the remaining callback/results.
New joins/profile changes are rejected as busy while a scan owns the radio.
Normal scanning preserves an existing healthy link. WEP-only scan entries are
not supported; LOCK is a coarse security indication, not proof of WPA-personal
compatibility (the driver does not distinguish all enterprise/WPA3 variants).

After connecting, existing network time, TCP, SSH and enabled network services
use the selected Wi-Fi connection. No app API or package format changes are
required. Adding the first profile does not require a restart. Changing networks
can interrupt an active connection; setup is resident Settings, outside apps.

## Persistence and ownership

`/picoos/wifi.pwif` is a 1008-byte v2 checksummed catalog containing eight
fixed slots, count, preferred index and enabled flag. Saves use the existing
synced temporary-file/rename recovery mechanism. A failed save does not replace
the live catalog. An invalid file fails closed and is not silently overwritten.
Valid 848-byte v1 catalogs explicitly migrate to DHCP for each existing profile,
preserving credentials and preference, then save atomically as v2.
For recovery, back up the invalid file with an SD reader before removing it and
restarting; also remove legacy Wi-Fi credentials if they must not be reimported.

On first startup only when this file is absent, a valid existing `wifi.cfg`
network is imported and saved. An intentionally empty catalog remains empty;
deleting every profile does not resurrect the legacy network. Existing
`ntp_server` and legacy SMB import settings still come from `wifi.cfg` when
present. Deleting that old file no longer disables already saved Wi-Fi: use
the Wi-Fi enabled checkbox instead. Default NTP server is `pool.ntp.org`.

Passwords are masked on screen and withheld from status logs/screenshots, but
the SD catalog is not encrypted. It remains outside app-private filesystem
access and the USB maintenance transfer allowlist.

The shell owns persistent catalog changes and FAT access. A single atomic
mailbox publishes a completed save to the network-maintenance task, which owns
its working copy, joins, disconnects and time synchronization. A pending change
returns a visible busy response rather than overwriting another request.
Save + connect publishes one durable-save/selection command, avoiding a race
between separate Save and Connect requests. Scan state is lazily allocated and
owned by the resident network service; callbacks, result snapshots and phase
changes share the radio lock. The UI never supplies callback-owned memory.
The Settings form allocates its bounded controls only while open and uses the
shared Form partial-update painter. Ordinary typing/focus/status changes do not
clear the screen. The Windows emulator uses the same editor and separate local
profile storage; it continues using Windows networking and does not scan or
join Wi-Fi. Its Hidden/name option remains usable for editing sample profiles.

Validation evidence and remaining physical checks are recorded in
[WIFI_PROFILES_2026-11-19.md](../proofs/WIFI_PROFILES_2026-11-19.md).
