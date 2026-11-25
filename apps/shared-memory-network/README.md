# Memory + Ethernet diagnostic

Restricted shared-bus integrity fixture; see `docs/PSRAM_TEST.md` at the project
root for electrical admission, matching firmware and isolated PC listener.
This is not a general network client or an everyday PSRAM-enabling app.

The fixed target is192.168.50.1:19000, using the existing W5500 listener's
`--pattern` protocol. The Calc must be192.168.50.2 on that isolated cable. Start
requires an explicit button action; automated simulator previews have no network
side effect. Optional RAM/TCP services are checked before enabling the button.

The actual algorithm in `src/check.hpp` is injected with partial/backpressured
host endpoints for integrity, timeout, cancellation and cleanup tests. On device
it uses only the public buffered-memory and TCP services. It does not access
pins, change routing/settings, store files, or retry an uncertain transfer.
