# Everyday standard Pico 2 W beta

Current stage: user-authorized beta, 2026-11-24. See [Beta status](BETA_STATUS.md)
for the authoritative feature inventory and remaining backlog.

The initial beta SHA72C8B76D is preserved in `outputs/PicoOS Beta - 2026-11-24`.
Installed firmware is now SHACDB2A0AA, the verified unavailable-radio startup fix
in `outputs/PicoOS Beta - Radio Startup Fix - 2026-11-24` (full hash in Beta status).
ABI0.28/layout4, controller53540111 and all28 matching apps remain unchanged.
No data reset, controller update or repeat acceptance matrix is needed.

Build subsequent candidates with `scripts/everyday-firmware.ps1`. It uses
`firmware/profiles/everyday.hpp` and includes storage, screenshots, controller
maintenance and Bluetooth services. Ordinary app admission has no fixture
allowlist. Saved permissions, on-demand radios, package validation, safe mode,
resource ownership and recovery remain enforced. Remote test input is not enabled
in the ordinary build. Shared PSRAM/generic bus physical profiles remain separate
hardware work. The bare bring-up build is not the everyday release command.

## Historical network/build notes

The following dated notes preserve earlier evidence. Old hashes, ABI versions,
installation-pending statements and admission gates are superseded by Beta status.
## Network behavior

- Saved Wi-Fi networks, scanning, clock synchronization and Wi-Fi TCP remain.
- F5 → WI-FI → Edit → IP settings chooses DHCP/static per saved network.
- F5 → ETHERNET chooses DHCP/static for W5500, saved in `/shared/wired.cfg`.
  Missing or invalid configuration does not
  initialize the accessory. Current user-approved shop settings:
  IP `192.168.2.237`, subnet `255.255.255.0`, gateway `192.168.2.1`.
- Prepared fallback build: F5 → TCP ROUTE chooses ETH THEN WI-FI (default),
  ETHERNET ONLY or WI-FI ONLY. Each TCP connection open reevaluates the route.
  Automatic tries linked/configured Ethernet, then Wi-Fi if initial connection
  fails; the original timeout is shared. A live link alone does not prove reachability.
