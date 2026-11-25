# PicoOS STM32 Management Protocol

Latest2026-11-23 controller build5354010F enables normal RTC/soft-off services
automatically. Protocol1.3 and guarded power tokens are unchanged. Short Power
uses SUSPEND_UI bit12 and the existing request counter; LCD PWM zero blanks the
backlight without cutting Pico power. STOP remains opt-in volatile test behavior.
See SHUTDOWN_SERVICE.md and SUSPEND_SERVICE.md for current acceptance; older
build/admission descriptions below are historical.

Current combined build:0x53540106. Command0x34 `POWER_REQUEST` has empty request
payload and a five-byte reply: status, then monotonically advancing uint32LE
short-press sequence (zero skipped on wrap). Reads and retries do not consume
it. It advances only with admitted hardware power support while running. RP
input session synchronization baselines it; subsequent changes request resident
shutdown without injecting a keyboard event. Stock long press is unchanged.

Status: **Provisional protocol 1.3; portable codec/model implemented and a
endpoint integrated into the stock-derived controller candidate. RP input and
actual F103 RTC consumer implemented. Physical validation remains pending.**

The active candidate preserves legacy registers and multiplexes framed requests
alongside them at0x1f. Non-consuming identity register0x0f distinguishes it from
stock before sending any frame. Build0x53540103 advertises RTC only because a
real F103 register driver is attached; input-only0x53540102 does not. Power/GPIO
commands remain unsupported and their physical adapters are not enabled.
See `../controller/stock/README.md` and `STM32_STOCK_ROADMAP.md`.

Protocol 1.2 adds debounced Caps Lock to KEY_NEXT modifier byte bit 4 and STATUS
flags byte bit 5. Physical modifier bits 0..3 remain Alt/Ctrl/left Shift/right
Shift. The active RP driver requires exact minor 2; the uninstalled 1.1 candidate
is intentionally superseded. Held snapshots retain their two-page shape; status
must match both pages' next-sequence and overflow counts before accepting Caps.
Lock state resets with controller key state and is independent of legacy scan
timing. This avoids double toggles during RP reset/recovery. Frames stay 32 bytes.

This is the private I2C contract between PicoOS on the RP2350 and the planned
PicoOS controller image on the PicoCalc STM32F103R8T6. Applications never send
these commands. The resident PicoOS driver owns the bus and translates useful
state into OS services.

The complete firmware scope and safety gates are in `STM32_FIRMWARE_PLAN.md`.

## Transport

- I2C slave address remains `0x1F`.
- One request is an I2C write containing exactly one complete frame.
- PicoOS then performs one fixed 32-byte I2C read. The response frame occupies
  its authenticated encoded length and all remaining bytes must be zero. This
  avoids guessing a variable slave-response length; nonzero padding is rejected.
- Frames are at most 32 bytes so neither side depends on a large Wire buffer.
- Multi-page snapshots use explicit page numbers rather than oversized frames.
- All integers are unsigned little-endian.
- No receiver may cast untrusted bytes directly to a C or C++ structure.
- Transaction ID zero is reserved for `SESSION_SYNC`. Ordinary requests use
  `1..65535` only.

## Frame

| Offset | Size | Field |
|---:|---:|---|
| 0 | 2 | Magic bytes `0x50 0x43` (`PC`) |
| 2 | 1 | Protocol major, currently `1` |
| 3 | 1 | Command |
| 4 | 2 | Transaction ID |
| 6 | 1 | Flags |
| 7 | 1 | Payload size, `0..22` |
| 8 | N | Payload |
| 8+N | 2 | CRC-16/CCITT-FALSE over the preceding bytes |

CRC parameters are polynomial `0x1021`, initial value `0xFFFF`, no reflection,
and no final XOR.

Known flags are:

- bit 0: response;
- bit 1: error response.

The error bit is invalid without the response bit. Unknown flags, wrong major,
bad lengths, nonzero padding, and CRC failures are rejected. A response repeats
the request command and transaction ID. Every response payload begins with a
one-byte `PicoOsStm32Status`; an error response contains a nonzero status.

