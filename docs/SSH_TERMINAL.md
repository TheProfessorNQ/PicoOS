# PicoOS SSH Terminal

2026-11-23 SSH0.3.3 recovery update: the hostname-capable schema4 intentionally
rejects schema3. A user's on-device1133-byte file was backed up over USB and
confirmed schema3 with a valid outer CRC; the prior generic trust-store error
gave no usable recovery path. The app now distinguishes incompatible format,
integrity failure and SD access failure. Its dedicated recovery page blocks all
connection paths, explains the impact, and offers Archive settings and start
fresh with a second Enter confirmation; Escape cancels without changing data.
Successful reset renames the original to the first unused private
`ssh-settings.saved-0.bin` through `ssh-settings.saved-9.bin`. No archive is
overwritten, and a rename failure/full archive set leaves the app blocked.
SD service failures offer no reset. The user must re-enter profiles and verify
host keys afresh; no old trust is reinterpreted. The exact original is also
preserved in the ignored build directory for this repair.

Focused actual-app host checks cover old format, confirmation/cancel, intact
archival, fresh reopen, rename failure, full archive slots and SD errors without
connections or settings replacement. The baseline SSH handshake/login/vault/
tamper/changed-key fixture passes. Standard native build/package/stack checks
pass. Physical recovery acceptance remains pending.

Status: **SSH Terminal 0.3.2 builds as a Windows emulator module and a relocatable
XIP-only device package. Restricted standard-Calc Wi-Fi acceptance passes.**

Actual Calc evidence on2026-11-19: independently verified host-key trust,
password login to the authorized Raspberry Pi, PTY32x52, ANSI/UTF-8 output,
80-line scrolling and scrollback, idle beyond the keepalive interval, remote
shell exit, reconnect, F10 cleanup and cached reopen pass. Two authenticated
sessions and one cached reopen are not a long-duration soak or Ethernet proof.

Human follow-up on2026-11-19 accepted the live-display checkpoint: requested
login, `seq 1 60`, Ctrl+Up/Down scrollback and normal shell exit looked reasonable
to the user, with no reported defect. This adds physical visual acceptance to
the earlier remote captures; it does not establish long-duration reliability.
Shell free-stack minimum4552 and heap24024 remain stable. The password was not
saved. See `../proofs/UNATTENDED_2026-11-19.md` for limitations and exact artifacts.

2026-11-19 resilience update: the host actual-app fixture passes sustained
fragmented UTF-8/VT output, six successive rekeys, read and write backpressure,
peer close and reconnect. Byte-count/hash checks cover the complete plaintext
stream. The fixture respects the client's 1024-byte SSH channel-packet limit;
larger logical fragments are split before transmission.

A reproducible build-tree patch to the pinned libssh2 keepalive implementation
retains a stable packet across nonblocking retries, returns would-block rather
than marking an unsent keepalive complete, and respects a transport packet or
key exchange already in progress. The application finishes a pending keepalive
before starting another channel operation. Source/input/output hashes are in
`dependencies.lock.json`; the recipe is `cmake/Libssh2Keepalive.cmake`. The
downloaded dependency is unchanged. Crypto algorithms and host-key checks are
unchanged. Run `scripts/ssh-loopback-test.ps1 -Mode Stress` or `-Mode WriteStalls`
using the existing host-only fixture dependencies. These results do not by
themselves establish integrated Calc SSH acceptance.

2026-11-18 redraw update: profile and trust forms use current control-owned
damage through `Form::draw_updates`, including dropdown restoration and Alt+Tab
reverse focus. The terminal retains a 256-byte cell-damage mask, replaces only
dirty styled runs, restores the previous cursor, and explicitly repaints black
backgrounds when clearing text. Scrolling replaces affected rows bottom-first;
the surrounding header/footer remain steady. Status text invalidates only its
changed suffix. Full-screen clears occur on page changes, not ordinary typing,
network polls, or incoming output. Home/End/Delete send their terminal sequences.