- Established sockets never move interfaces or replay commands. Explicitly
  disconnect/reconnect to choose again; the app need not be restarted.
  Failed attempt cleanup must succeed before a second provider opens.
  See [routing policy](NETWORK_ADDRESSING.md#tcp-route-selection).
- Connect Ethernet and allow its link to settle before opening an app intended
  to use Ethernet. This IP configuration applies to the shop LAN, not arbitrary
  home networks. DHCP is implemented; select Automatic in Ethernet settings
  for other DHCP-capable networks, and wait for an address before launching.
  Physical Ethernet DHCP acquisition and SSH passed on 2026-11-20 with
  address192.168.2.20; controlled physical T1 renewal also passed that day
  using the isolated PC server (150 seconds, confirmed Renewals1).
  See [Network addressing](NETWORK_ADDRESSING.md).

As of2026-11-20, Wi-Fi printing and SD/SMB import/export are enabled in everyday
F959C76A. Saved printers and shares are available through Settings, and apps
receive the existing print/export/import APIs. SMB uses bounded directory
replies and sequential continuation; the complete actual-device matrix passes
with independent PC verification. Native picker export/import and captured
reference printing also pass on the final everyday image. Other NAS and
physical media/power-loss scenarios remain separate acceptance.
PSRAM sharing remains disabled; this does not declare the whole project ready.
Bluetooth's existing gate is unchanged. USB file transfer and screenshots remain
available. Remote test input is excluded from the default image; use the explicit
`scripts/everyday-firmware.ps1 -RemoteInputForTesting` variant when required.
The client queries capabilities before sending any keys. This does not disable
the USB Keyboard app's output to the PC. See [capture service](REMOTE_UI_TEST.md).
The BOOTP/keyboard update introduces
ABI0.22 and requires matching rebuilt packages; the installed SD apps have been
updated together. See [BOOTP and wired keyboard](BOOTP_AND_USB_KEYBOARD.md).

Verification for this promotion is deliberately bounded: two targeted host
suites (TCP ownership/cleanup and actual W5500 adapter lifecycle), the standard
firmware build with stack/flash checks, installation/readback with app flash
preserved, and actual startup/route observation. The subsequent addressing
update passes five focused suites, standard firmware/emulator builds, saved
Wi-Fi reconnection and actual editor checks. Long soaks, physical Ethernet DHCP
and concurrent PSRAM tests remain separate acceptance checks.

Latest prepared output UF2 SHA256 (2026-11-21 RTC, checked cleanup, printer fault phases plus prior updates,
**not installed**):
`CFC4F738BAB4F079371758F79183891C2CCA33F25FD45FB85378B8D137467632`.
BIN1,167,308 bytes (+5,104 over35497D7E); initial libc headroom49,208 (-32).
Engineering budget1,140KiB; hard journal boundary1,152KiB unchanged. App/cache
layout is unchanged. USB cleanup failure now blocks CLOSE/CANCEL success and
test/app handoff until recovery; uncertain temporary closure requires restart.
Main F5 list wraps vertically,
keyboard-light labels are explicit, and
independent LCD brightness is saved/restored at startup using stock STM32 I2C.
Settings v3 explicitly migrates v1/v2; ABI0.22/apps and flash layout unchanged.
Focused settings tests, standard firmware/emulator builds and all guards pass.
Safe-mode launch denial now uses the footer without erasing the launcher.
F1 Diagnostics displays recorded fault details without clearing safe mode.
Reported home printer scan restart remains unresolved; discovery parser suites
pass, but that is not physical reproduction or a fix. See
[recovery evidence](../proofs/PRINTER_RECOVERY_2026-11-20.md).
Optional non-consuming0x0f controller identification records a recognized
stock-derived build in USB startup/F1 Diagnostics. It first reads only two
signature bytes; factory stock keeps normal input and receives no framed request.
Recognized 1.2 controllers select sequenced physical input, coherent Caps and
held-state recovery. Optional state uses one bounded RTOS allocation (at most
256 bytes), only on a custom controller; failure refuses admission for retry.
Separate STM32 candidate is not installed; see [input evidence](../proofs/CONTROLLER_INPUT_2026-11-20.md).
Calc remains away. Deployment, physical brightness/persistence and fallback
acceptance remain pending. [Settings evidence](../proofs/SETTINGS_LIGHTS_2026-11-20.md),
[fallback evidence](../proofs/TCP_FALLBACK_2026-11-20.md).

Last installed UF2 SHA256 (2026-11-20 general10-half default):
`979C835640B2A042D891E2671C380091BADE7B90FEE9408C7A8DA9828DDBFC48`.
BIN1,155,620 bytes (-240 from45E2C85F); initial libc headroom49,472 unchanged.
Static and DHCP initialization/Save explicitly select10Mbps HALF, regardless
of switch brand. F5 → ETHERNET → F2 observes physical link/raw chip/configuration
and volatile error/reset counters. F3 retains temporary AUTO/100-half/10-half
comparison; Enter reconnects, Escape cancels. Startup/Save restores10-half.
No saved addressing, ABI or app-flash layout changes. Installed/readback verified,
app flash preserved, clean startup and physical default readback accepted:
04/C0/00,MATCH,errors0,H1/S1/P1 with cable disconnected. User previously accepted
actual DL-EN1 BOOTP assignment plus TCP M0 through TRENDnet in this same10-half
mode; the underlying AUTO/100Mbps failure remains unresolved. BOOTP0.1.1 is
also installed with clearer subnet/IP errors and steady retransmission status.
See [default-policy proof](../proofs/ETHERNET_DEFAULT10_2026-11-20.md).
Two960-byte row buffers use
otherwise-unused lower scratch SRAM, with checked separation from unchanged
SDK stacks. App flash and saved printer/SMB selection are preserved. See
[SMB follow-up](../proofs/SMB_BOUNDED_2026-11-20.md).

The DHCP correction prevents delayed replies from extending address leases.
Four focused host suites include actual backend renewal/session preservation,
expiry, NAK and cable-loss cleanup. Installation/readback, startup and CLOCK
pass; user-confirmed initial router DHCP/SSH and controlled physical T1 renewal
pass. Physical expiry/rebinding and a live stream across renewal remain separate. See
[DHCP follow-up](../proofs/DHCP_LIFECYCLE_2026-11-20.md). No service gate,
saved network setting, app binary or flash layout changed in this follow-up.

The subsequent runtime follow-up separates libc observations from FreeRTOS heap
and safely locks allocator snapshots. Three SD/print-capture cycles and two native
SMB workflows return libc allocated/available totals to baseline, with independent
byte verification. This is bounded recovery evidence, not a continuous memory
peak or a long soak. Capture-only production and optional test-input capabilities
are separate; see [current proof](../proofs/OS_READINESS_2026-11-20.md).

F5 → ETHERNET → F1 (or Lease status) now shows read-only live DHCP durations,
state and confirmed renewal count. Viewing it never reconnects or saves. Standard
build/host tests and actual no-link page/user visual check pass. Physical router
renewal still needs observing; see [lease observer](../proofs/DHCP_OBSERVER_2026-11-20.md).
