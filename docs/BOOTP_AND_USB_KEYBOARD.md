# BOOTP assignment and wired keyboard

Implemented 2026-11-19 at the user's request: OS services first,
then both native apps. ABI **0.22** appends UDP and keyboard-output services.
These features do not depend on Bluetooth or the deferred Plus board.

## Ethernet UDP

`CalcApi::udp` / `CALC_CAPABILITY_UDP` exposes query, open, send, receive and close.
Use `calc_udp_is_available()` before dereferencing. Query explicitly selects
`CALC_NETWORK_INTERFACE_ETHERNET`; absence of a working W5500 is reported, never
silently routed through Wi-Fi. IPv4 endpoint bytes are in network order, port
is a host-order integer. One foreground handle, generation-checked, maximum
1024-byte datagrams; receive returns one complete datagram and its source.
`NO_SPACE` consumes an oversized packet without returning a truncated payload.
`WOULD_BLOCK` is retryable and must not be treated as a completed send.
`OK` on send means accepted by the controller, not acknowledged by the remote
device (UDP has no delivery acknowledgement). A prior controller send timeout
is surfaced on the next send. Zero-length receive packets are valid.

W5500 memory is now partitioned identically for static and DHCP configurations:
socket 0 TCP gets 8 KiB RX/TX; socket 6 app UDP gets 2 KiB each; socket 7 OS DHCP
gets 2 KiB each. The remaining hardware RAM is unallocated. This supersedes the
old static-mode 16 KiB TCP claim. No RP2350 SRAM framebuffer is involved.
Port 68 is reserved to the OS DHCP client. SPI operations retain the foreground
bus owner and contention/failure rules. Exit, reconfiguration, link loss and
DHCP lease/address replacement revoke app UDP handles; failed cleanup prevents
another admission until recovery succeeds. No automatic replay after reconnect.

## BOOTP Assign app

Reference: the user's Windows TCP Communicator, source under
`C:/Users/Professor/Documents/Codex/2026-10-26/ca/work/TCPCommunicatorNative`.
PicoOS keeps its existing TCP Terminal separate.

Start listening, select a requesting device MAC, then enter IP, subnet mask,
gateway and DNS in a focus-first form. `0.0.0.0` means no gateway/DNS. The Calc's
Ethernet address must already be configured, on the intended subnet, and differ
from the target address. Assignment is explicit; no reply goes to an unselected
MAC. One selected assignment is retained only for this listening session, to
handle retransmissions and DHCP Discover/Offer/Request/Ack. Stop or app exit
clears it. The bounded list holds 12 requesting devices. A device that is not
requesting BOOTP/DHCP will not appear; it may need its commissioning mode or a
restart. This is not a full automatic DHCP server or a permanent reservation DB.

