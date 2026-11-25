# Ethernet lease observer — 2026-11-20

Standard Pico 2 W, factory keyboard firmware, everyday ABI0.22. User already
confirmed router DHCP address192.168.2.20 and SSH traffic, but cannot inspect the
router lease duration. Added device-side observation; no forced renewal or
changed DHCP timing/policy, app ABI, package, network configuration or layout.

## Behavior

F5 → ETHERNET → F1, or the visible Lease status button, opens a read-only page.
It shows connection/address, lease length, remaining time, next renewal time,
confirmed renewals and DHCP state. Escape/Back returns to the untouched IP draft.
Viewing/closing does not save or reinitialize Ethernet. Only changed value labels
repaint; idle polls request no redraw. UI reads existing foreground-owned state,
without an extra SPI task or persistent telemetry writes.

The bounded snapshot uses actual request-based deadlines and rounds remaining
seconds upward. A valid renewal/rebinding ACK increments the saturating counter;
initial grants, attempts, invalid/duplicate replies and NAK do not. Stop/start,
link reconnect, reboot, reinitialization or backend error reset the counter.
In-progress renewal is explicit. Invalid/no lease has no stale countdown; static
settings show STATIC ADDRESS. Saving IP settings restarts addressing, so avoid
Save during renewal observation. Times use days HH:MM:SS.

## Verification

Three focused host suites pass:
- calc_dhcp_tests: delayed ACK countdowns, rounding, initial grant versus renewal,
  duplicate ACK rejection, expiry/stop clearing, existing packet/deadline cases.
- calc_w5500_dhcp_backend_tests: actual resident backend/UDP/PIO with fake wires
  exposes acquisition/renewal/rebinding status, preserves established streams
  on unchanged renewal, clears the live snapshot on link loss.
- calc_wifi_profile_tests: read-only page, actual durations, unchanged-poll skip,
  value-only redraw, loss clearing, Backspace behavior and Escape without saving;
  existing Wi-Fi/address editing tests remain green.

The first firmware attempt exceeded the engineering budget by540 bytes. Applied
size optimization to the human-paced address/lease UI, matching the existing
Wi-Fi form policy; no transport/display timing code or memory guard changed.
Final standard firmware passes all stack, scratch-SRAM, flash and allocator-lock
audits. BIN1,148,556 bytes (-8,616 from previous C7DFB99A); initial libc headroom
49,608 (-20). No Plus build or app rebuild was needed.

UF2 SHA-256:
`DD602794291F4EFFF0300983401DF822D96C5CA82CDDB73C5E9064E225100EA3`.
Installed with full flash backup/readback. From offset0x120000 onward, unchanged
SHA-256 `31D3DD2098E6D899C616BD26C87C567E81B0B101459D873D1C223849896675E0`.
Startup shows everyday services enabled, keyboard/display/SD/radio ready,
fault0 and no safe mode. Promoted outputs/PicoOS Everyday - Pico 2 W.uf2.
Previous C7DFB99A retained in build/dhcp-observer-20261120/restore-everyday.uf2.

User opened F5 → ETHERNET → F1 and reported “good.” Actual LCD capture verifies
NO LINK, blank durations, Renewals0, STOPPED and clear labels/button. Capture-only
firmware is retained; no test key injection enabled. Left the read-only page open
for the user, with all serial clients closed. No router renewal was observed yet;
next physical check is a confirmed counter increase with refreshed countdowns and
continued SSH on the user's Ethernet network, without this computer attached.

Evidence: build/dhcp-observer-20261120/{host-results.log,firmware-build.log,
installed/,before.png,installed-home.png,lease-page.png,device.log}.

Follow-up: [controlled physical T1 renewal](DHCP_PC_SERVER_2026-11-20.md) passed
with this unchanged firmware: real server ACK and actual LCD/user confirmation
show Renewals1 at150 seconds. This supersedes the pending-renewal statement
above; no active SSH stream or expiry/rebinding was tested in that follow-up.
