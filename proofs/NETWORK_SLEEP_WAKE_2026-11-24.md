# Network sleep/wake — 2026-11-24

Status: PREPARED; physical acceptance pending. Standard Pico 2 W ordinary beta
SHA CDB2A0AA, controller53540111 unchanged. No firmware or app update this batch.

## Frozen scope

One TCP Terminal active connection sleep/wake cycle forced to Ethernet, then one
forced to Wi-Fi. Send ETH1/ETH2 to192.168.50.1:19000 and WIFI1/WIFI2 to
192.168.2.6:19000, respectively. Expect ECHO plus token. Brief Power,30seconds,
brief Power preserves app; explicitly reconnect before second token. Old socket
closure is expected. No reboot, duplicate/replayed token, or stuck input.
Keep both USB cables connected and batteries out. This is not a power measurement.

## Preparation evidence

- Screenshot build/network-sleep-ready.png inspected: ordinary idle launcher.
- Startup build/network-sleep-startup.log: display/keyboard/radio/SD ready,
  boot_fault0, no safe mode. Pico restart only to apply temporary wired config.
- Ping192.168.50.2 passed2/2. This establishes reachability, not application sleep.
- scripts/network-sleep-listener.ps1 binds exact PC addresses, port19000; locally
  probes both routes, logs peers/connection IDs/numbered tokens, flags duplicates
  and second token on the original connection. CR/LF accepted; uppercase tokens.
  Local probes passed; preflight listener stopped cleanly, zero test tokens.
- scripts/capture-serial.ps1 adds optional StopFile for prompt graceful close;
  parser and live COM11 stop/close smoke passed (network-sleep-stopcheck.log).
- Existing firewall permits port19000. No PC network/firewall settings changed.

## Active session handoff

Both services have a60minute ceiling; stop sooner once user reports completion.
Listener exec session98890, build/network-sleep-active-echo.log;
stop by creating build/network-sleep-active-echo.stop.
Passive serial exec session22635, build/network-sleep-active-serial.log;
stop by creating build/network-sleep-active-serial.stop.
Wait for serial process exit before any USB file/screenshot/maintenance command.
Do not operate/update Calc while user runs checklist. If sessions expire before
user starts, restart with fresh paths; do not silently interpret absent logs.

## Backups and mandatory cleanup

Remote /shared/wired.cfg original80B backed up to
build/network-sleep-wired-original.cfg, SHA256
413894AF8ADFC07D3777F997F979BC6DB962477F929F646C04E286F83233B08F.
Original static192.168.1.137/24, gateway/DNS0.0.0.0.
Temporary config now active: static192.168.50.2/24, gateway/DNS0.0.0.0,
79B SHA7A3061A9206D78A4D7C10DB8AEE254F462022C041463E1A1F6B5C7A5A3A1F3C2.
Upload log build/network-sleep-config-upload.log.

TCP private record /data/8d89a85932274f76b1da66786527e836/terminal.bin backed up
read-only to build/network-sleep-terminal-original.bin,84B SHA256
9896F2356092D4AAD070BB06643D6BE408CEF7976EB9160FA790F6CCC73D2BCA.
Decoded original destination192.168.1.101:64000, CRLF. Restore through app UI;
USB private-data writes are intentionally prohibited. Original TCP ROUTE is not
verified: user must note it before changing and restore it afterward.

After combined report: stop listener/capture and await exit; inspect token order,
new connection IDs, route peers, suspend/resume logs. Restore original wired.cfg
using USB Put and hash verification, then restart idle Pico to apply. Confirm
terminal/route restored and ordinary startup. Do not confuse this normal wired
configuration with /shared/w5500-test.cfg (previous shared-bus test already restored).

## Session log

2026-11-24: Prepared controlled endpoints, preserved configuration, verified
temporary Ethernet reachability and ordinary startup. Added bounded listener and
gracefully stoppable passive serial capture. No physical sleep/wake result yet.

### Resumed window
Original listener expired normally with zero test tokens. At user request restarted both services for60minutes using fresh logs network-sleep-resumed-echo.log (session80361) and network-sleep-resumed-serial.log (session88474). Stop files have the same respective basenames with .stop. Both endpoint local self-checks passed. Configuration/backups and physical checklist unchanged; no firmware or device restart. Physical results still pending.


