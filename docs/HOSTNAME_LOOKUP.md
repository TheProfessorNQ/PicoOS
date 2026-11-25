# Hostname connections — provisional ABI 0.26

`CalcTcpStreamApi::open_hostname` opens the same asynchronous stream as numeric
`open`. Pass a NUL-terminated ASCII DNS hostname (maximum 253 characters), port
and total timeout of 100–30000 ms. Status/read/write/close and F10 cleanup use
the ordinary stream handle. `calc::sdk::TcpStream::open_hostname` is the C++ wrapper.

Automatic routing resolves through Ethernet's configured or DHCP-supplied DNS
server first when Ethernet is available. A pre-connection failure releases its
lookup/socket before resolving through Wi-Fi's DNS server. Lookup and connection
share the existing overall deadline; Ethernet gets at most two seconds when
Wi-Fi fallback is available. Established connections are never replayed.
Ethernet-only/Wi-Fi-only remain explicit options. No DNS server means lookup
fails; PicoOS never silently substitutes a public resolver on isolated equipment
networks. Numeric addresses continue to work without DNS, a router or a gateway.

The device resolver supports IPv4 A records and bounded CNAME following over
UDP, validates the server/source port, unpredictable query ID/source port,
question, record bounds and compressed names, and copies results into resident
storage. Replies over 512 bytes or marked truncated are not partially consumed:
truncation reports UNSUPPORTED. TCP DNS, IPv6, search suffixes, LLMNR and mDNS
`.local` resolution are not implemented. A `.local` name works only if the
configured DNS server itself answers it. DNS is not authenticated; SSH still
checks the saved host key.

On W5500, lookup temporarily owns foreground UDP socket 6. A simultaneous
app-owned UDP session receives RESOURCE_BUSY rather than being replaced. DHCP
keeps its separate socket. Wi-Fi uses a short-lived raw UDP socket and a demand
lease. Lookup buffers are heap allocated only while owned; cleanup failure
retains ownership rather than exposing a second socket. Callers yield between
polls. No app pointer or display operation enters a radio callback.

TCP Terminal and SSH Terminal accept names up to 63 characters in their existing
focus-first host textboxes. Numeric input uses numeric open. Names are stored in
lowercase without a trailing dot. SSH host-key identity is the entered name plus
port, not whichever IP address DNS returns today. TCP settings schema 2 and SSH
encrypted schema 4 intentionally reject earlier development records. SSH0.3.3
identifies incompatible settings and offers an explicit, twice-confirmed archive
and reset. It preserves the original as a private `ssh-settings.saved-N.bin`
file without overwriting existing archives. Re-enter profiles and independently
verify host fingerprints afterward. SD service errors disable reset; failed
archival keeps connections blocked. Do not reinterpret old trust records or
silently accept a new host key.

The Windows emulator uses cancellable asynchronous Windows IPv4 name lookup;
it does not run DNS on the display thread. Its normal Windows name-resolution
policy may support names that the device's narrower resolver does not.

Wire-format references: [RFC 1035](https://www.rfc-editor.org/rfc/rfc1035),
[DNS response matching guidance](https://www.rfc-editor.org/rfc/rfc5452).
Physical DNS and radio-memory acceptance remain separate from host tests.