Protocol-minor and structure-length fields permit additive compatible changes.
An incompatible major is never guessed or silently treated as the stock
ClockworkPi register protocol.

## Commands

The portable header `controller/include/picoos/stm32/protocol.h` is the numeric
source of truth. Protocol 1.2 uses these groups:

| Range | Purpose |
|---|---|
| `0x01..0x03` | Identity, coherent controller status, and RP session sync |
| `0x10..0x11` | Sequenced key events and held-key snapshot pages |
| `0x20..0x22` | RTC read, set, and invalidate |
| `0x30..0x33` | Protected soft-off, cancel, and heartbeat |
| `0x40..0x43` | Backlights, PMU telemetry, headphone state, diagnostics |
| `0x50..0x54` | Optional allowlisted low-rate GPIO |

There is deliberately no scheduled-wake or RTC-alarm command.

## Initial response shapes

Exact page payloads will be frozen before the controller driver is enabled. The
following mandatory semantics already constrain both implementations:

- **Identify:** status, protocol minor, firmware semantic version, build ID,
  capabilities, and response structure length.
- **Session sync:** transaction zero plus a nonzero 32-bit RP boot nonce. The
  endpoint clears only its duplicate/replay window, echoes the nonce, and does
  not change controller state. The RP client must complete this exchange before
  any ordinary command. Repeating the identical sync after a lost response is
  harmless.
- **Status:** coherent generation, controller/power state, last wake/reset or
  shutdown reason, key-event availability/overflow, RTC validity, headphone
  state, backlight state, and fault summary.
- **Key next:** status, available flag, sequence, controller timestamp, physical
  key ID, press/release transition, and physical modifier snapshot.
- **Key snapshot:** status, next sequence, overflow count, page index, and a
  page of the complete held-key bitmap. PicoOS repairs its input state after a
  gap before accepting more events.
- **RTC read:** 12 bytes: status, validity, oscillator state, pending flag, then
  little-endian 64-bit epoch seconds (zero when invalid/pending). Timezone
  and calendar conversion remain PicoOS responsibilities.
- **RTC set/invalidate:** explicit request plus status response. Set never arms
  an alarm.
- **Power prepare:** status, nonzero short-lived token, and expiry interval.
- **Power commit:** the matching token. It is accepted only while prepared and
  before expiry. A stale, duplicate, malformed, or wrong token is
  non-destructive.
- **Power cancel:** abandons a prepared operation and returns to running state.
  The RP transport uses the same serialized session as keys/RTC and sends no
  power command without SOFT_OFF capability. Its resident transaction prepares
  only after storage is quiesced/unmounted. A failed COMMIT acknowledgement is
  ambiguous: keep writers excluded and require recovery, never blindly remount.
  The stock-derived input/RTC candidate still advertises no SOFT_OFF capability.
- **Heartbeat:** refreshes an explicitly armed backlight fail-safe lease. Expiry
  may darken backlights and record a diagnostic but may not reboot or remove
  Pico power.
- **Backlight set:** exactly two bytes, LCD then keyboard, each a normalized
  level from 0 (off) through 255 (maximum). The V2.0 board adapter maps each
  level to rounded `level * 240 / 255` at 10 kHz, retaining the stock adjustment
  ceiling. A zero target drives static low and stops its PWM timer. Command
  acknowledgement accepts the model target; it does not acknowledge a physical
  write or measure light output. Status backlight bytes are these model targets.
- **Telemetry:** two coherent pages repeat the snapshot generation. Page zero
  carries capture time, validity bits, battery/external-power flags, percentage,
  charger state, and battery/VBUS millivolts. Page one carries system
  millivolts, signed battery milliamps, fault/last-interrupt flags, and warning
  thresholds. A read before the first PMU sample reports invalid state, and an
  unsupported measurement keeps its validity bit clear.
- **Diagnostics:** bounded pages contain fixed-width counters with page and
  version metadata.
- **GPIO:** description enumerates stable logical channels, capabilities, safe
  value, and current state. Configure accepts only allowlisted direction/pull
  combinations; reads/writes are direction checked; input edges latch rising
  and falling bits until explicitly acknowledged. Soft-off, hard-off, reset,
  and communication-fault cleanup restore every channel to its declared safe
  state. The protocol never accepts STM32 port/pin numbers and advertises the
  GPIO capability only when a physically reviewed allowlist is installed.

