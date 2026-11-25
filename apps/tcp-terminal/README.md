# TCP Terminal

TCP Terminal is a compact troubleshooting client for the PicoOS TCP stream.
The Send field takes ASCII input immediately. Left and Right move the caret,
Backspace edits, and Enter sends the text with the selected terminator and
returns focus to Send.

F1 opens Setup for the remote IPv4 address, port, and CRLF, CR, or LF. Typing
into a prefilled address or port replaces it. Left, Right, or Backspace first
lets you edit the existing value. Use Left and Right to change the line ending,
or Enter to open its list. Tab moves forward and Alt+Tab moves backward through
controls. Home, End and Delete also enter editing of the existing value. Save applies the
line ending to subsequent sends and saves any new peer for the next connection.

F2 connects or disconnects explicitly, and F3 clears the transcript. These
actions also have visible buttons. Escape backs out of Setup or leaves the
terminal. F10 is PicoOS's global exit shortcut.

Connections allow up to 30 seconds total for Ethernet-first fallback, waking
idle Wi-Fi, association/address acquisition, hostname lookup and TCP setup.
F2 can cancel while connecting; F10 still exits. This is one bounded attempt,
not an automatic retry or replay of sent commands. A ready network connects
immediately without waiting for the deadline.

The transcript keeps direction visible (`TX>` and `RX<`) and renders control
bytes rather than hiding them. CR, LF, and CRLF appear as `<CR>`, `<LF>`, and
`<CR><LF>`; other non-printable bytes appear as hexadecimal markers.
Version 0.2.2 keeps prefixes, colors and line grouping identical whether replies
arrive one byte at a time or with several lines in one read. Empty reads do not
create a transcript row. This is a display correction, not a network-latency fix.

The Windows simulator uses a real nonblocking host TCP client. PicoOS firmware
can provide the same service over configured Wi-Fi. The W5500 provider remains
behind the production J703 hardware gate. See [TCP Terminal and W5500](../../docs/TCP_TERMINAL.md).
