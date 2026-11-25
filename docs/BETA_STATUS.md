# PicoOS beta — standard Pico 2 W

On 2026-11-24 the user authorized everyday beta use instead of waiting for every
acceptance item to close. This is a release-stage decision, not a claim that all
features have passed physical testing. The initial-final compatibility rule stays
in force; the ABI and package format remain provisional.

## Baseline

The beta baseline was promoted unchanged; radio-startup, TCP suspend-read and
standby tick-accounting corrections are now installed. Active TCP sleep/wake/reconnect passed on both
Ethernet and Wi-Fi, with independently verified echoes and no reset:

- Pico UF2 SHA256: `FB8B6DB0930797C20D37F40966D87FE4F08A8DC0B1C106DFB0F9FC74B53504E1`.
- Standard Pico 2 W, ABI 0.28, flash layout 4, 1.5 MiB resident reservation.
- Controller build `53540111`, USB revision `0x0223`, 28 matching app packages.
- Resident image 1,313,772 bytes; initial libc headroom 49,176 bytes.
- Firmware: `outputs/PicoOS Beta - SMB Test Wake - 2026-11-24`.
- Unchanged matching apps: `outputs/PicoOS Beta - 2026-11-24/sdcard`.

No unlock flash, app retransmission, controller update, data reset or repeated
acceptance matrix is necessary on the user's already-updated device. Release
packaging preserves the original baseline; the separate corrective firmware
prevents maintenance from taking an uninitialized Wi-Fi lock and prevents reads
through a transport retired by sleep. No apps changed.

The subsequent anonymous-SMB correction is installed with clean startup. Blank
USER/PASSWORD/DOMAIN now select anonymous access; named accounts are unchanged.
Same-library server authentication passed on the PC; Calc-side TEST CONNECTION
is pending. See [anonymous SMB evidence](../proofs/SMB_ANONYMOUS_2026-11-24.md).

The first Calc Settings recheck failed: a separate Test Connection path bypassed
radio wake and anonymous authentication. Installed FB8B6DB0 now reuses the common
connection path; actual-method regression, build, flash verification and clean
startup pass. One Calc-side recheck remains pending.

## Available for beta use

Ordinary native apps have no fixture allowlist. Flash pins/defrag, SD files and
resources, Wi-Fi profiles, Ethernet addressing/DHCP, TCP routing/fallback, BOOTP,
printing, SMB, USB transfers/screenshots, USB keyboard/mouse, RTC, suspend and
explicit shutdown are available. The everyday image also includes app-defined
Bluetooth GATT, Bluetooth HID output, GATT client, external HID input and RFCOMM
services; real-counterpart interoperability remains incompletely tested.

Existing saved preferences still apply. Enable Bluetooth in Settings when wanted;
radios remain demand-driven. GPIO/ADC is available through the explicit GPIO
header mode on restart. Beta does not change the selected accessory or energize
every interface at once. Screenshots remain enabled; remote test keystrokes remain
excluded from the normal build.

Package validation, safe mode after a fault, resource limits, pin ownership,
checked cleanup and update recovery remain mandatory runtime protections.

## Beta backlog, not everyday-use admission gates

- Battery-only sleep assertion regression CLOSED on73D2476B: user passed the
  requested60second launcher sleep/wake recheck, with normal controller identity
  instead of a fault in Diagnostics. This does not measure standby consumption.
- Investigate battery percentage reliability after removal/reinsertion (user
  observed77% to1% while cells were off-device). Raw PMU SOC/voltage/validity
  evidence is needed; percentage changes alone cannot quantify standby drain.
- Measure actual standby drain/current. Active TCP wake/reconnect on both routes
  passed; this does not measure power consumption.
- Exercise remaining network scenarios: second real saved Wi-Fi network,
  configured Ethernet DNS/gateway, DHCP loss/rebinding and stream renewal.
- Capture any recurrence of the home-printer discovery restart. One later scan
  passed; that does not establish the cause. Confirm safe-mode launcher rendering
  if that state is encountered again.
- Longer defined workloads/outage observations and Bluetooth counterpart tests.
- Storage interruption testing only with backups and suitable hardware conditions.
  Controller interrupted-update recovery has already passed and is not reopened.

Report failures encountered in normal use; group targeted follow-up checks around
an actual affected feature. Do not turn this backlog into another prerequisite
matrix or repeat accepted pin/defrag, controls, RTC, controller or USB tests.

## Separate implementation/hardware work

Shared mainboard PSRAM/W5500 passed the full8MiB/two-pattern retention and paired
65537-byte payload checks on2026-11-24; both endpoints and cleanup passed. See
[physical evidence](../proofs/SHARED_PSRAM_W5500_2026-11-24.md). It remains a
restricted service, not yet an ordinary enabled memory owner. Generic I2C/SPI endpoints lack an admitted physical
profile; unreviewed STM32 header pins remain unavailable. Beta promotion does not
invent those profiles or remove electrical ownership checks. Existing working
W5500 remains at the accepted 10 Mbps half-duplex default; AUTO/100 Mbps link
instability is unresolved. Plus-board work, Universal Remote, IR and RS-232 remain
deferred under prior user direction.

## Build and evidence

Use `scripts/everyday-firmware.ps1` for subsequent everyday beta candidates. Its
existing storage/capture/controller-update/Bluetooth-data switches already enable
the services above. Diagnostic build options remain available to developers;
their names do not impose an app allowlist on the everyday profile.

The initial promotion made no executable changes. The later radio-startup fix
has a reproduced/passing regression and installed/readback evidence in the shared
proof. Reuse prior unaffected installed-build evidence:
[mouse mode](../proofs/MOUSE_MODE_2026-11-24.md),
[USB recognition](../proofs/USB_ENUMERATION_2026-11-24.md), and
[standby limits](../proofs/STANDBY_2026-11-24.md).
The beta package manifest is checked against the accepted source release before
publication, including all 28 packages and the UF2.