## Power safety invariant

Session synchronization, reading status, polling keys, malformed input, an
unsupported command, a CRC failure, a repeated transaction, and loss of the
RP2350 heartbeat can never remove Pico power. A normal soft-off requires a valid prepare response followed
by the exact unexpired commit token after PicoOS has quiesced and unmounted the
SD card. Low-battery and PMU safety shutdown remain separate controller-owned
paths and may intentionally bypass that handshake.

## Current implementation boundary

2026-11-21 RTC stage: RTC_READ has12 bytes: status, valid(0/1), oscillator
(0 starting,1 LSE-ready,2 fault), pending(0/1), then little-endian64-bit UTC
seconds. Invalid/pending time has zero seconds. RTC_SET/INVALIDATE acknowledge
queue admission, not completed persistence; a subsequent valid nonpending
readback confirms the write. Accepted years are2000..2099. I2C callbacks never
wait for oscillator or hardware writes. The foreground adapter uses a32767
prescaler, bounded RSF/RTOFF sequencing and two backup validity words, preserves
a known valid counter across core reset, and refuses a foreign RTC clock source
without resetting the backup domain. Lost oscillator or incomplete write is
invalid time. RP uses its same protocol transaction owner under the keyboard
I2C lock, avoiding replay collisions with key reads. No new app ABI is needed.

The portable C11 frame codec and C++20 behavioral model are implemented and
host-tested, including bounded PMU snapshots and a fixed-capacity logical GPIO
allowlist. The raw endpoint also handles corruption, every truncated length,
exact duplicate replay, transaction-ID misuse, bus recovery, and reset-stale
power tokens. The RP client retries a lost response with the same request and
validates command, transaction, flags, status, padding, and CRC. It refuses
ordinary commands until a nonce-echoed session sync succeeds, preventing a
post-RP-reset transaction counter from colliding with the controller's replay
window. The physical I2C callback is now connected to the capability-selected
input consumer in the standard Pico 2 W build; the matched stock-derived F103R8
candidate also cross-builds. These have not been flashed. A portable
callback-based hardware boundary now requires explicit capabilities and output
permissions; every physical output defaults disabled. Its host fixtures prove
reset bootstrap, held-key reconstruction, stale-token rejection, GPIO safe
state, failed-output retry, and backlight-off/Pico-off/Stop ordering. These
portable callbacks alone do not establish board access. The stock fork now
scans its real keyboard and the RTC stage accesses actual F103 registers;
controller accessory GPIO, new power rails and sleep modes remain unimplemented
board integrations. The separate backlight board
adapter now implements PA8/TIM1 and PC8/TIM3 output, with fake-peripheral host
tests and a non-flashable real-core link proof. It is not enabled in a device
image. Other board-register adapters and physical testing remain pending.

The first-contact `DiagnosticRuntime` selects a separate server profile at
construction and supplies an empty `HardwarePolicy` with no public method for
enabling outputs. That profile accepts only `IDENTIFY`, `STATUS`,
`SESSION_SYNC`, `KEY_NEXT`, `KEY_SNAPSHOT`, and `DIAGNOSTICS_READ`. Every other
command is rejected as `UNSUPPORTED` before command dispatch. Its identify
response advertises only key-event, held-snapshot, and diagnostic capabilities.
That standalone DiagnosticRuntime proof remains a non-flashable scaffold.
The active stock-derived candidate instead attaches the same restricted server
profile to stock scanning/board support and adds debounced events and Caps.
Physical proof still follows factory recovery. No real RTC/soft-off/GPIO adapter
is enabled by the key-event integration.

## Controller updater PU/1 — build-only implementation, 2026-11-21