The password buffer remains manually wiped, without a plaintext display cache.
Mask/caret updates are local; the save checkbox honors its own damage rectangles.
Tab/Alt+Tab switch between password and checkbox, Space toggles the focused
checkbox, and Enter in the password field submits. Local Form focus must not be
allowed to force the checkbox focused on each paint. Host raster comparisons,
the actual-app login/rekey/password-vault fixture, native budgets and simulator
previews pass. The later restricted Wi-Fi acceptance above supersedes the pending
device status in
`../proofs/TERMINAL_REDRAWS_2026-11-18.md`.

SSH Terminal opens one interactive remote shell over PicoOS networking. Wi-Fi
and a future activated W5500 route use the same app-facing stream.

## Connect

1. Choose a profile slot and enter the server's numeric IPv4 address, port
   (22 by default), and username. **Save profile** remembers these fields and
   an optional name. **Connect** or F2 starts the session.
2. On first use, compare the displayed SHA-256 fingerprint with the trusted
   fingerprint for the server's ECDSA P-256 key. On an OpenSSH server, an
   administrator can obtain it locally with
   `ssh-keygen -lf /etc/ssh/ssh_host_ecdsa_key.pub`. Only choose **Trust and
   continue** if it matches. A changed key closes the connection before login.
   After an intentional server key rotation, use **Forget host key** on the
   profile screen, confirm, and check the new fingerprint independently.
3. Type the masked password and press Enter. To remember it, check **Save
   profile and password** with F3 before pressing Enter. The app saves both
   after the server accepts the password. On later connections, it signs in
   automatically after verifying the same host key. If the server rejects the
   saved password, type the new one and check the box again to update it.
4. **Manual sign-in** skips the saved password for the current connection.
   **Forget password** removes it from the selected profile. To disconnect
   use Ctrl+F2. While connected, Escape goes to the remote terminal, and
   Ctrl+Up/Down scrolls through history. F10 exits through PicoOS.

SSH Terminal encrypts its private settings file with AES-256-GCM using a
built-in passphrase. Connect still requires nothing to type when a profile has
a saved password and its host fingerprint matches. Anyone with the app can
recover the built-in phrase. On the first launch of 0.3, valid existing profiles,
host keys, and saved passwords are carried over into the encrypted file. Old
copies of the settings made before this upgrade retain their original contents.

Version 0.3 supports four profile slots and eight IPv4/port host keys. It uses a
52×32 xterm PTY, 64 lines of scrollback, a separate full-screen buffer, core
VT cursor/editing commands, and 16 colors. UTF-8 display uses the resident font;
unsupported glyphs use its replacement glyph. Hostnames, private-key and
keyboard-interactive login, terminal resizing, mouse reporting, and extended
color modes are outside this version.

The pre-final repository rule applies: clean design is more important than
compatibility with current provisional apps, ABI revisions, settings records,
or the existing raw TCP Terminal. Rebuild in-repository consumers together and
fail closed on incompatible artifacts.

## Ownership boundary

PicoOS owns hardware and reusable platform facilities:

- W5500 and Wi-Fi drivers, link state, addresses, sockets, routing, and cleanup;
- the bounded nonblocking TCP byte stream exposed to a foreground app;
- cryptographically suitable random bytes or an explicit failure when secure
  entropy is unavailable;
- normalized key transitions/modifiers and eventual STM32 wake handling;
- application-scoped recoverable storage; and
- optional future protection for secrets stored on removable media.

The SSH Terminal app owns application protocol and presentation:

- SSH version negotiation, key exchange, encryption, integrity, and rekeying;
- host-key fingerprints, first-use confirmation, and known-host records;
- password and public-key authentication workflows;
- PTY allocation, environment and terminal-size requests, and shell channels;
- terminal emulation, UTF-8 decoding, cursor state, scrollback, selection,
  colors, profiles, and user interaction; and
- SSH keepalives and clean channel/session shutdown.