### Firewall setup correction
User's first Ethernet connect timed out before any echo reached listener. Screenshot confirmed correct192.168.50.1:19000 destination, Ethernet-only log, ping2/2 and both listeners active. Earlier firewall assessment was incorrect: verbose rules revealed program restrictions for native listener and LightBurn; neither covered PowerShell. With user-approved Windows elevation, added temporary rule 'PicoOS Temporary Network Sleep Echo 20261124', inboundTCP19000, exact PowerShell executable, local192.168.50.1/192.168.2.6, remote192.168.50.2/192.168.2.0/24, all profiles. Verified rule enabled. MUST remove this named rule during cleanup; previous claim of no PC firewall change is superseded. Evidence network-sleep-firewall-add.log and network-sleep-connect-failure.png. Listener session80361 remains active; serial resumed as session5267, log network-sleep-firewall-fixed-serial.log, stop network-sleep-firewall-fixed-serial.stop. Physical retry pending; no firmware change.


Second connection timeout: verbose full rules found explicit Public inbound TCP block for same runtime pwsh.exe, taking precedence over allow. User-approved elevation temporarily changes only that exact name/program/Public/TCP rule from localport Any to0-18999,19001-65535. UDP and other profiles untouched. MUST restore its localport Any during cleanup, in addition to deleting temporary allow rule. First exception command rejected action match syntax without mutation; corrected command result in network-sleep-firewall-exception.log. No firmware change; listener80361 and capture5267 remain active. Physical retry still pending.


### Physical failure and correction
PC logged ETH1 exactly once from192.168.50.2, reply sent, then connection closed during sleep. User reports restart on wake. Serial: foreground_suspend resumed lights=ready,0 sleep/473 fallback slices (USB attached), followed by boot_fault3 bus fault, app=yes, PC0x00757cd4, safe mode. Confirmed launcher/safe-mode screenshot network-sleep-after-fault.png. Router suspend released backend but left established=true; read's buffered-data path bypassed failure guard and accessed retired backend. Fix sets established=false before cancellation/close, so reads and writes return CANCELLED even when close needs retry. Existing EOF draining unchanged. New actual-router regression fails before fix; Ethernet/Wi-Fi read-before-status, failed-close/retry, close/reconnect pass after. Four suites pass (router, provider cleanup, standby HAL, terminal). Standard cross-build passes stack/USB/flash gates, resident1312444B/libc49176B unchanged. Candidate and installed/readback-verified UF2 SHA48A36603C1C47B63CE5EC85EC44D856B79B8D4DD9CF7B35CE82BC72B7D67ABC1 in outputs/PicoOS Beta - Network Wake Fix - 2026-11-24. No app/controller/ABI/layout changes. Startup and physical repeat pending.


Corrected installation complete: readback PASS, captured restart boot_fault0/safe_mode=no, display/keyboard/radio/SD ready; normal icons verified in network-sleep-fixed-launcher.png. First post-flash captures showed header without icons; ordinary logged restart restored full launcher (no new fault), retained as observation. New60minute test listener51284: network-sleep-corrected-echo.log/stop; passive serial21199: network-sleep-corrected-serial.log/stop. Local listener checks pass; no corrected physical tokens yet. Do not reuse expired/closed sessions80361 or5267. Temporary network and firewall cleanup obligations unchanged.


### Acceptance and cleanup — PASS
User combined report: good. Corrected log: ETH1 on connection3 from192.168.50.2 then ETH2 on connection4; WIFI1 on connection5 from192.168.2.21 then WIFI2 on connection6. Each RX/TX exactly once, no duplicate/failure token, new socket per wake. Serial confirms Ethernet-only connects36/35ms, Wi-Fi-only7492/4288ms, two paused/resumed lights-ready cycles, normal app return0, no restart. Both active-TCP physical gates closed. USB remained attached: hardware sleep0, fallback211/207; no power claim. Listener51284 and capture21199 stopped cleanly. Restored80B wired.cfg hash413894AF... then restarted idle Pico. Elevated cleanup updated exactly1 original pwsh block back to localport Any and deleted exactly1 temporary allow; readback verifies both. Evidence network-sleep-firewall-restore.log, network-sleep-restored-wired.log, network-sleep-cleanup-startup.log and launcher screenshot. Final short capture17066 completed. TCP terminal saved record differs from original (after hash89D66FBE...), and last captured route is Wi-Fi only; user still needs UI restoration to original route and192.168.1.101:64000 CRLF. No USB private-data writes performed.

