# TCP Terminal and W5500 Path

Status: **TCP Terminal uses the OS TCP stream. Everyday ABI0.22 packages are
installed; Wi-Fi and production W5500 traffic have both passed device checks.**
The new OS per-connection fallback build needs deployment/physical acceptance;
see [routing evidence](../proofs/TCP_FALLBACK_2026-11-20.md).

2026-11-19: user reported an intermittent delayed M0 response on the Calc while
the Windows client worked. The reply appeared after the report; follow-up
requests and reconnect worked. Do not close this delay report based on retries.
A separate controlled Wi-Fi peer proved split-byte delivery, final-tail drainage,
graceful EOF and reconnect, and exposed a transcript bug: lines after the first
newline in one read could lose their prefix/direction. Version0.2.2 initializes
each line independently of packet boundaries; regression tests compare all
two-part splits and varied chunk sizes including wrapping/control bytes/CRLF.
Empty feeds no longer manufacture a blank prefixed row. Transport unchanged.
Evidence and open timing question: ../proofs/TCP_DELAY_2026-11-19.md.

2026-11-18: Setup and main-page controls use `Form::draw_updates`; status text
tracks changed suffixes and the transcript compares retained rows, replacing
only changed text. Empty/unchanged rows issue no drawing calls. Scrolling paints
bottom rows first. The transcript and its paint snapshot live in app-owned
static storage and reset on each launch, retaining the 16 KiB stack allowance.
Home/End/Delete select editing of a prefilled field rather than silently
replacing the whole value. Tab/Alt+Tab use the shared control behavior.

The actual Windows app connected to the user's Keyence DL-EN1 / GT-2 emulator
at `192.168.2.55:64000`, sent `M0` with CRLF, received twelve signed values and
closed cleanly. Only the initial Setup page and return to the terminal cleared
the screen; command entry and reply rendering used partial updates. This is
host-side network/app validation, not PicoCalc Wi-Fi or W5500 acceptance.

A manually invoked fixture drives the actual app entry point and host TCP
provider, captures the wire reply and renders a PPM:

```powershell
build/host-release/tests/host/calc_tcp_terminal_live.exe IPv4 PORT --send-M0 output.ppm
```

It is deliberately absent from CTest. Only run it against a user-authorized
target: it sends one M0 command per invocation. Details and remaining physical
checks: `../proofs/TERMINAL_REDRAWS_2026-11-18.md`.

## User workflow

`apps/tcp-terminal` is a compact client terminal for troubleshooting a device
that accepts a raw TCP byte stream.

- `F1 Setup` opens a focus-first form with peer IPv4 and port text boxes and a
  line-ending combo box (`CRLF`, `CR`, or `LF`). Save persists the values without
  opening or closing a connection. TCP continues to run while Setup is open.
- `F2 Connect` starts a connection with the saved peer. While a stream exists,
  the same key is `F2 Disconnect` and closes it explicitly.
- The main Send field accepts ASCII typing immediately and supports caret
  editing. Enter sends the field bytes followed by the configured terminator
  while connected and returns focus to Send.
- `F3 Clear` clears the transcript. Setup, Connect/Disconnect, and Clear also
  have focusable buttons. Backspace only edits, Escape navigates back, and
  PicoOS handles `F10 Exit` globally.

The transcript prefixes outgoing and incoming records with `TX>` and `RX<`.
Control bytes are never visually swallowed: carriage return is shown as
`<CR>`, line feed as `<LF>`, and other non-printable bytes as hexadecimal
`<HH>`. CRLF split across consecutive reads of one direction is grouped.

Configuration is private application data in an explicitly encoded,
CRC-protected `PSET` record. The initial default is `192.168.1.100:64000` with
CRLF framing. The header shows the live peer until that connection closes.
An address or port change applies on the next explicit connect. A terminator
change applies to the next send.

## Application contract

ABI 0.12 appends the optional `CalcTcpStreamApi`. It is a deliberately bounded
semantic service, not direct ownership of W5500 registers or hardware sockets:

- one opaque foreground-client stream at a time;
- IPv4 address plus port, with a 100-30,000 ms connect timeout;
- nonblocking `CONNECTING`, `CONNECTED`, `PEER_CLOSED`, and `FAILED` status;
- exact byte-oriented reads and writes bounded to 1,024 bytes per call;
- cumulative byte counters and terminal result reporting; and
- unconditional close/reclamation when the app exits, faults, or is reset.

The Windows simulator supplies the service with a real nonblocking Winsock
client. Its host test connects to a local loopback server and verifies exact
transmit/receive bytes plus peer-close behavior. This proves the contract and
application workflow without pretending to prove the accessory hardware.

## Wi-Fi device backend

When PicoOS has a valid Wi-Fi configuration and the CYW43 route is available,
the resident `WifiTcpStreamBackend` implements the same one-stream contract with
raw lwIP. It bounds each call, preserves partial progress, reports
backpressure/peer close/failure, and reclaims the PCB and receive ring on app
cleanup. In everyday firmware, Settings → TCP ROUTE defaults to trying Ethernet
then Wi-Fi if the initial connection fails. Ethernet-only and Wi-Fi-only choices
are also available. Each F2 Connect samples the policy; an established connection
never moves interfaces or resends a command. No app rewrite is required. See
[routing policy](NETWORK_ADDRESSING.md#tcp-route-selection).

On 2026-11-13 this exact provider completed one initial and ten repeated SSH
sessions from a loose Pico 2 W to a controlled OpenSSH host. The proof covered
connect, bidirectional encrypted traffic, peer protocol handling, close, and
reconnect. It does not substitute for PicoCalc runtime, long-session, link-loss,
sleep/wake, or W5500/J703 tests.

## W5500 device backend

PicoOS now contains a host-tested W5500 device/TCP engine, a PIO-SPI adapter,
and a resident ABI callback backend. The complete path cross-builds and is
retained for link-budget measurement, but firmware never selects the W5500
provider until its explicit activation gate is enabled. The wired route must
remain unavailable until the
selected W5500 module, J703 wiring, 3.3 V power margin, reset/link behavior,
PIO-SPI throughput, buffer policy, SD coexistence, cleanup, and both board
targets pass the gates in `ACCESSORY_IO.md` and `HARDWARE_TEST.md`.
The resident F1 diagnostics screen has an F2 wired page that reports the
activation lock, settings/IP/MAC, module state, and link state without probing
SPI while locked. The same explicit gate controls backend initialization and
ABI exposure for that provider, so app discovery remains honest during
development. A separately configured Wi-Fi provider may still expose the same
service and capability while the wired route remains locked.

The backend is OS-owned and uses one W5500 hardware socket internally.
Applications receive the bounded stream handle above.
`CalcNetworkExportApi` remains the separate completed-file/SMB workflow; adding
this diagnostic stream neither turns PicoOS networking into a mounted filesystem
nor gives applications arbitrary access to the Ethernet controller.

The shared register and TCP driver passed real link, byte exchange, and
reconnect tests on a loose RP2040 with a W5500 Lite. The provisional production
module, static-address policy, and remaining PicoCalc gates are in `W5500.md`.

## Relationship to SSH

TCP Terminal sends raw bytes for equipment diagnostics. For authenticated
interactive shells, use [SSH Terminal](SSH_TERMINAL.md). Both apps use the
OS-owned byte stream; SSH Terminal owns host verification, authentication,
PTY handling, and terminal emulation.
