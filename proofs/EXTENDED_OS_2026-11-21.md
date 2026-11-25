# Extended OS development proof — 2026-11-21

Stage: software candidate, standard Pico 2 W, provisional ABI0.26/layout4.
No connected hardware was accessed or flashed. RS-232 remains future work;
Pimoroni Plus, Universal Remote and Gage appearance were not developed.

## Delivered behavior

- Routed asynchronous DNS, TCP/SSH hostname profiles and Windows simulator
  lookup. Ethernet uses its configured DNS first, then Wi-Fi resolves afresh
  within the connection deadline. Existing connections are never replayed.
  UDP A/CNAME/default DNS bounds, source/ID checks, timeout, cancellation and
  retained ownership on failed cleanup are covered. No implicit public resolver.
- HID gamepad output (16 buttons/four axes) alongside keyboard/mouse/media.
  Both BLE and Classic hosts use the same selected-peer public API. Classic
  uses an OS L2CAP adapter because the pinned convenience API accepts inbound
  channels too early and hides send results. The adapter rejects inbound HID,
  checks each send, handles GET_REPORT/report protocol and bounded neutral close.
  Synchronous can-send callbacks drain iteratively, not recursively on the radio
  stack. Classic report mode only; no boot protocol or LED output reports.
- Generic BLE client: service/characteristic discovery, copied read/write/
  command/subscription requests, one operation in flight, bounded events,
  visible overflow and timed cleanup independent of slow foreground drawing.
- Classic RFCOMM client: explicit saved host, unique SPP service lookup or channel,
  copied MTU-chunked transmit, ordered receive ring and credit backpressure.
- External BLE/Classic HID input: explicit saved device, authenticated reconnect,
  bounded descriptors and raw reports. App-owned input, not global key injection.
  Profile storage survives until upstream connection cleanup; role switching,
  late security events and cancellation do not reuse freed descriptor memory.
- Settings pairing now stores authenticated Classic peers/aliases, supports
  numeric comparison and displays passkeys to type on another keyboard. It
  rejects unauthenticated/legacy PIN pairing. Forget removes the actual key.
- Generic BLE server profile/RX/TX storage is allocated only while open. Core
  Bluetooth HCI memory remains statically accounted; dynamic optional HID pools
  are enabled only in BTstack's allocator translation unit. No dependencies changed.

## Verification

- Full final host build and **192/192 tests passed**, 161.26 seconds. Logs:
  `build/extended-final-host-build.log`, `build/extended-final-host-tests.log`.
  Controlled radio tests compile the real resident adapters and feed their
  BTstack events; they are not real-radio interoperability tests.
- All **27 native apps** rebuilt/validated; all27 stack checks pass.
  SSH's stack reservation increased to28,672 bytes: entry13,208 + helper4,168 +
  required8,192 headroom fits. Logs `build/extended-native-apps.log` and
  `build/extended-app-stack.log`.
- Local SSH loopback using hostname `localhost` passed its normal and failure
  flows with the Debug build; no LAN credentials or devices were needed.
- Final combined Release firmware with everyday/storage/capture/controller-update/
  Bluetooth-data options passed flash, allocation, stack and SRAM-worker guards.
  Log `build/extended-final-firmware.log`.
- BIN **1,288,988 bytes**, versus preserved candidate1,210,772: +78,216 bytes.
  Engineering code boundary1,425,408; hard code boundary1,441,792; reservation
  remains1,572,864 bytes. Libc standing headroom **49,392 bytes**, above the
  unchanged49,152-byte guard by240 bytes. This is a tight static margin, not a
  measurement of active Bluetooth/SMB peak memory. Physical high-water remains.
- New package `outputs/PicoOS Extended Candidate - 2026-11-21` has43 checksummed
  files,27 ABI0.26 apps, exact4MiB clean UF2 and matching combined controller/PCU.
  `scripts/verify-coordinated.py` independently checks manifest coverage, app ABI
  and hashes, clean-flash block coverage/payload, and controller CRC/payload.
  The preserved ABI0.25 baseline also passes the same verifier (40 files).

| Artifact | SHA-256 |
|---|---|
| Current BIN | B941E6C3FCD192664A66707DA1BB0886CC8B299B55FA94210C5FD5861AFB799C |
| Same-layout UF2 | 5D2837330585A0059FF90E56ABA6B92336079EDB689C345B6C0640EE3A1A56CD |
| Clean-install UF2 | 4B8A96CECF6547D0190EC294E6D526C8AB7810FB20465DA5B1214D3C4C9FEDBE |
| Combined STM32 initial BIN | 6B60560ADA4A29D27AE2A69134E64DA8D33A4CA111CABE40B346FE7B620F5C9B |
| STM32 PCU | 21782634CA387EDABD67ADF30CED4338D83AF2BAF77DBB9FCC7DA91749078634 |

Controller software is unchanged from the preserved candidate: application50,696
bytes, resident6,340, build53540106/protocol1.3. Existing published Everyday
CFC4F738… and controller RTC66AFD335… hashes remain unchanged.

## Findings that cannot be closed by another host test

Correction after the user's J702 reminder: the lower header does expose STM32
PA10/PA9/PA12/PA11, shared with UART/USB paths. The earlier statement that no
controller GPIO is exposed was incorrect. Optional GPIO ownership, switch
isolation and recovery conflict review is reopened; the allowlist remains empty
until admission. See STM32_GPIO_INVENTORY.md for the corrected eight-pin map.

Printer restart review revisited the current bounded mDNS scratch, stack budget,
callback detachment and prior recovery proof. There is no new device fault record
to establish the reported home restart's cause. Existing safe-mode repaint and
fault-phase diagnostics remain; **the restart is not claimed fixed**.

Real BLE/Classic pairing, privacy reconnect, HID descriptor/counterpart support,
ordered transport behavior, radio coexistence and active memory peaks remain
physical gates. So do combined STM32 exact-unit recovery/RTC/power/wake/update
admission, simultaneous PSRAM/W5500 validation, and the specific outstanding
network/USB/recovery checks already listed in FIRMWARE_READINESS.md. Do not rerun
the completed unrelated app, pinning or control matrices.
