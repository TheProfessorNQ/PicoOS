# Temporary Ethernet PHY comparison — 2026-11-20

## Latest physical result

User reports fixed10Mbps HALF holds a stable link through the TRENDnet switch
and BOOTP Assign now discovers the actual DL-EN1. Fixed100-half did not resolve
the previous failure. This establishes a working link-mode workaround on that
setup, not its electrical/negotiation root cause. The same short18-inch cable
that passed PC BOOTP testing stayed down direct to DL-EN1 and flapped at the
switch before the10-half selection. Direct10Mbps is not a DL-EN1 acceptance
test; its published interface is100BASE-TX.

Actual target assignment accepted: user confirmed rejection was in the Calc
and its Ethernet subnet did not match the intended192.168.1.101/24 target.
After correcting that, BOOTP assignment succeeded and TCP Terminal M0 returned
data from the actual DL-EN1. Zero gateway/DNS were not the rejection cause.
BOOTP0.1.1 now distinguishes same-as-Calc IP and wrong-subnet rejection messages.

User requested10Mbps as standard, then correctly noted10Mbps FULL remains
untested. After the duplex explanation, user declined that comparison; no
switch-specific policy was wanted. Fixed10-full disables negotiation and an
automatic peer can selecthalf, so a meaningful test needs a matching peer.
General10-half default was subsequently implemented and installed as979C8356;
startup/Save now restores10-half. See `ETHERNET_DEFAULT10_2026-11-20.md`.
The historical procedure/results below describe the earlier45E2C85F image.

## Trigger and decision

The isolated TRENDnet connection did not simply settle: user observed40 link
changes after one minute, increasing to164 after a further timed three minutes.
They reported the Ethernet indicator never lighting during this run; another
switch port made no improvement. Earlier runs showed matching network registers,
zero read errors and unchanged OS reset counters. Those latter counters were not
separately re-reported for this timed run. Normal network was steady; isolated
PC adapter previously flapped then settled. No root cause is established.

Decision: provide an explicitly confirmed, volatile Settings-only PHY comparison.
Do not replace the default link policy, persist a speed setting, change IP values,
force full duplex against an automatically negotiating peer, or reconfigure the
PC/router. The user can compare modes on batteries at the failing switch.

## Operation

F5 → ETHERNET → F2 opens Link details. F3 or the visible Test mode button stages
the next mode: AUTO →100Mbps HALF →10Mbps HALF →AUTO. Enter confirms and reconnects;
F3 cycles the pending choice, Escape cancels it, and Backspace has no effect.
The confirmation explicitly says RECONNECT. Page opening and ordinary polling
remain read-only. Only changed controls/value regions repaint.

The backend retires old TCP/UDP handles and DHCP state, hard-resets/reinitializes
the W5500 with the same static IP or DHCP policy, then applies the chosen PHY
mode. A failed apply reports an error and does not claim the chosen mode applied.
Invalid enum values fail before resetting. Mode is not written to SD. Save in
the IP editor or normal PicoOS startup restores the hardware default; app exit
alone does not end the temporary mode. Selecting AUTO also restores that default.

Driver uses the WIZnet-documented PHYCFGR sequence: select software mode, assert
active-low PHY reset, release it, and verify control-bit readback. Fixed100-half
writes D0,50,D0; fixed10-half writes C0,40,C0. Read-only speed/duplex/link bits are
masked during verification. Hardware default retains PMODE pin selection.
P in OS resets counts explicit PHY resets separately from H reset-pin assertions
and S chip software-reset requests. Applying a fixed mode intentionally increases
H/S/P once; the subsequent observation should not continually increase them.

Reference: [W5500 datasheet, PHYCFGR](https://docs.wiznet.io/img/products/w5500/W5500_ds_v110e.pdf)
and [WIZnet PHY implementation](https://github.com/Wiznet/ioLibrary_Driver/blob/master/Ethernet/wizchip_conf.c).
These are hardware references; no upstream code or dependency was imported.

## Verification

Three focused host suites pass0.64s: actual backend/PIO fake wires, aligned
backend lifecycle, and Wi-Fi/address/UI tests. New cases cover fixed100/10 reset
sequence, exact isolated address retained, invalid-mode refusal without reset,
AUTO restoration without file changes, DHCP retaining its policy without an old
lease, explicit confirmation/cancel, Backspace, failure message and partial redraw.

Standard everyday cross-build passes stack, flash-lockout, scratch-SRAM and
allocator guards. BIN1,155,860 (+2,400); initial libc49,472 (-20). No memory/flash
limit, app ABI/package or dependency changes. Evidence lives in
build/ethernet-mode-20261120. Prior E13B42B6 preserved as restore-everyday.uf2.
Physical installation/readback and test-mode acceptance are recorded separately
below. No claim that fixed speed resolves the failing TRENDnet/Keyence link.

## Installation

User confirmed batteries removed and both USB cables connected before flashing.
UF2 SHA25645E2C85F456EEBAA9173327B286CDA63C8499EC617A3B573C6907AE91D05B2A1
loaded with full before/after flash backup, verified load and readback. Managed
region from0x120000 unchanged SHA256
31D3DD2098E6D899C616BD26C87C567E81B0B101459D873D1C223849896675E0.
First restart reports keyboard failed, SD mount fat3/not-ready, radio/display
ready, fault0 and no safe mode. Subsequent12-second observation still reports
SD not-ready. This is not a clean runtime acceptance. User asked to check
mainboard USB-C power and normal power-button state before further testing.
Prior output E13B42B6 is retained until startup is resolved; no test-mode command
has been issued on the physical W5500 yet.

Cold power cycle resolved startup: user disconnected both USB cables, restored
mainboard power before Pico USB, and confirmed normal operation. The exact
initial power/rail cause is not proven; a Pico-only restart had not recovered it.
User then applied fixed100-half through F5/Ethernet/F2/F3/Enter. Actual LCD
fixed100.png confirms04/D2/00 (software-selected100-half, link down), MATCH(bad0),
changes0/errors0,H2/S2/P1, and Test mode:100Mbps HALF. User clarified no Ethernet
link was present to drop during this local control check. Therefore this proves
physical register programming/UI, not link stability or Ethernet traffic.
Promoted the verified45E2C85F UF2 to outputs/PicoOS Everyday - Pico 2 W.uf2.
Serial clients closed; link details left open in temporary100-half mode.
Next: after switching to battery power (which restores AUTO), reapply100-half
at the failing TRENDnet switch and observe link/counter for about one minute.
Do not claim the Ethernet fault fixed until that actual comparison is reported.
