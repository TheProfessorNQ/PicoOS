# Overnight Wi-Fi, transport and local exchange verification

Standard Pico 2 W in the user's PicoCalc, factory STM32 firmware, original
SanDisk Ultra 32 GB SD, COM11. Mainboard USB-C and Pico data USB remain connected;
batteries are absent. Work continues the unattended session of November 16.
No PC/CMM interface, routing, firewall, printer profile, or STM32 was modified.

## Changes and deterministic checks

- Wi-Fi configuration availability no longer depends on the first asynchronous
  join succeeding. Joins/DHCP have a 30-second deadline; failed attempts back off
  2, 4, 8, 16, then 30 seconds. Link loss stops SNTP, discards pending old time,
  and reconnects. A successful connection resets backoff.
- A 3 KiB FreeRTOS task polls every 250 ms, independently of foreground apps
  and the serialized network-job worker. It never touches SD or feeds watchdog.
  Allocation failure is explicitly logged and retains shell-loop polling.
- WallClock uses a mutex for coherent AON/source/offset access across tasks.
  Deterministic tests compile the real clock/network code and cover startup
  failure, stuck DHCP, backoff boundaries/cap, reconnection, stale queued time,
  clock failures and 30,000 concurrent read/update operations.
- Radio loss invalidates TCP/print sockets. A disconnect generation also catches
  an outage that ends before the next foreground/spool poll. Print TCP output
  errors are reported rather than silently waiting for a later stall.
- New tests compile the actual device print/TCP backends with controlled lwIP
  and FatFs doubles: short SD writes, sync errors, allocation exhaustion,
  connection timeout, exact ACK accounting, zero-window timeout, FIN, radio loss,
  reconnect, routing errors, callback detachment, handle reuse and buffered EOF.
- Host suite: 109/109 passes (`build/overnight-final-host.log`). No dependency,
  application ABI, package format, or app-arena size change.

## Physical Wi-Fi recovery and diagnostic correction

`WIFI_RECOVER` runs a known resident fixture through the ordinary native app-task
handoff. It requests only the Pico's radio disconnect, observes the down state,
and requires both link-up and a newly received NTP update. The waiting shell
does not poll NetworkTime. No router or PC interface is taken down.

Initial run passed in 5.997 seconds. The second run lost USB before completion.
Inspection found the new diagnostic called sleep without refreshing watchdog;
its up-to-60-second wait could therefore exceed the eight-second watchdog.
The correction refreshes watchdog only inside the diagnostic's finite deadline.
The same omission was corrected in the existing bounded PRINT diagnostic. This
does not relax foreground watchdog behavior or add background keepalives.

Corrected runs: 7.913, 7.162, 8.156 and 9.934 seconds, all with down/up and fresh
NTP observed. Logs: `network-recovery-fixed-cycle1/2/3.log` and
`transport-image-recovery.log` under build. The last two exceed eight seconds.
Firmware startup after updates reports all devices ready, no fault or safe mode.

## Controlled live printer/TCP endpoints

`scripts/network-test-listener.ps1` bound 192.168.2.6 (Wi-Fi 4) on TCP
19100–19103. No firewall changes were needed. The explicit `TRANSPORT` command
reads only the staged private-IP test endpoint and runs on the app task. It does
not alter saved printers, stage a document or send another physical page.

| Check | Actual device result |
|---|---|
| Exact printer transport | 4,096 bytes, all ACKed, 2.958 s |
| Peer reset | I/O error in 46 ms; 2,048 bytes had entered the local send queue |
| Receiver stops reading | TIMEOUT in 15.186 s after 8,400 queued bytes |
| New connection after failure | Exact 4,096 bytes, all ACKed, 206 ms |
| Public TCP stream, fragmented echo | 4,096 sent and received, exact bytes |