SSH is not an OS service merely because the W5500 is OS-owned. SSH needs only a
reliable byte stream. Keeping the protocol app-linked avoids permanently adding
a large security-sensitive client to resident flash and permits app updates
without reflashing PicoOS. Reconsider a resident SSH service only if several
unrelated apps later require shared live sessions or centrally managed keys.

## Existing foundation

ABI 0.12's `CalcTcpStreamApi` provides one opaque foreground IPv4
client, nonblocking connect/status/read/write/close, 1,024-byte calls, counters,
and lifecycle cleanup. One stream and those bounded calls are sufficient for an
initial SSH transport adapter. `apps/tcp-terminal` proves raw exact byte I/O but
is not an SSH client and should not grow an embedded SSH implementation.

The resident device route now selects the physically gated W5500 backend when
it is explicitly activated, otherwise the configured CYW43 Wi-Fi backend. The
Wi-Fi implementation uses bounded raw-lwIP I/O, backpressure, peer-close state,
and foreground cleanup while preserving the exact ABI contract. ABI 0.20 also
provides at most 48 bytes per call from the OS-owned secure-random provider. On
RP2350 it uses the hardware TRNG with startup and continuous health tests and
fails closed; the simulator uses Windows system randomness.

PicoOS already provides monotonic time, wall time when known, normalized input,
UTF-8 display text, private recoverable files, large-app XIP placement, and
optional Plus PSRAM. The SSH app must remain usable without PSRAM. Its code may
use managed XIP while session state, cryptographic workspaces, terminal cells,
and scrollback remain within a measured standard-board RAM budget.

## Controlled-host evidence

On 2026-11-13 the project used a controlled Raspberry Pi/Linux host at
`192.168.2.58`. Windows independently captured both the server's Ed25519 and
ECDSA P-256 SHA-256 fingerprints and completed a no-credential modern handshake.
The Pico proof deliberately pins the ECDSA fingerprint and allows only
`ecdh-sha2-nistp256`, `ecdsa-sha2-nistp256`, AES-GCM/CTR, and HMAC-SHA2.

The loose standard Pico 2 W then joined Wi-Fi and used the exact production
`CalcTcpStreamApi`, ABI 0.20 secure entropy, libssh2, and the Pico SDK-pinned
mbedTLS backend. It negotiated `ecdh-sha2-nistp256`, verified the pinned ECDSA
host key, authenticated by password, opened an xterm PTY, executed
`printf PICOOS-SSH-LAB-OK`, verified the response, and closed cleanly. Ten
additional complete configure/connect/authenticate/channel/command cycles all
passed. Credentials came from local test inputs, were never emitted, and the
SSH password and serial command buffer are explicitly wiped after use.

The SSH-enabled lab image measured 695,648 bytes of text and 74,472 bytes of
BSS, compared with 393,856 bytes and 63,980 bytes for the otherwise equivalent
lab: a 301,792-byte flash and 10,492-byte static-RAM delta. That is acceptable
for an app-linked managed-XIP client but is precisely why SSH does not belong in
resident PicoOS. This is still a loose-board proof, not a PicoCalc, W5500/J703,
terminal UI, long-session, rekey, or sleep/wake validation. The durable record
is `proofs/SSH_TRANSPORT_2026-11-13.md`.

## Required PicoOS work

1. **Activate a physically proven W5500 stream.** Complete the WIZ850io/J703
   power, reset, link, PIO-SPI, partial-I/O, peer-close, link-loss, cleanup, and
   both-board gates before offering Ethernet as a provider for the existing
   Wi-Fi-capable `CalcTcpStreamApi`.
2. **Secure entropy and Wi-Fi stream — complete in software and loose-Pico
   proof.** ABI 0.20, the RP2350 TRNG provider, mbedTLS bridge, production Wi-Fi
   stream, physical self-test, and authenticated proof are implemented. The
   final PicoCalc runtime gate remains part of ordinary hardware validation.