This is a separate resident receiver protocol, not an application ABI or stock
keyboard register. No current installed/prepared everyday image enables it.
The existing0x1f PB8/PB9 I2C connection is proposed for exclusive OS maintenance.
Flash mutation runs in the standalone foreground loop, never an I2C ISR. The
implemented polled I2C1 adapter uses8MHz PCLK1, clock stretching, no DMA/interrupts,
and requires a STOP after each complete request before a separate reply read.
The RP adapter must allow flash erase clock stretching (up to the bounded100ms
backend wait), hold the keyboard bus exclusively and use bounded I/O timeouts.
Transport setup/bus resets do not discard the receiver's update ownership.

Documented64KiB F103R8 layout1:

| Range | Purpose |
|---|---|
| 0x08000000..0x08001fff | 8KiB resident updater; ordinary protocol cannot erase/write it |
| 0x08002000..0x0800fbff | 55KiB separately linked keyboard application |
| 0x0800fc00..0x0800ffff | 1KiB validity metadata page |

No option-byte writes, bank swap, hidden flash or two-image rollback. The actual
flash backend admits only deviceID0x410 and reported64KiB. It bounds every page/
halfword, verifies operation status/readback, relocks, and disables further
mutations after an uncertain busy timeout. It uses an interrupt-independent
cycle timer, with a secondary finite spin bound. MMIO adapters assume reset HSI
8MHz; the resident reset path now establishes that clock explicitly; do not call them from
the72MHz stock application unchanged.

Every packet is exactly32 bytes, explicit little endian:

| Bytes | Request | Reply |
|---|---|---|
| 0..3 | `PU`, version1, command | `PU`, version1, command OR0x80 |
| 4..7 | Nonzero session; zero for STATUS | Current receiver session |
| 8..11 | Command argument | Contiguous payload bytes accepted |
| 12..27 | Command payload | Result/state/error/reserved0, length, imageCRC, buildID |
| 28..31 | CRC32 of first28 bytes | CRC32 of first28 bytes |

CRC32 is reflected IEEE polynomial0xedb88320, initial/final XOR0xffffffff.
Result values: OK0, Busy1, Argument2, Session3, Offset4, Integrity5, IO6, State7.
Receiver states: Idle0, Invalidate1, Erasing2, Receiving3, Verifying4,
Committing5, Complete6, Failed7. State/result are distinct; an accepted COMMIT
request is not completed installation. Malformed frames are never dispatched;
the I2C adapter returns0xff padding instead of an old successful response.

- STATUS1: argument/payload/session all zero. No mutations.
- BEGIN2: argument=image length, payload=imageCRC/buildID/deviceID/layoutID
  (four32-bit fields). Nonzero session/build, even length256..56320 required.
  An exact duplicate does not restart erasing; a conflicting session is busy
  until completion/failure. Retrying a failed attempt requires a new session.
- DATA3: argument=offset, payload16 bytes; final unused bytes must be0xff.
  Sequential,16-byte-aligned offsets only. Duplicate accepted bytes are read
  back and compared; they are not programmed twice. Changed duplicates fail.
- COMMIT4: argument/payload zero. Accepted only after the complete image;
  foreground verification streams256-byte blocks, checks CRC and SRAM/Thumb
  reset vectors, then programs metadata. Exact duplicate commit is harmless.
- CANCEL5: argument/payload zero. Leaves recovery active after invalidation;
  it does not promise an old image or undo a completed commit.

BEGIN first erases and verifies the complete metadata page, then erases/verifies
application pages one per poll. The old image can remain bootable if power fails
before metadata invalidation and before any application modification. After
that point no partial image is bootable. Metadata bytes0..31 encode magicPCU1,
layout, device, image length/CRC/build, headerCRC over24 bytes, then commit marker
0xa55a3cc3. The marker is written last, in two checked halfwords. Boot admission
rechecks the whole application, not just the marker. CRC detects corruption;
it is not a signature or authentication mechanism for hostile firmware.