Both received printer streams and the TCP echo have independently checked SHA256
`C8F5D0341D54D951A71B136E6E2AFCB14D11ED8489A7AE126A8FEE0DF6ECF193`.
Logs: `build/transport-device-first.log`, `build/transport-listener-first.log`.
Listener sockets close in finally; no background listener is intended to remain.
The whole endpoint matrix passed a second time (`transport-device-repeat.log`
and `transport-listener-repeat.log`): reset 41 ms, stall 15.214 s, recovery
stream 110 ms; all three exact-byte hashes again match. The staged endpoint
file was removed afterward using its verified SHA256.
After further Wi-Fi recovery, native PDF creation and PRINT_CANCEL still pass;
cancellation reports zero bytes sent out of 16,644. TCP acknowledgement proves
delivery to the receiving stack, not physical printing or durable printer storage.

## Actual SD exchange through the worker

Restricted `SHARED` uses the existing `DeviceExchange`, `Files`,
`SdExchangeProvider` and `NetworkWorker`. It bypasses only the human picker,
with fixed test-source and newly created destination names. It binds the real
Network Files identity, never another application's private directory.

First run passes:

- One-entry-at-a-time directory enumeration finds the fixture; traversal above
  Shared is rejected.
- Import 65,537 bytes to
  `/data/9ba3915b16a948ea89efb96e605d1603/unattended-00000000046ad615/roundtrip.bin`.
- Export the imported data to
  `/shared/usb-transfer-test/unattended-00000000046ad615.bin`.
- Both transfers execute on the real worker, returning to a native app task.
- Existing export target is rejected and retains its original hash.
- Cancel after opening and writing a partial transfer leaves neither the final
  destination nor its `.picoos-*.part` staging file.
- The app task retains 11,520 stack bytes at the measured low-water point.

USB downloads of both outputs and a new source Stat independently match SHA256
`d96db8728920b0bbbf53048193bce0238a30a7d7d01b16ecd1c1c892d972bedb`.
PC copies: `build/shared-import-proof.bin`, `build/shared-export-proof.bin`.
Log: `build/shared-validation-first.log`. Completed test copies are retained
for inspection; the source remains unchanged. No NAS/SMB claim is made.

After a confirmed BOOTSEL-to-application restart, CLOCK, RESOURCES, FILES,
LOADER, PDF, SHARED, PRINT_CANCEL and WIFI_RECOVER all pass again. Loader uses
its saved XIP image; CLOCK restores -300/source flags 5; cancellation sends
zero bytes; Wi-Fi recovers with fresh NTP in 7.208 seconds. The second Shared
run creates `unattended-00000000058c3a5c` and its matching exported `.bin`,
again independently checked against the original digest. No `.part` remains.
App-task stack minimum on this run is 11,536 bytes free.

Final printer catalog download SHA256 remains
`63eadc18622bfd86675861412417fbf75e0c11782df2de3c2cea91e028c773cc`:
both saved profiles and the Brother default are unchanged.

## Final builds and resource measurements

Final printing UF2 SHA256:
`CEFE383CBBE38EDFB091F3682382E42C5D25AA5812CD46429AC41EDF5278FD79`.
Printing BIN is 1,044,176 bytes, 8,160 above the prior clock-corrected image;
this includes restricted diagnostics. Public app ABI and the 192 KiB app
arena are unchanged. All standard-target modes pass stack, flash-safety and
minimum-libc-headroom gates; Plus is deferred.

| Mode | Resident BIN bytes | Initial libc headroom |
|---|---:|---:|
| Stage 1 | 1,020,136 | 50,512 |
| Stage 2 | 1,043,600 | 50,444 |
| Recovery | 1,043,832 | 50,444 |
| Storage validation | 1,043,984 | 50,444 |
| Printing validation | 1,044,176 | 50,440 |
| File-exchange validation | 1,043,960 | 50,444 |
| Combined validation | 1,044,344 | 50,440 |

After the final mixed smoke matrix: shell stack 4,992 free, scheduler heap
15,696 free/minimum, network-worker stack 4,808 free, keyboard 2,744 free and
maintenance task 2,476 free in the final capture. These are this workload's measured margins, not
proof of worst-case SMB memory usage. Software restart reports watchdog_reboot
because the SDK uses that mechanism; boot_fault=0 and safe_mode=no. No further
unexpected restart occurred after correcting the diagnostic wait.