3. **Validate terminal input fidelity.** The future STM32 protocol and PicoOS
   normalizer must deliver reliable press/release identity and modifier state
   for Control, Alt, Shift, Escape, Tab, arrows, editing keys, function keys,
   and ordinary text. Sequence-gap recovery must prevent stuck modifiers.
4. **Finish transport resilience.** Existing host tests cover partial I/O,
   backpressure, peer close, cleanup, and reconnect, and ten physical Wi-Fi SSH
   sessions passed. Add long-running coverage for remote reset, link loss,
   app exit, F10, sleep/wake, rekey, keepalive, and sustained bidirectional
   traffic. Enlarge or revise the provisional TCP ABI only when these tests or
   the selected SSH library demonstrate a concrete need.

No DNS, DHCP, secret vault, bulk text renderer, or multiple simultaneous socket
is strictly required for a first numeric-IPv4, static-network, one-session SSH
proof. They must not block that proof.

## First-release usability work

The intended PuTTY-like experience should subsequently add or verify:

- W5500 DHCP with an explicit static-address fallback;
- an OS-owned bounded DNS resolver so profiles may use hostnames;
- network-profile and route selection owned by PicoOS when both Ethernet and
  Wi-Fi are available, without changing SSH app code;
- durable known-host and connection-profile records in the app's private scope;
- imported private keys stored only after an explicit user choice, preferably
  encrypted with a user secret; and
- measured display primitives for terminal scrolling, adding a bounded bulk
  glyph/scroll operation only if ordinary clipped drawing is too slow.

The PicoCalc has no established secure enclave or trusted display boundary.
An OS secret store could centralize policy and reduce accidental disclosure,
but it must not claim that SD-resident credentials resist physical extraction.
It is recommended before convenient persistent private-key use, not required
for password-per-session or passphrase-protected-key prototypes.

## Application build

The app uses the same pinned sources on Windows and RP2350. Its device build
fits the 192 KiB app arena with a 120 KiB app-local crypto/SSH allocator and
a 24 KiB stack. Format 0.4 carries the relocatable XIP image with no SRAM code
alternative. Windows uses the emulator module over the same TCP and secure
random ABI. Neither build changes resident transport policy.

Do not implement or maintain SSH cryptography casually. The selected client is
libssh2 commit `e75fa9a539d21e82d4920c126662e36984e97d61` (upstream
`1.11.2_DEV` snapshot dated 2026-11-11), pinned by official archive SHA-256 in
`dependencies.lock.json` under BSD-3-Clause. This current snapshot was selected
over release 1.11.1 because it includes subsequent upstream hardening. The app
must use the repository adapter and reviewed algorithm allowlist, not fork or
reimplement SSH crypto. A dependency update requires a fresh source/security
review and the physical interoperability proof.

## Validation gates

The host tests cover the terminal model and package discovery. The optional
`tests/host/ssh_terminal_loopback.py` fixture uses Paramiko and
`calc_ssh_terminal_loopback.exe` with disposable in-memory keys and credentials
to drive the actual app entry point through the Windows TCP provider, including
host-key approval, password authentication, PTY I/O, server-initiated rekey,
reconnect, and key-change rejection. The prior loose-board OpenSSH lab proves transport and crypto;
the device app itself still needs execution and memory measurements on each
PicoCalc target.

- Interoperate with current OpenSSH on a controlled Raspberry Pi/Linux host.
- Verify fingerprints independently before accepting the first host key.
- Reject a changed host key without a bypass disguised as a warning.
- Capture algorithm negotiation and ensure obsolete/insecure choices are not
  silently enabled merely for compatibility.
- Stress long output, rapid input, UTF-8, ANSI/VT sequences, resize, backpressure,
  rekey, keepalive, idle timeout, server restart, Ethernet removal, and sleep.
- Measure standard Pico 2 W flash/XIP and SRAM high-water use; record Plus
  separately and keep the portable first version independent of PSRAM.
- Confirm every exit/fault path closes the OS stream, clears passwords and
  ephemeral key material where practical, and returns cleanly to the launcher.

