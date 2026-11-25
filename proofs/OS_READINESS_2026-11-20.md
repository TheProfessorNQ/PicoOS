# OS readiness follow-up — 2026-11-20

Target: standard Pico 2 W in the PicoCalc, factory keyboard firmware, everyday
ABI0.22. User requested remaining unattended OS work. This is a bounded recovery
check and capture-service separation, not a new full storage/SMB acceptance matrix.

## Current checklist

`docs/FIRMWARE_READINESS.md`, `docs/PREHARDWARE_AUDIT.md` and
`docs/UNATTENDED_TEST_PLAN.md` now distinguish accepted evidence, specific remaining
physical tests and genuinely unfinished software. Their former accumulated text
is retained in the corresponding HISTORY documents. The capture document also
preserves its historical deployments separately. No accepted evidence was removed.

## Safe runtime memory observations

Added task-context libc snapshots: arena, allocated/free arena bytes, unclaimed
linker headroom and the minimum available total observed at snapshot times.
FreeRTOS heap/stack data remains separate. Periodic shell logging and completed
network-job snapshots observe recovery without printing from the network worker.

The Pico SDK's outer allocator mutex is retained. Newlib's previously no-op
internal malloc hooks now share a resident recursive mutex with mallinfo and
_sbrk(0), preventing a snapshot from racing the other core's allocator metadata.
No allocation or logging occurs while the snapshot holds this lock. A linked
binary audit checks the actual malloc/free/realloc/mallinfo lock calls, not just
source declarations. Dependencies, allocator algorithm, app ABI and flash layout
are unchanged; no heap/stack guard was lowered.

Telemetry test image SHA-256:
`4DF7DC53D9B1FF81DAAC98C363D54603D724BE2A2922655E56190D8929786B46`.
BIN 1,157,284 bytes (+608 from the preceding DHCP image); initial libc headroom
49,628 bytes (-212). Standard build, stack/scratch/flash guards and linked lock
audit pass. Full flash backup/install/readback preserved offset0x120000 onward:
`31D3DD2098E6D899C616BD26C87C567E81B0B101459D873D1C223849896675E0`.
Startup reports display/keyboard/radio/SD ready, fault0 and no safe mode.

## Actual bounded service run

Evidence directory: `build/os-readiness-20261120/`.

1. Record baseline resources.
2. Three cycles of the existing SHARED exchange diagnostic (65,537-byte
   roundtrip and conflict/cancellation fixtures), followed by PRINT_CAPTURE to
   the authorized PC listener and a post-operation memory observation.
3. Two foreground Network Files launches: export16 bytes into
   Shared/usb-transfer-test, then import PC NESTED/hello.txt (27 bytes).
4. Download both imported files independently over USB and compare with the
   original PC share file. Close all clients/listeners and return to the launcher.

All operations completed successfully. Each captured print contains16,644 bytes
with SHA-256
`1B462EB57FB143CD860D67337D1ED19DCB11A63D066143D422331B2C97F61ADF`,
matching the established reference. No physical print was sent.

Both imported copies and `C:/SMB_TEST/Browse/Nested/hello.txt` match SHA-256
`90A5F974D9C1BC38C4F4A98C591B7186EF6AF255B6D17E3DFDE4857BC98F231B`.
The native app returned status0/app0 both times; import elapsed217 and208ms.
Normal recent-app saves advanced settings sequence221 to223. Existing user
files, app packages, pins, network settings and printer selection were preserved.

| Observation | Baseline | After SD/print cycles | After each native SMB workflow |
|---|---:|---:|---:|
| libc allocated | 1,100 | 1,100 | 1,100 |
| libc free in arena | 3,472 | 3,472 | 32,144 |
| libc unclaimed | 45,056 | 45,056 | 16,384 |
| libc available total | 48,528 | 48,528 | 48,528 |
| FreeRTOS free | 24,024 | 15,696 | 15,696 |
| FreeRTOS recorded minimum | 24,024 | 15,696 | 15,424 |

The first worker creation explains the one-time RTOS allocation; later cycles
recover to the same free total. SMB grows libc's reusable arena, but allocated
bytes and total available memory return to baseline. Observed minimum libc
availability was44,080 bytes; this is sampled, not a continuous allocation peak
or a largest-contiguous-block guarantee. Recorded free stack minima after native
SMB: shell6,560, network2,488, keyboard2,736 and maintenance2,688 bytes.

The existing max_key_dispatch_us counter spans an entire foreground launch in
these traces and is not interpreted as physical input latency. Screenshots pause
foreground execution and likewise are not timing/flicker evidence. This short run
shows no accumulation in the exercised workload; it does not prove arbitrary
long-duration behavior, every NAS/printer, or physical power-loss recovery.

## Screenshot-only service

Everyday firmware now builds LCD capture independently of test input. The default
profile exposes CAPS/SNAP and rejects KEY even if a host bypasses client checks;
its keyboard code excludes the remote-input consumer. The explicit
`-RemoteInputForTesting` variant retains bounded taps. USB Keyboard output to a
computer is a different app-scoped service and is unchanged.

The updated PC client queries CAPS before use and rejects old unsupported
protocol snapshots rather than guessing. Host protocol tests pass for both
variants, including disabled-input rejection, no queued event, subsequent capture,
maintenance exclusion, close/disconnect/timeout and original tap lifecycle.
All ten frame-decoder cases pass. No framebuffer or new display task was added.
The Windows screenshot GUI remains future work; the PowerShell client is usable.

## Final capture-only installation

Final everyday UF2 SHA-256:
`C7DFB99A9DF2F33D83684D2F802DE0620DC2CB3FA32962FBA97327E636281BCE`.
BIN1,157,172 bytes: +496 from preceding DHCP firmware, -112 from the telemetry
remote-input image. Initial libc headroom remains49,628 bytes. All stack, scratch,
allocator-lock and flash guards pass; the linked image excludes remote_ui::take.
Only the active standard target was built. No package/ABI/dependency/layout change.

Installed with full flash backup, verify/readback and unchanged app-region hash
31D3DD20 above. Startup shows everyday native launch and all required devices
ready, fault0/safe_mode=no; wired link remains down with saved settings unchanged.
Actual USB checks pass:

- CAPS returns `OK CAPS SNAP`.
- Verified LCD capture shows the normal root launcher.
- Direct KEY08 request returns `ERR DISABLED`; the session remains usable.
- PC key client refuses before sending any key command.
- PUI/PFT mutual exclusion and reopen pass in both directions.
- Subsequent PFT download of the imported27-byte file matches the original hash.

Promoted to `outputs/PicoOS Everyday - Pico 2 W.uf2`. Previous DHCP and telemetry
images remain backed up in the evidence directory. The remote-input test variant
is still available explicitly; do not expect key injection in the final everyday
image. The Windows screenshot GUI is not implemented by this change.

Remaining work is the specific physical checks and scoped optional integration
in FIRMWARE_READINESS.md. No new paper printing, live host-keyboard injection,
BOOTP assignment, network-adapter changes, accessory admission, power-cut test,
STM32 flashing or Plus build was performed.

Final idle snapshot on C7DFB99A: libc used1,100, available48,528; RTOS free/min
24,024 before lazy network-worker creation. All serial clients/listeners closed;
Calc left at the root launcher. Documentation links and promoted output hash
verified. No claim of multi-hour soak or continuous memory-peak measurement.
