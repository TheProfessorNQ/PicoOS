# Ethernet link observer — 2026-11-20

Standard Pico 2 W, factory keyboard, everyday ABI0.22. Investigates intermittent
NO LINK/FIX and physical link-light drops at the Keyence/TRENDnet setup. The same
static192.168.1.237/24, gateway/DNS0 configuration has a steady link on the normal
network. User reports NF-8209 Pro CONT, both-end QC and port Flash checks passed.
These do not identify the cause; no speculative PHY mode change is made.

## Implemented observation

F5 → ETHERNET → F2 opens Link details; the existing Lease status page also has
a visible Link details button. F2 switches between the two read-only views.
Escape returns to the unchanged IP draft. Only changed values repaint.

- Physical link distinguishes DOWN, negotiated10/100/full/half, PHY held in
  reset, failed chip transfer, unexpected identity, and bus contention.
- Raw version / PHYCFGR / MR bytes appear in hexadecimal. Expected version04.
- Registers compares actual MAC/IP/mask/gateway with the backend's current
  intended configuration; a mismatch counter retains evidence after recovery.
- Link changes counts differences between consecutive successful observations.
  Read failures break continuity rather than creating an invented down/up pair.
- Read errors counts transport or identity failures, excluding bus contention.
- OS resets H counts actual firmware reset-pin assertions; S counts software
  reset requests. Counters saturate and survive backend reinitialization, but
  not a Pico reboot. They cannot count external reset/power events or a reset
  line disturbed outside the instrumented reset routine.

Sampling runs once/second through the existing foreground settings poll. Reads
are bracketed by existing expansion ownership. It reads only common0x00–0x12,
PHYCFGR0x2e and VERSIONR0x39; no interrupt acknowledgement, socket operation,
PHY write or reset. No extra task, SD telemetry or app ABI is introduced.
Snapshots are bounded observations, not a lossless trace. A valid version byte
is a plausibility check, not SPI CRC or proof that every returned bit is right.

Settings now separates BUS BUSY, CHIP READ ERROR, CHIP ID ERROR and CHIP CONFIG
LOST from NO LINK. The BOOTP app's older combined admission message is unchanged;
use this resident page to distinguish the failure before starting BOOTP.

WIZnet [register definitions](https://docs.wiznet.io/img/products/w5500/W5500_ds_v110e.pdf)
confirm PHY bit0 link, bit1 speed, bit2 duplex, bit7 active-low PHY reset;
the raw upper mode bits are retained for comparison rather than changed.

## Verification

Three focused host suites pass (0.41s): calc_w5500_dhcp_backend_tests,
calc_aligned_w5500_backend_tests and calc_wifi_profile_tests. Real backend/PIO
with simulated chip wires covers exact isolated config, true carrier loss/
recovery, invalid identity, address corruption, bus contention, persistent counts
and60 repeated observations. Common-register-write and hardware-reset counters
do not increase during diagnostics. Existing DHCP lifecycle tests still pass.
UI tests cover direct F2 entry, decoded/raw state, value-only repaint, unchanged
poll skipping, read failure and return without changing the IP draft.

Standard everyday cross-build passes all existing memory, stack, flash-lockout
and allocator guards. BIN1,153,460 (+4,904); initial libc49,492 (-116). No budget,
app binary, dependency, PHY policy, IP configuration or flash layout changes.
Evidence: build/ethernet-link-20261120/{host-build.log,host-tests.log,
firmware-build.log}. Prior everyday UF2 retained as restore-everyday.uf2 there.

Physical installation and baseline observations are recorded below. A host pass
does not resolve the reported link failure. Next: collect
the six visible rows while the same failing connection is attached; do not
restart a PC DHCP server or change unrelated network interfaces.

## Installed and baseline captured

Everyday UF2 E13B42B6E602B823DE92E99BA54837B2B1F78D5552E0A57D5F4282888518DEA3
installed with full4MiB before/after backup and verified load/readback. From
0x120000 onward unchanged SHA256
31D3DD2098E6D899C616BD26C87C567E81B0B101459D873D1C223849896675E0.
Startup: display/keyboard/SD/radio ready, fault0, safe_mode=no, everyday enabled;
wired backend0, link down. Promoted outputs/PicoOS Everyday - Pico 2 W.uf2.

User opened the new F2 page and reported good. Actual LCD capture link-baseline.png
shows DOWN; version04/PHYBA/MR00; MATCH(bad0); Link changes0; Read errors0;
OS resetsH1/S1. Labels/values fit. This is the disconnected baseline, not a
reproduction of failing-site link flapping. Serial client closed after capture.

## User reproduction and isolated PC settling

User observed roughly45 seconds on the TRENDnet switch:36 sampled link changes,
MATCH throughout, zero read errors, unchanged reset counters. Disconnected
snapshot was04/BA/00. User also reports the same behavior with a direct Keyence
connection earlier. This supplies physical evidence of PHY link changes without
observed configuration loss or OS reset requests; it does not establish the cause.

They then reproduced flapping on the isolated PC USB Ethernet adapter. Pico USB
was initially absent and later became available; no firmware was installed or
settings changed during this comparison. Windows Ethernet2 first reported
Disconnected/0bps, then15 consecutive samples at15:04:26–15:04:41 local reported
Up/100Mbps. User independently reported that this connection stabilized.
Actual Calc LCD pc-settled.png shows100Mbps FULL,04/BF/00,MATCH(bad0),25 link
changes,zero read errors,H1/S1. Counts differ from the earlier36 because this is
a separate powered session. This isolated PC setup has no temporary DHCP server
running; the previously removed server stays removed.

User observes that normal router-connected network is stable whereas isolated
switch/direct device/PC setups flap. Preserve this correlation. It is not yet
a router-dependency diagnosis: peer/port, traffic, power session and elapsed
settling time are not all controlled. The PC example demonstrates that an
isolated link can subsequently settle with the existing firmware. Proposed
temporary fixed-PHY comparison is on hold while observing the reproduced state;
no link-mode implementation or firmware change was made in this follow-up.
Only read-only PC adapter sampling and Calc screenshots were performed.

Evidence: pc-link-samples.csv,pc-flapping.log,pc-flapping.png (launcher),
pc-settled.png in build/ethernet-link-20261120. A controlled same-switch uplink
comparison may be useful later, but no shop-router/uplink disruption is authorized
by this note. Don't repeat cable tests or call the BOOTP handler the proven cause.

Follow-up LCD capture at15:07:33 local remains identical to15:05:54:100Mbps FULL,
link changes25,errors0,MATCH(bad0),H1/S1. Thus no sampled link transitions over
that99-second interval. Battery-to-USB power and restart occurred before these
PC observations, so elapsed negotiation time alone is not established as the
reason for stabilization. Source/firmware remains E13B42B6 unchanged.
