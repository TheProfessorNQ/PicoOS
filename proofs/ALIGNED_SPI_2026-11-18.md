# Private aligned SPI handoff — 2026-11-18

The figures below record the first handoff checkpoint. The later operation-level
and cleanup checkpoint is recorded in `W5500_CLEANUP_2026-11-18.md`; its current
firmware and isolated-kit hashes supersede the initial figures below.

Offline software evidence only. No Calc, serial port, accessory, Ethernet cable,
installed firmware or physical SD card was accessed. Standard Pico 2 W only;
Pimoroni development remains deferred.

## Implemented

`firmware/src/hal/aligned_w5500_spi.*` supplies a private W5500 transport with
clock GP21, MOSI GP2, MISO GP3, CS GP5 and explicit reset GP28. Initialization
requires the coordinator's aligned profile and a W5500 transaction before any
GPIO changes. PIO allocation failure unwinds ownership without GPIO activity.
The GPIO claim spans GP2..GP21, rather than the legacy contiguous SPI trio.

Every turn restores mux, direction, idle output and normal MISO synchronization.
Both selects are inactive before handoff; a completed/aborted transfer stops its
state machine before releasing its ticket. The last received byte is followed
by a full bit-period guard before stopping, allowing the final high phase to
end. Full-word FIFO writes place each outgoing byte in the high eight bits;
received autopush bytes are taken from the low eight bits. Calls are bounded
to 4096 bytes, with existing session accounting across chunks and timeout.

An explicit reset uses GP28, never the shared clock GP21. It restores SPI
transport health only; the caller must reinitialize the W5500 register/network
state. Close cannot steal a memory transaction: it retains its resources and
returns busy for later retry. Clock changes fail closed.

`SerialPsram` has an explicit private shared-candidate mode. The resident
`MainboardMemory` owner continues to construct the default isolated mode.
Shared mode restores the PSRAM configuration on every burst after another
engine's turn. Common pin restoration lives in `aligned_spi_pins.hpp`.

## Verification

- All **128 host tests pass**, 13.57 seconds: `build/aligned-spi-wire-host.log`.
- Actual aligned HAL tests: profile/lease rejection, GPIO claim range, 4 KiB
  FIFO loopback, read dummy bytes, write-only drain, partial timeout quarantine,
  busy cleanup, reset pin/timing and clock-change rejection.
- Actual PSRAM and Ethernet HALs together: same and different fake PIO blocks,
  opposite initialization/cleanup orders, repeated transfers, mux/sampler/FIFO
  restoration, rejected competing calls with no I/O, timeout then memory use,
  reset recovery, and no two enabled state machines at once.
- Source-level interpreter reads the actual accessory SPI PIO instructions:
  verifies MSB-first wire output and independent input byte packing for 1, 3,
  17 and 4096 bytes, FIFO backpressure, final low-clock TX starvation and the
  four-cycles-per-bit divider assumption. This is not an electrical simulation.
- Standard Release: `build/aligned-handoff-firmware.log`, BIN **1,037,032**,
  libc headroom **50,000**, shell **1064/2048**. Stack/flash safety gates pass.
  UF2 SHA256 `51A471DBD3C17EACA719F9198D7AE0C7D1884F6F918E5FC41AA3745BB2C114CF`.
- Restricted isolated PSRAM Release: `build/aligned-handoff-psram-kit.log`,
  BIN **1,066,280**, libc headroom **49,932**, shell **1240/2048**. All gates pass.
  UF2 SHA256 `75B43C7AD9552EE786D43CABD4234680AC288EF66B24F86A767D3C10B41BFEF9`.
  This supersedes the earlier E092F706 isolated candidate, with the same three
  matching ABI0.21 fixtures. The ordinary image grew256 bytes and isolated
  image144 bytes from the preceding checkpoint. Unused aligned Ethernet
  functions are linker-discarded; these numbers do not budget a live shared
  Ethernet backend.

No ABI/dependency/app package changes in this tranche. All23 native packages
were rebuilt for ABI0.21 in the preceding PSRAM API checkpoint.

## Remaining gates

The legacy W5500 backend still uses its original exclusive transport. No
runtime profile, automatic probing, app capability or shared hardware test
command activates this private candidate. Physical module/rail/select/MISO,
memory integrity and Ethernet coexistence remain unproved.

Before binding the candidate to the TCP backend, address operation-level bus
contention. A W5500 socket operation spans several SPI frames; a busy result
between pointer update and command issue cannot simply be retried as though
nothing happened. Existing TcpStream treats most transport errors as fatal.
Use a bounded owner/operation policy and preserve cleanup on failure rather
than broadly converting RESOURCE_BUSY into WOULD_BLOCK. Also preserve cleanup
failure reporting: the legacy backend currently has a void shutdown contract.

The isolated PSRAM kit is the next physical gate. Keep the existing demo,
restricted restore and E93FA817 combined kit with their matching ABI0.20 apps.