Update package `.pcu`:40-byte header followed by exactly the application bytes.
Ten32-bit fields are magicPCUF, format1, header size40, device0x410, layout1,
base0x08002000, length, imageCRC, buildID, headerCRC over36 bytes. It contains no
resident updater or option bytes. Never flash it as a raw factory image.
The host packer accepts the linked ELF, not a raw BIN. It verifies ARM ELF32
load addresses, bounds, overlaps and executable reset entry, reconstructs the
payload and checks its vectors. A plausible reset address alone cannot prove
the image was linked at the new base: the old/new ranges overlap. The actual
relocated ELF payload matches the pinned objcopy BIN byte for byte.
The sender's caller decodes this header and checks the exact file length before
binding a payload-only source. Sender preflights the entire payload/CRC/vectors
before BEGIN, streams16-byte chunks, retries lost/malformed replies up to8 times
with50ms spacing, and has a180s total deadline. It rejects stale sessions,
inconsistent progress and changed files. After COMMIT may have arrived it learns
the outcome instead of falsely reporting cancellation. Callback I/O itself must
also be bounded. It does not automatically enter recovery mode, reboot either
processor or restart a failed update itself. The boot-only PicoOS caller now
supplies entry, retained request, recovery, archive and identity confirmation;
see `CONTROLLER_UPDATE.md`. Live Settings update is not implemented.

The984 power-cut cases cover every erase/halfword operation in replacing a512B
fixture, with failure before, partially through and after the operation, then a
fresh successful retry. Full55KiB capacity, package corruption, register faults,
wire loss, source mutation, partial/overlong I2C writes, STOP/NACK, overread and
bus recovery are separately covered. These are host checks, not physical proof.

### Resident boot and application admission additions (2026-11-21)

Single-byte register0x0f followed by STOP returns resident identity `PU`,1,1,
build0x50550101, layout1 (12bytes; safe two-byte signature probe permitted).
This distinguishes recovery from the stock-derived application's `PS` identity.
The other short legacy queries return0xff; the RP rejects0xffff keyboard probes.

- BOOT6: zero session/argument/payload, only idle/failed/complete and fully
  bootable image. Foreground waits100ms after acceptance before handoff.
- HOLD7: zero session/argument/payload; suppresses the ordinary three-second
  boot window and cancels a pending BOOT. No flash mutation.
- ENTER8: application-only, nonzero session, argument0, payload four32-bit
  fields: app base, layout, device, expected application build. The application
  acknowledges then requests reset after200ms in foreground. Duplicate session
  does not move the deadline; conflicting requests are Busy. DR9/10 preserve
  explicit entry intent; resident clears them without touching RTC DR1/2.
- RTC admission9: application-only, same guarded fields, argument1. Enables
  the real RTC adapter until controller reset, with no flash or PMU operation.
  Rejected while ENTER is pending. Candidate-only USB CONTROLLER_RTC runs this
  through the RP keyboard mutex and refreshes the ordinary capability session.
- INSTALLED10: zero session/argument/payload; returns fully verified committed
  length/CRC/build in the normal descriptor fields. It does not change the
  receiver's working transaction and avoids unnecessary rewrite after reset.

- Power admission11: application-only, same guarded fields; argument1 admits
  soft-off without STOP, argument3 admits soft-off with STOP. Requires prior
  RTC admission and no pending ENTER. Permission is volatile until controller
  reset. It is not a power-off command; the separate prepared token/COMMIT
  transaction and actual board readiness are still required.

Build0x53540105 uses capability bits9 (updater entry),10 (RTC admission), and11
(power admission). The SOFT_OFF capability appears only after admitted board
readiness, not immediately upon receipt of command11. Restricted RP commands
CONTROLLER_POWER / CONTROLLER_SLEEP use the same guarded wire session; SHUTDOWN
binds the launcher-only transaction. See SHUTDOWN_SERVICE.md.
RTC capability itself appears only after admission. Standalone53540103 remains
the older RTC-enabled reference, not the combined initial-install application.
The application echoes maintenance session/build in replies; the resident keeps
its receiver session for ordinary recovery replies. No app ABI is changed.
# Normal controller services — 2026-11-23

Stock-derived controller5354010F enables RTC and ordinary soft-off by board
startup policy. No host maintenance admission is required for normal operation.
The RTC and SOFT_OFF capability bits still reflect their real hardware readiness;
clients must continue checking them. Existing prepare/commit/cancel ordering,
token expiry and duplicate protection are unchanged. Short Power remains the
separate suspend event. STOP remains an explicit volatile test-only permission.
Older admission descriptions below apply to operator-admitted proof profiles.