Only direct Ethernet clients are supported; relay requests and option-overload
packets are rejected explicitly. DHCP selection of another server and requests
for an address other than the selected one are ignored. Client identifiers are
echoed when present. DHCP leases are one hour. BOOTP has no lease mechanism.
Decline/release from the assigned client for this server clears its assignment
without replying. Other clients cannot clear the selected assignment.
The app cannot universally command a vendor device to save permanently or
disable BOOTP, nor prove the chosen address is unused. Verify the target using
its normal device software. Protocol references:
[BOOTP RFC 951](https://www.rfc-editor.org/rfc/rfc951),
[DHCP RFC 2131](https://www.rfc-editor.org/rfc/rfc2131).

## Isolated PC BOOTP request fixture (2026-11-20)

`scripts/bootp-test-host.ps1 -Seconds 60` runs an optional, administrator-only
Windows request generator on the existing Ethernet 2 USB adapter
(MAC F8-E4-3B-6C-F7-E3, 192.168.50.1/24). It uses the existing Windows .NET
Framework compiler, not a new downloaded dependency. It refuses a different
adapter/address or an occupied UDP 68 port. Duration is bounded to 1–300 seconds.
Temporary executable/adapter/port-scoped firewall rules are removed in `finally`;
other adapter traffic from this executable is blocked. Existing firewall rules,
addresses, routes, gateway/DNS, services and Internet sharing are not modified.

The fixture sends roughly one 300-byte BOOTP request per second to
255.255.255.255:67, from UDP 68, identifying synthetic MAC **02:50:49:43:4F:01**.
It sets the broadcast-reply flag, zero client/relay addresses, and the RFC1048
cookie with END; there is no DHCP message-type option. Matched replies are
logged but **never applied to Windows**. It does not assign addresses or run a
DHCP server. Logs and a per-run stop-file path are recorded in
`build/bootp-client-20261120/running.json`; creating that stop file ends the run.
The executable also supports `--self-test` without administrator rights.

Limit: ordinary Windows UDP uses the adapter's existing 192.168.50.1 IP source,
not the 0.0.0.0 IP source of an unconfigured physical client. This exercises
BOOTP parsing/replies and traffic-induced link behavior, but is not an exact
electrical, PHY-negotiation or raw-frame emulation of the Keyence device.

## USB keyboard service and app

`CalcApi::keyboard_output` / `CALC_CAPABILITY_KEYBOARD_OUTPUT` exposes status,
open, send-full-keyboard-state, pointer and close. `calc_keyboard_output_is_available()`
checks the table. Reports use standard HID modifiers and up to six nonduplicate
keyboard usages. ABI0.28 adds relative mouse reports (five button bits and
signed -127..127 X/Y/wheel deltas). The OS copies both report types into one
eight-entry bounded queue, preserving their order across USB interfaces.
`WOULD_BLOCK` means the report was not accepted. Opening explicitly arms output;
close/foreground exit drops queued presses and prioritizes all-keys-up and
all-buttons-up reports.
An in-flight transfer finishes before that release; reopening waits for release
completion. Disconnect/new USB enumeration revokes the session and never
rearms it. Host USB suspend is an idle power state, not a disconnect: it retains
ownership and ordered queued reports. A permitted wake request preserves the
first press and release. If the host denies remote wake, open/send returns
PERMISSION_DENIED and the user must wake the computer manually.
Fault/watchdog reset relies on USB teardown/re-enumeration and an initial all-up
barrier; no claim of instantaneous release while the entire MCU is stalled.

The composite USB device retains CDC maintenance/file transfer/screenshots and
the Pico SDK vendor reset interface at interface 2. HID is interface 3, endpoint
0x83, boot keyboard. Mouse is interface4, endpoint0x84, standard five-byte HID
pointer report with zero pan. GET_REPORT returns held buttons and zero deltas,
so it cannot replay motion. TinyUSB is the already-pinned SDK dependency, unchanged.
Report transfers occur in TinyUSB callbacks; foreground calls touch a bounded
critical-section-protected queue. The one exception is the SDK remote-wake call:
foreground and USB task/IRQs are pinned to core0, and the same short critical
section masks local IRQs/scheduling while checking flags and setting the resume
bit. It does not pump TinyUSB or submit endpoint transfers. Wake waits at least
5ms after the suspend callback, requires host permission, and is attempted only
after explicit Enable or an accepted key/pointer report, once per suspended interval.
Status polls service that pending request because SOF stops during suspend.
Configuration advertises remote wake, with device revision0x0223. Descriptors
are emitted in interface order (CDC0/1, reset2, keyboard3, mouse4); the firmware
build checks the linked descriptor chain. A fresh mount
always revokes old ownership even when cable removal on mainboard power did not
produce an unmount callback. The copied SDK descriptor retains its MIT
notice. Development uses the existing SDK VID/PID; public USB identity allocation
remains a release consideration, not a new assigned product ID.

USB Keyboard opens paused. Enable output deliberately. It translates normalized
PicoCalc input to a US-layout USB keyboard; the PC must use a US layout. Duplicate
OS repeats and TEXT companions are ignored; the PC owns key repeat. Sticky
Shift/Alt accompany the actual key. PC Caps Lock feedback is displayed and letter
case mapping accounts for it. Green-label function/Home/End keys consume Shift.
Break (Shift+Esc) pauses; F10 exits/releases and is not sent to the PC. Escape and
Backspace otherwise go to the PC in keyboard mode. Ctrl+] toggles Mouse Mode;
held arrows move with acceleration, Enter is left button and Alt is right button.
Buttons can be held for dragging. Switching releases both interfaces and consumes
the shortcut. Existing held mouse keys must be released before reuse. Bluetooth
uses the selected saved HID host and requires pointer subscription for Mouse Mode.
Unicode, host F10/Break and Windows keys are not implemented.
Modifiers are captured with each key press; modifier-only transitions are not
forwarded independently in this version. Release the associated key to release
its captured modifiers.

2026-11-24 Keyboard0.2.1 automatically retries a pending USB Enable for up to
five seconds, without repeated clicks or full-page repaint. A host denying wake
shows USB ASLEEP - WAKE COMPUTER; ordinary initialization or permitted wake shows
USB WAKING / INITIALIZING. Timeout, Escape/F10, and actual disconnection end the
attempt. Bluetooth behavior is unchanged. Existing ABI0.27 layout is unchanged.
Focused adapter/queue/UI tests cover wake with no SOF, permission refusal,
ordered press/release, re-enumeration cleanup and bounded/cancellable Enable.
Actual failure on the other computer is not proven to be caused by suspension;
that host's physical acceptance remains required. See the dated USB proof.

Use the **Pico's own USB port**, not mainboard USB-C. Follow the existing
batteries-out wiring rule. The Windows simulator captures/logs HID reports only;
it never injects keyboard input into Windows or the CMM. Its BOOTP app shows the
unavailable-provider state; protocol/UI tests supply an isolated fake UDP service.

## Verification gates

- [x] Host keyboard queue, release/disconnect generations and US mapping tests.
- [x] Actual resident USB adapter callbacks with a fake transport: endpoint busy,
  rejected submission, completion/failure, GET/SET_REPORT, exit release,
  suspend/resume and 100 disconnect/reconnect cycles (2026-11-20).
- [x] Host BOOTP/DHCP bounded parsing, selection and reply tests.
- [x] W5500 packet ring-wrap, oversize discard and TCP partition tests.
- [x] Expanded actual backend UDP contention/cleanup and DHCP coexistence tests.
- [x] Standard firmware build, stack and flash gates.
- [x] All native packages rebuilt/validated for 0.22; matching host apps.
- [x] Composite USB enumeration, CDC transfer and vendor-reset hardware check.
- [x] Native BOOTP no-link screen and paused USB Keyboard screen/exit on Calc.
- [x] Actual USB keyboard typing: user composed a chat message using the Calc
  on 2026-11-20 with everyday C7DFB99A installed.
- [ ] Explicit physical held-key/modifier release, unplug and F10 checks.
- [x] Actual DL-EN1 address assignment through the TRENDnet switch at10Mbps
  half-duplex, followed by user-confirmed TCP Terminal M0 response (2026-11-20).
  Calc and assigned device must share the selected subnet. AUTO/100Mbps link
  failure remains unresolved; this accepts the specific10-half workaround.
- [x] Local simulated BOOTP client on isolated PC Ethernet2: physical Calc
  discovery, explicit192.168.1.114 reply and retransmissions, without further
  link changes (2026-11-20). Real Keyence/TRENDnet acceptance remains pending;
  see `../proofs/BOOTP_PC_CLIENT_2026-11-20.md` for scope and packet-source limits.

Do not repeat unrelated pin/defrag or prior wired SSH acceptance for this work.

Initial ABI0.22 installation (historical; current image is in EVERYDAY_FIRMWARE.md):
`outputs/PicoOS Everyday - Pico 2 W.uf2`,
SHA256 `4D2B53D7E965E1C961BA44A9A958B29FFED9DD16B34967A4699E84D925A4BA94`.
Resident BIN 1,145,716 bytes; libc headroom 55,756 bytes; existing hard firmware
slot retains 33,932 bytes. BOOTP package 107,984 bytes, USB Keyboard 63,808 bytes.
All 23 previously installed apps plus Loader Check were updated together; app
flash and user files/settings were preserved. Both new apps are on the main
launcher. Backups: `build/udp-hid-package-backup`; device evidence:
`build/udp-hid-device.log`, `build/udp-hid-final-startup.log`,
`build/w5500-resident-20261119/udp-hid-abi022/`.
Host verification: `build/udp-hid-final-host.log`; app stack/package checks:
`build/udp-hid-apps-final.log`. Portable emulator rebuilt with 25 apps; it does
not substitute for real BOOTP or keyboard-output acceptance.

The callback harness compiles `firmware/src/app/usb_keyboard.cpp` unchanged;
only TinyUSB and the hardware lock are replaced for host execution. It rejects
USB stack calls outside callback context and checks that uncertain/queued key
presses are not replayed after failure or reconnection. This verifies integration
above the USB transport, not real host suspend timing, USB packet delivery or
physical key events. Evidence: `build/usb-adapter-20261120-build.log` and
`build/usb-adapter-20261120-test.log`.
