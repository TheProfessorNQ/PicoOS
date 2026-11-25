# Ethernet-first TCP fallback — 2026-11-20

## Outcome and deployment boundary

Implemented and cross-built for standard Pico 2 W, factory keyboard, everyday
profile. **Not installed or physically accepted yet:** COM11 was absent during
the final device check (only COM1/COM6/COM7 enumerated). The user took the Calc
home. Do not call this the installed image or mark NET-4 complete.

Prepared output: `outputs/PicoOS Everyday - Pico 2 W.uf2`

SHA256: `5103E0045B2F092CA9F95CFC4149748D80A170452FB5B1DA24FFAB63D6C37F57`.

Previously installed image remains `979C835640B2A042D891E2671C380091BADE7B90FEE9408C7A8DA9828DDBFC48`.
Its local backup is `build/tcp-fallback-20261120/previous-everyday-979C8356.uf2`.
No app package, device file, Windows adapter, firewall or credential was changed.

## Behavior

- F5 → TCP ROUTE: ETH THEN WI-FI (default), ETHERNET ONLY, WI-FI ONLY.
- Each TCP open samples the preference and current Ethernet link/address.
  Existing SSH/TCP Terminal packages benefit through the unchanged ABI0.22 table.
- Automatic reserves half the requested connect budget for Wi-Fi, capping the
  initial Ethernet attempt at two seconds. The remaining original timeout is
  passed to Wi-Fi. Attempts require at least100ms; very short requests can
  exhaust the budget without a second attempt. Poll/yield remains required.
- Close unsuccessful Ethernet before Wi-Fi. Failed cleanup retains ownership;
  ambiguous handshake state fails closed. W5500 remembers connection/receive/
  disconnect events even if the first poll occurs after a brief connection.
- Never migrate established sessions, retry authentication, buffer application
  commands or replay writes. New explicit connects reevaluate the route.
- BOOTP UDP is unchanged and survives TCP-attempt cleanup. Printing/SMB/NTP
  remain Wi-Fi-owned. General10Mbps HALF startup/Save policy remains unchanged.
- POS0 settings version2 stores route at byte314; explicit installed-version1
  migration retains favorites, recents, brightness, time and all other values.
  Obsolete version0 is rejected; next ordinary Save writes version2 atomically.
- Resident Settings retains partial row/value repainting;13 rows fit above the
  existing footer. Simulator can edit the saved preference and explicitly notes
  that its real sockets continue to use Windows routing.

## Verification

Eight focused host suites passed (0.28s final run): TCP router, provider cleanup,
settings codec, settings painter, W5500 driver, aligned real backend, DHCP real
backend and Wi-Fi transport. Cases cover automatic/forced routes, absent link,
immediate failure, timeout budget, late polling, retry under the same handle,
partial-open and close failures, uncertain/hidden handshake, no retry after
establishment/EOF, payload delegation, per-open preference sampling, app-exit
cleanup during either attempt, stale handles and unrelated UDP preservation.
Windows simulator builds. No new dependencies or public ABI layout change.

Standard everyday capture build passed stack, flash-safety, allocator-lock,
scratch separation and image-size checks. The router is size-optimized bounded
bookkeeping; established reads/writes do not add another SPI status poll.

- BIN:1,157,868 bytes, +2,248 over installed979C8356.
- Engineering budget:1,163,264 bytes; hard boundary:1,179,648. No expansion.
- Initial libc headroom:49,292 bytes, -180; unchanged48KiB minimum passes.
- Router function frames at most48 bytes each (not a whole call-chain bound).
- No Plus build, app-flash layout change, new task or payload buffer.

Logs: `build/tcp-fallback-20261120/{host-tests.log,host-final-build.log,firmware.log}`.

## Next device check — keep it focused

1. Reconnect safely with batteries out; confirm launcher/no app. Back up saved
   settings and flash, install prepared image, verify readback/preserved app
   flash and clean startup. Confirm saved favorites/preferences and TCP ROUTE.
2. Use isolated Ethernet that cannot reach an authorized target, with Wi-Fi
   connected to that target's network. In Automatic, one SSH/TCP connection
   should fall back after the initial Ethernet deadline without reopening app.
3. Briefly verify forced Ethernet fails for that same target, forced Wi-Fi
   works, and restore Automatic. Check the saved choice after restart.

Do not repeat completed pin/defrag, printer, BOOTP, or broad app acceptance
matrices for this change. No physical fallback claim until the above is observed.
