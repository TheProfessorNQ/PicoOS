# Mainboard PSRAM foundation - 2026-11-17

Scope: standard Pico 2 W software foundation only. No device access, flash,
PSRAM traffic, Ethernet traffic or physical verification in this session.
Installed temporary demo and prepared restricted E93FA817 candidate remain
unchanged. The canonical design is `../docs/MAINBOARD_PSRAM_PLAN.md`.

## Implemented

- `calc::expansion::Coordinator`: bounded synchronized metadata, explicit
  physical-profile admission, independent device leases and one transaction
  ticket. The aligned profile admits memory plus W5500 concurrently, but never
  concurrent transfers. Unknown wiring and generic SPI/I2C in that shared
  profile fail closed. Active leases block profile changes. Stale tickets cannot
  end a newer transaction. Handle counters never wrap into old identities.
- Real firmware adapter uses a Pico critical section only around metadata,
  never device I/O. Boot preloads GP20 high before output enable and leaves
  J703 untouched. The bare-Pico runtime lab excludes that board-specific action.
- Existing SPI/I2C drivers acquire the exclusive legacy profile before touching
  pins. PIO exhaustion, abort and bounded I2C completion release ownership.
  Unowned shutdown no longer remuxes somebody else's pins. I2C address narrowing
  is explicit after the existing 7-bit-range check. Existing dormant W5500
  initialization goes through the guarded SPI HAL; it cannot bypass admission.
- `calc::memory::BufferedBank`: internal service core with an opaque allocation
  handle, granted bounds and 4 KiB maximum synchronous read/write. Bus busy
  before I/O leaves data usable. Provider errors quarantine the allocation;
  the caller must release it and explicitly recover/rebind the backend. Failed
  writes may have modified a prefix and are never reported as successful.
  Cleanup refuses to invalidate a buffer during a synchronous transfer.

The buffered core is serialized by its foreground owner. The coordinator's
metadata synchronization protects different devices/tasks, not arbitrary
concurrent calls into the same bank or HAL instance. The eventual ABI adapter
must preserve that ownership and coordinate cancellation/cleanup. All callbacks
must return with hardware deselected/quiescent before the bus ticket is ended.

## Host evidence

Release host build and all **118/118 tests pass** (21.64 seconds for the suite).
Logs: `build/psram-foundation-host-full.log` and
`build/psram-foundation-host-tests.log`.
After correcting two Arm-only enum/integer conditional-return warnings, all
four new targets rebuilt and passed again (0.86 seconds). Evidence:
`build/psram-foundation-final-host.log`.

Four new test executables:

1. `calc_expansion_bus_tests`: unknown/invalid profiles, both generic conflict
   orders, shared lifetime leases, duplicate owner, active release/profile
   refusal, stale completion/lease handling, and two threads performing 20,000
   transfers with no overlapping physical-bus ownership.
2. `calc_buffered_memory_tests`: full 8 MiB simulated storage written and
   independently read in 4 KiB blocks with per-block address markers and
   Ethernet turns between reads. Checks busy retry, invalid/overflowing spans,
   last-byte access, allocation-specific bounds, partial-write failure,
   quarantine, explicit recovery, stale release and idempotent reset.
3. `calc_expansion_safety_tests`: compiles the actual firmware boot adapter
   against fake GPIO/critical sections. Confirms only GP20 is touched, its high
   latch precedes output enable, and memory/SPI remain denied at unknown profile.
4. `calc_expansion_hal_tests`: compiles the actual firmware SPI/I2C HALs with
   fake SDK peripherals. Confirms denied requests do no pin/controller work,
   old HAL cannot drive the aligned shared profile, failed initialization
   releases ownership, competing cleanup leaves pins untouched, and injected
   FIFO/I2C failures plus successful I2C completion cleanly release resources.

These are software/fake-peripheral tests. They do not validate actual RAM,
signal timing, DMA, MISO release, a TCP session or the physical adapter.

## Firmware build and discovered limitation

The first command used `scripts/firmware.ps1`'s default Debug configuration.
Its unchanged `Loader::compact_pins` failed the existing 8 KiB stack-frame
guard at 14,576 bytes. Evidence is preserved in
`build/psram-foundation-firmware-debug-failure.log`. No stack guard was relaxed
and no flash-loader code was changed in this task. Investigate the large
aggregate workspace reset/Debug temporaries separately; this is a build failure,
not an observed physical crash. Full Debug validation is NOT claimed.

The standard Pico 2 W Release cross-build PASSED, including stack, flash-safety,
libc headroom and resident flash-budget checks. This is the ordinary build with
validation features `none` and no Stage 2 fixture header, NOT a replacement for
the matched restricted acceptance kit. Log:
`build/psram-foundation-firmware-release.log`.

- Resident BIN: 1,033,912 bytes / 1,114,112-byte engineering budget.
- Hard flash boundary: 1,179,648 bytes; libc allocation headroom: 50,204 bytes.
- Release `Loader::compact_pins` frame: 1,160 / 1,536 bytes in its stack audit.
- UF2: `build/firmware-pico2w/picoos.uf2`.
- SHA256: `DAC5A2AC816C416FD20CAF972B05720ED742AA03D6AE5A3AE5AEF1FF98364670`.

Unused internal service code may be removed by linker garbage collection; the
ordinary image does not instantiate the buffered bank or advertise it to apps.
These build measurements do not prove physical timing or runtime memory margins.
The installed demo, saved restricted restore and prepared restricted candidate
were rehashed unchanged: `6733099A`, `F3EC2829`, `E93FA817` respectively (full
hashes in `PROJECT_TRACKER.md`). No generated kit or device was updated.

## Remaining work

- Bounded PSRAM PIO driver with autonomous CE deassertion and timing/FIFO proof.
- Restricted, explicit connector-profile admission and chip-health test route.
- Public buffered-memory ABI/SDK, real foreground cleanup/F10 integration,
  Windows emulator provider and a native conformance fixture.
- Aligned SCK21/MOSI2/MISO3/CS5/reset28 transport and reviewed W5500 module.
- Physical memory identity/full-range/retention, electrical/timing, app cleanup
  and combined memory/network integrity tests. Generic accessories stay
  exclusive unless their exact profile is proven.

The native app ABI remains 0.20. No app package, allocation budget or dependency
changed, and this build does not make PSRAM available to current applications.
