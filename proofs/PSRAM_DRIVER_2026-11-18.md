# Private mainboard PSRAM driver — 2026-11-18

Standard Pico 2 W only. No Calc/COM access, flashing, rewiring or physical memory
test. App ABI remains 0.20. No dependency changes. This is an offline driver
checkpoint, not a claim that PSRAM or shared Ethernet is ready to use.

## Implemented

- `sdk/src/serial_psram.cpp`: bounded serial command/address/data framing,
  4-byte bursts, explicit end/page checks, 4 KiB maximum higher-level request,
  reset-enable/reset and ID read, manufacturer 0x0d + KGD 0x5d validation,
  partial-read/write error reporting and quarantine until explicit recovery.
  Only 0x03, 0x02, 0x66, 0x99 and 0x9f frames are admitted; no quad mode.
- `firmware/src/hal/serial_psram.pio`: eleven instructions, fully preloaded
  independent four-word TX/RX FIFOs, 32-bit left shift/autopull/autopush, a
  six-cycle bit loop with equal clock halves, autonomous CE deassertion and a
  terminal RX word followed by a permanent idle jump. CPU preemption does not
  extend the selected period. Software disables/reinitializes it for each burst.
- `firmware/src/hal/serial_psram.*`: PIO resource acquisition before pin
  manipulation, stable integer divider, checked preload, bounded completion
  wait, timeout quiescence and owned resource cleanup. Rejects changed system
  clocks before starting the next transaction. Uses only CS20/SCK21/MOSI2/MISO3.
- Admission requires an already selected memory transaction under the isolated
  profile. Unknown wiring, a lease without a transaction, and even the future
  aligned shared profile are rejected without pin activity. This engine does
  NOT yet implement handoff to the aligned W5500 driver. The owner must retain
  its memory lease while the engine is open and close it under a transaction
  before releasing the lease. No runtime UI/USB/profile activation exists yet.

## Timing and protocol evidence

The source-interpreted test reads the actual `.pio` file, rather than a second
hardcoded instruction list. It checks MOSI bit order, MISO packing, clock duty,
exact sample count, no FIFO starvation/backpressure, completion after CE-high,
and no further clock/selection activity while parked. Both eager and deferred
autopull schedules produce the same result. TX is preloaded once and RX is never
drained during the modeled execution; no CPU service is available.

Four bytes of data plus four command/address bytes take 64 clocks. CE-low is
`9 + 6*64 = 393` PIO cycles. The integer divider is `ceil(clk_sys / 120 MHz)`.
At the current 150 MHz system clock: divider 2, PIO 75 MHz, SPI 12.5 MHz,
CE-low 5.240 us. Supported system clocks are 60–300 MHz; the checked bound is
at most 7 us, below the datasheet's 8 us maximum. Clock is at most 20 MHz,
below the normal-read 33 MHz maximum. Final hold is eleven PIO cycles; a 1 us
CE-high delay follows each protocol transaction. Slow clocks are rejected.

This replaces the planning example of eight data bytes at approximately
20 MHz. Four bytes leave room for the count and a spare autopull word within
the four-word FIFO, and the integer divider avoids fractional duty jitter.
Calculated bounds are NOT measured electrical timing. Supply ramps, input
synchronizer effects, actual board/part identity and signal quality still need
hardware validation. The driver performs no speculative quad-mode recovery.

References: [Espressif datasheet, figure 6-7 and timing table](https://cdn-shop.adafruit.com/product-files/4677/4677_esp-psram64_esp-psram64h_datasheet_en.pdf)
and [Raspberry Pi SDK PIO instruction reference](https://datasheets.raspberrypi.com/pico/raspberry-pi-pico-c-sdk.pdf).
The ID diagram was rendered with Poppler and visually checked; it confirms
24 address clocks followed by manufacturer and KGD bytes. Only the first two
EID bytes are collected; this is not a complete unique-device identifier or a
capacity probe. The capacity assumption is the reviewed 8 MiB board part and
must be checked by destructive full-range patterns in the isolated hardware test.

## Verification

- Full host build and all 120 tests passed after the implementation and stack
  correction; final evidence is `build/psram-driver-final-verification.log`.
- New `calc_serial_psram_tests`: actual-source timing/FIFO model, exhaustive
  0.1 MHz steps across admitted clock range, byte ordering, boundary splitting,
  invalid ranges, wrong identity, each reset/probe failure, partial-transfer
  failure and explicit recovery against a simulated chip.
- New `calc_serial_psram_hal_tests`: actual HAL with fake peripherals checks
  ownership rejection before I/O, no GPIO change on PIO exhaustion, configuration
  agreement with the source model, complete preload before enabling, timeout
  quiescence, clock-change rejection and owned/idempotent cleanup. This is not
  a hardware peripheral emulator or a substitute for wire measurements.
- Standard Release cross-build, stack, flash-safety and memory gates pass.
  `build/psram-driver-firmware-final.log`: BIN 1,033,928 bytes, libc headroom
  50,204 bytes. UF2 SHA256
  `FFDFAF071EAA116647C9B3007C7FBA27DAE392BAA9C060B45CB6902A943023F3`.
  This ordinary image has no validation fixtures/features. The private driver
  compiles but unused sections are removed by linker GC; these numbers do NOT
  establish the final enabled-service footprint. PIO source assembles with the
  pinned pioasm 2.3.1. Engine open/close/exchange frames are 32/32/40 bytes.

## Separate stack correction

The earlier Debug failure in `Loader::compact_pins` was caused by assigning a
value-initialized aggregate to the static workspace: the unoptimized compiler
put the temporary on the stack. Destroying and value-constructing the same
workspace in place preserves initialization semantics without that temporary.
Existing real-loader relocation/compaction tests pass. Release frame remains
1,160 bytes. An isolated Arm compile with `-O0`, without `NDEBUG`, and the
unchanged 8 KiB warning guard passes at 1,216 bytes (was 14,576):
`build/psram-driver-debug-loader.log` and `.su`.

This is a focused unoptimized compilation using the generated firmware include
configuration, NOT a full linked Debug firmware validation. No stack budget or
warning was weakened. Resident Release BIN grows by 16 bytes from the foundation.

## Next work without hardware

Wire engine lifecycle to the buffered bank and foreground owner; add the
optional public ABI/SDK, emulator provider and native conformance fixture.
Create restricted, non-persistent physical-profile admission and a diagnostic
route. Rebuild in-repo consumers together on an ABI change. Keep physical
capabilities disabled until the planned isolated PSRAM tests pass. Migrate and
test the aligned W5500 transport before claiming simultaneous operation.
