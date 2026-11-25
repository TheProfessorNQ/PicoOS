# General 10 Mbps half-duplex default — 2026-11-20

## Decision and behavior

User accepted stable10Mbps HALF at the TRENDnet switch, actual DL-EN1 BOOTP
assignment and TCP Terminal M0 response after correcting the Calc's subnet.
They requested10Mbps as the standard policy. Full duplex was discussed but not
tested: forcing it disables negotiation and requires a matching peer to avoid
duplex mismatch. User declined that comparison; no vendor-specific policy.

Both static and DHCP W5500 initialization explicitly program10-half through
the existing PHY reset/readback sequence. Normal startup and Ethernet Save
restore that policy. Temporary AUTO and100-half remain available in Link details;
AUTO explicitly selects all-capability negotiation. Address settings, app ABI,
flash geometry and Wi-Fi behavior are unchanged. P now counts the expected
initial PHY reset as well as deliberate mode changes. No polling reset loop.

BOOTP0.1.1 retains REPLY SENT on automatic retransmissions rather than flashing
SENDING/REPLY SENT. Explicit assignments and real errors still update status.
Same-as-Calc address and different-subnet rejections now have specific messages.

## Verification and installation

- Three focused host suites pass0.36s: actual aligned backend lifecycle,
  DHCP/static backend, address/diagnostic UI. Static reinitialization afterAUTO
  and DHCP default both assert C0/40/C0; explicitAUTO asserts F8/78/F8.
- The fake chip was corrected to retain read-only PHY status bits when control
  bits are written. Its prior behavior incorrectly cleared carrier on bit0=0.
  This is a test-model correction, not a physical driver workaround.
- BOOTP protocol/UI suites pass, including repeated-request no-paint checks.
  Native107,984-byte package validates; entry7432+helper192+8192 headroom fits16KiB.
- Standard firmware build passes stack, flash safety, scratch SRAM and allocator
  guards. BIN1,155,620 bytes (-240), libc49,472 unchanged. No Plus build.
- Installed UF2 SHA256:
  `979C835640B2A042D891E2671C380091BADE7B90FEE9408C7A8DA9828DDBFC48`.
  Output:`outputs/PicoOS Everyday - Pico 2 W.uf2`.
- Full backup/load verification/readback succeeded. Managed flash from0x120000
  stayed SHA25631D3DD2098E6D899C616BD26C87C567E81B0B101459D873D1C223849896675E0.
  Evidence:`build/ethernet-mode-20261120/default10/`.
- Startup reports display/keyboard/radio/storage ready, wired backend0,
  boot_fault0,safe_mode=no. No repeat of the earlier black-screen power incident.
- User opened Link details without pressingF3 and confirmed Default:10Mbps HALF.
  Actual screenshot `build/bootp-client-20261120/default10-installed.png` shows
  DOWN (cable disconnected),04/C0/00,MATCH(bad0),changes0,errors0,H1/S1/P1.
  This accepts automatic startup programming, not additional connected traffic.
- BOOTP0.1.1 uploaded and verified at `/apps/bootp-assign.capp`, SHA256
  F1BFDBE8E13F71D7F668CED363895567BF02BE558BB2C418B45C0E8374AE019B.
  Old package backed up to `build/bootp-client-20261120/bootp-before.capp`.
  Prior45E2C85F UF2 preserved as `build/bootp-client-20261120/restore-45E2C85F.uf2`.

## Interruption and remaining limits

User stopped the chat after a stale “Implementing BOOTP errors” label and a
“Reconnecting1/5” notice. Device installation and physical readback had already
finished; only final documentation was incomplete. Resume checked local logs,
output hash and absence of active picotool/build/BOOTP/DHCP helpers, then finished
documentation without reflashing or reconnecting the device. No device-log
evidence establishes the cause of the chat reconnection notice.

AUTO/100Mbps link-failure root cause remains unresolved. WIZnet's55Mbps throughput
figure does not itself explain loss of the100Mbps physical link. No new/full
duplex, different switch, throughput, power-integrity or long-soak claim is made.
Do not repeat unrelated pin/defrag, SMB, printing or BOOTP acceptance for this
policy change. Further testing should target a new failure or a specific open gate.