Final diagnostic review accepts maximum-length IPv4 plus CRLF and requires
actual queued bytes plus at least 15 seconds before classifying a stall test as
passed. The full eight-test matrix above used 4F388E90...5BE484EF; these narrow
diagnostic changes produced intermediate image 6BF2C322...95F3422E. Its initial PC
connection timed out at 10.004 seconds with zero bytes; the listener accepted
nothing. The firmware returned an error normally, CLOCK still passed, and an
explicit Wi-Fi recovery passed in 7.723 seconds. A subsequent endpoint run
passed all device checks and exact-byte hashes (stall 15.207 s), but the reused
PC listener reached its 120-second lifetime during its final intentional wait.
That host-process exit is not a clean overall run. The cause of the initial
reachability timeout is unconfirmed.

Fresh-listener follow-up after restart (`transport-device-restart1.log`) also
times out waiting for acknowledgements at 15.195 seconds after queuing 4096
bytes. It returns normally without resetting the OS. An unchanged-mode run
then passes without reconnecting Wi-Fi: first transfer 10.806 seconds, retry
105 ms, exact echo and all PC hashes pass (`transport-device-detail.log` and
`transport-listener-detail.log`). This is intermittent, not a resolved cause.

Restricted TRANSPORT_FAST temporarily disables radio power saving and restores
the recorded previous mode (10555714); no persistent setting is changed. On
F109F7C1...EB49DE, its matrix passes with a 2.912-second first transfer and
restore_result=0 at RSSI -63. After another confirmed restart, ordinary
TRANSPORT at RSSI -64 passes with a 312 ms first transfer, 187 ms retry,
16.963-second stalled-receiver timeout and exact echo. Both fresh PC listeners
finish cleanly. Logs: `transport-device-fast1.log`, `transport-listener-fast1.log`,
`transport-device-radio-default.log`, `transport-listener-radio-default.log`.
These samples do not establish power saving as the cause; production policy
is unchanged. Packet capture was unavailable without OS administrator access;
no firewall, interface, route or capture configuration was changed.

Final CEFE383C...278FD79 also attempts to restore PM if the temporary mode
change itself reports failure. All 109 host tests pass again; all seven standard
firmware modes pass their build gates. Final build evidence is in
`build/overnight-final-host.log` and `build/overnight-*-build.log`.

## Limits and next human checks

These are actual integrated hardware results, distinct from host fault models.
They do not prove every router/DHCP/DNS failure, sustained outage, NAS dialect,
authentication failure, arbitrary power loss, SD wear/media failure, visual
responsiveness or a physical printer's rendered page. Ordinary feature gates
remain locked. The initial malformed-wait diagnostic result is not a pass.

Morning priority is the saved printer display/default and already printed page,
PDF Maker's actual Print button, and the Shared picker in Network Files. Live
SMB additionally needs a designated disposable share and account. Custom STM32,
Bluetooth peers and physical accessories remain separate hardware projects.

## Final deployed-image smoke and cleanup

CEFE383C...278FD79 boots with display, keyboard, radio and storage ready,
boot_fault=0 and safe_mode=no (`overnight-handoff-startup.log`). CLOCK,
RESOURCES, FILES, cached-XIP LOADER, PDF, zero-byte PRINT_CANCEL and WIFI_RECOVER
all pass on this final image (`overnight-handoff-*.log`); fresh NTP recovery is
6.320 seconds. Removed only the fixed endpoint configuration after matching its
SHA-256. Final USB Stat confirms the original Shared fixture and printer catalog
retain the digests above. No extra physical print job was submitted.

All seven refreshed firmware ZIPs pass manifest verification; see
`build/overnight-package-verification.log`. Final idle health on the deployed
image: shell stack 4,992 free, scheduler heap 15,696 free/min, network worker
7,168 free, keyboard 2,744 free, maintenance 2,476 free. The earlier Shared
workload's 4,808-byte network-stack margin remains the stronger high-water
measurement. Capture has ended; controlled listeners are closed. The Calc is
left at the launcher on restricted printing firmware, with both cables and
SD card connected and batteries removed.
