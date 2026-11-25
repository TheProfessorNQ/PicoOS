# PicoCalc mainboard PSRAM and expansion ownership

2026-11-24 current evidence: restricted shared-owner full8MiB/two-pattern test
with60-second holds passed while W5500 maintenance remained active. Paired65537B
RAM/TCP exchange passed independently on Calc and PC, including final retained-RAM
reread and cleanup0. Known working aligned wiring, cold start and10Mbps HALF.
Ordinary beta restored afterward; shared-owner everyday integration remains
separate from these now-accepted physical checks. Electrical timing/current,
long soak and cable-loss fairness are not claimed. Historical status below is
superseded for these checks. See ../proofs/SHARED_PSRAM_W5500_2026-11-24.md.

Status: **Public ABI 0.21, emulator provider, conformance app and restricted
isolated-profile controls host/native/cross-build verified, 2026-11-18;
first isolated full8MiB/two-pattern hardware integrity PASS on2026-11-18;
remaining hardware gates pending.** Standard
Pico 2 W is the active target; Plus work remains deferred. This corrects the
omission of mainboard PSRAM from the earlier accessory plan. Full memory-service
or shared-Ethernet acceptance is not yet claimed. The demo is backed up; the connected
Calc now runs the separate restricted isolated-memory test image.

## Implementation checkpoint

2026-11-21 shared-owner test route: the separate `shared-psram` kit binds both
real owners, preserves the aligned Ethernet lease, and starts memory disabled.
PSRAM_SHARED admits memory only through the restricted idle-launcher protocol
after an explicit wiring/cold-power assertion. PSRAM_OFF revokes it after clean
teardown; foreground or failed cleanup blocks gate changes. Reset loses
permission. Ordinary firmware still omits the shared memory owner. Host checks
and a standard-board cross-build pass; this is not shared physical acceptance.
See `PSRAM_TEST.md` for the exact restricted commands and remaining bulk-transfer,
timing, reset/cable-loss and fairness gates. The historical installed-image
statements below describe their dated sessions, not today's device state.

First isolated hardware integrity passed after a scheduler/PIO timeout-race
correction: both full8MiB address patterns, ID0d5d5332,115.336s, clean return.
Escape/F10 cancellation and a second complete run after both also passed
(114.924s), and reset again required explicit admission. See
`../proofs/PSRAM_HARDWARE_2026-11-18.md`. Memory Check0.2 also passed both full-bank
patterns with60s idle holds before each readback (235.261s). Longer environmental
soak, timing/rails and shared-bus physical checks remain separate gates.

Resident integration completed and cross-built, 2026-11-18: W5500Backend now
uses the aligned HAL with operation-level ownership, cached failures, retained
cleanup and explicit GP28 recovery. All131 host tests and standard/isolated
Pico2W plus separate RP2040 lab builds pass. Activation stays disabled and
the resident memory owner remains isolated. See
`../proofs/ALIGNED_W5500_RESIDENT_2026-11-18.md`. Subsequent isolated physical
integrity and cancellation results are recorded above; shared operation remains
unadmitted.

Private aligned transport follow-up, 2026-11-18: `AlignedW5500Spi` now implements
the candidate clock21/MOSI2/MISO3/CS5/reset28 mapping under W5500 leases and
transaction tickets. A shared pin-restoration helper and an explicit private
`SerialPsram::Mode::shared_candidate` restore mux/direction/sampling on each
turn. Actual-driver host tests cover same and different fake PIO blocks,
both acquisition orders, timeout recovery and cleanup. This does not activate
sharing: the resident memory owner still constructs the isolated engine and
no production profile is admitted. The later resident binding uses the aligned
transport. Operation scopes now hold ownership across register frames;
an end-to-end host test runs Device/TcpStream through the actual aligned HAL
and a byte-level chip model. The shared stream core now retains failed cleanup
obligations and blocks reuse until retry succeeds.
See `../proofs/ALIGNED_SPI_2026-11-18.md` for verification and remaining gates.

Newest 2026-11-18: `CalcBufferedMemoryApi` and the C++ wrapper now expose the
resident bank through query/acquire/read/write/release. Firmware and Windows
share the public adapter and foreground cleanup rules. The simulator has a
logical 8 MiB provider; Memory Check performs two full-bank address patterns,
polling input and painting only progress text. A separate `psram` feature kit
adds operator-only isolated admission, revoked by reset. See `PSRAM_TEST.md`.
Ordinary firmware has no buffered-memory capability or admitted profile.
All125 host tests, all23 native packages and both standard/isolated-test Release images pass. See `../proofs/PSRAM_API_2026-11-18.md`.

Later 2026-11-18: `app::MainboardMemory` now binds the engine/protocol to the
bank and foreground start/restore path. Open/close run under owned transactions;
failed initialization unwinds, failed cleanup retains ownership and blocks reuse.
Normal return and cooperative F10 converge on the existing joined-task cleanup.
All 122 host tests passed at that checkpoint. Public service/emulator/admission
were added subsequently above. See `../proofs/PSRAM_LIFECYCLE_2026-11-18.md`.

2026-11-18: the private protocol and exclusive PIO engine now compile and have
host timing/FIFO/failure coverage. All 120 host tests and the standard Release
firmware checks pass. The driver is dormant: no runtime admission, app service
or shared-W5500 transport. See `../proofs/PSRAM_DRIVER_2026-11-18.md` for exact
scope, timing, compiled-versus-linked distinction and the related stack fix.

- `sdk/include/calc/expansion_bus.hpp` and `sdk/src/expansion_bus.cpp` implement
  reviewed-profile admission, independent device leases and exclusive transaction
  tickets. Memory and W5500 leases coexist in the aligned profile; generic/old
  SPI and I2C cannot impersonate that device. Missing synchronization and unknown
  wiring fail closed. Profile changes and cleanup cannot steal an active owner;
  monotonically increasing identities reject stale completions and handles.
- `firmware/src/hal/expansion_bus.*` supplies the real, bounded Pico critical
  section for metadata only. Normal PicoCalc startup preloads GP20 high before
  output enable; bare-Pico labs skip this. No other connector pins are touched
  at boot. The dormant SPI/I2C HALs now acquire ownership before changing pins
  and release it on initialization failure/cleanup. Unowned shutdown is a no-op.
  Legacy direct SPI calls go through that guarded HAL and cannot bypass
  admission. The newer dormant W5500 binding uses the aligned owned transport.
- `sdk/include/calc/buffered_memory.hpp` / `sdk/src/buffered_memory.cpp` provide
  an internal one-bank service core: bounded offset reads/writes, unique handle,
  allocation limits, transfer arbitration and failure quarantine until release
  and explicit backend recovery. The public service adapter now wraps it and
  attaches it to foreground cleanup and the Windows emulator. Its owner
  serializes calls; the shared bus coordinator protects it against other devices.
- Four new host suites cover concurrent bus clients, a full simulated 8 MiB
  round trip interleaved with Ethernet turns, range/stale-handle/failure cases,
  actual boot GPIO ordering and actual SPI/I2C HAL failure/cleanup using fake
  peripherals. They do not simulate a real W5500 network or PSRAM electrical
  timing. All 118 host tests pass. See `../proofs/PSRAM_FOUNDATION_2026-11-17.md`.

**Next gate:** operator-assisted
isolated physical validation. Production remains unknown-profile with no
PSRAM capability. The private aligned SPI mapping/reset28 are implemented and
bound into the dormant resident backend, but runtime admission and physical
acceptance remain outstanding. Do not use the candidate
accessory table as tested wiring or promote the restricted test to production.

## Decision and scope

Treat mainboard PSRAM as a built-in, service-managed device under the same
resource ownership policy as physical accessories. Expose useful data storage
to apps, not raw PSRAM commands or a pretend directly addressable pointer.

The first implementation may hold an exclusive expansion-domain lease for the
entire memory allocation. The user explicitly accepts that an app using this
memory may be unable to use a conflicting physical accessory. Never revoke a
live allocation, reset an accessory or silently discard data to grant the other
request. Report the conflict and let the app release/save its working data.

Prefer a future PSRAM-aligned SPI wiring profile for new accessories. That gives
the W5500 a plausible shared-bus route after independent proof. Exclusivity is
the supported fallback, not a claim that simultaneous use is impossible.

## Evidence and the corrected inventory

The pinned ClockworkPi v2.0 schematic shows U301, ESP-PSRAM64H, with 8 MiB of
serial memory. This is separate from the deferred Pimoroni module's QMI PSRAM.

| Signal | Pico GPIO | Mainboard net | On J703? |
|---|---|---|---|
| Active-low select | GP20 | RAM_CS | No |
| Clock | GP21 | RAM_SCK | Yes |
| Serial input / quad IO0 | GP2 | RAM_TX | Yes |
| Serial output / quad IO1 | GP3 | RAM_RX | Yes |
| Quad IO2 | GP4 | RAM_IO2 | Yes |
| Quad IO3 | GP5 | RAM_IO3 | Yes |

Visual schematic review also confirms R302, a 10 kohm RAM_CS pull-up to
3V3_OUT. U301 VCC is on ALDO2, with C301 decoupling. Thus GP20 is not simply
floating while PicoOS ignores the memory. Still establish it explicitly high
before enabling shared-pin activity, preloading the output latch before output
enable. Verify actual board revision, rail sequencing and voltage: the pull-up
and memory supply are different named rails. Firmware cannot repair an unsafe
power-ramp or unpowered-accessory circuit by a lease alone.

The upstream hello-world CMake definitions independently confirm CS20, SCK21,
MOSI2 and MISO3. Current PicoOS's `available_external_memory()` uses the Pico
SDK QMI PSRAM interface and contributes no mainboard SPI memory on Pico 2 W.
`CalcMemoryApi` / `ExternalArena` return real CPU pointers; they cannot be
backed by U301 without changing their meaning.

Current accessory code instead uses SCK2/MOSI3/MISO4/CS5, and the old W5500
proposal puts reset on GP21. PIO solved the hardware-SPI0 conflict with SD;
it did not disconnect U301 or solve expansion electrical ownership.

## Options considered

| Option | Assessment |
|---|---|
| Keep PSRAM unused and deselected | Necessary safe baseline; leaves the memory benefit unused. |
| Keep old SPI wiring and switch pin directions per device | Possible only for reviewed accessories, but adds handoff complexity; GP21 reset still conflicts. Not preferred for a new adapter. |
| Align external SPI with PSRAM's serial signals | Preferred design candidate: ordinary shared clock/MOSI/MISO with separate selects, no data-direction swapping. Requires driver/profile migration and physical proof. |
| Quad PSRAM alongside the current expansion wiring | Rejected for the first version: GP4/GP5 become data, so GP5 can no longer remain a reliable external select. |
| Quad PSRAM with expansion physically isolated | Possible later performance experiment; no present need justifies another mode and recovery path. |
| Hardware bus switches or a separate accessory controller | Possible if later devices demand coexistence; not required for initial exclusive service. |
| Pretend SPI PSRAM is normal malloc/heap or executable memory | Rejected: ordinary pointers/instruction fetch do not reach these GPIO transactions. No SDK-only translation fixes that. |

## Preferred future wiring (NOT implemented wiring instructions)

PIO allows signal choices independent of the hardware SPI alternate-function
labels. The candidate new W5500 adapter is:

| Function | Candidate GPIO | Purpose |
|---|---|---|
| Shared SPI clock | GP21 | Matches U301 clock |
| Shared MOSI | GP2 | Matches U301 serial input |
| Shared MISO | GP3 | Matches U301 serial output |
| PSRAM select | GP20 | Onboard only, OS-owned |
| W5500 select | GP5 | High during every PSRAM operation |
| W5500 reset | GP28 | Independent of clock; requires module-specific idle pull-up/recovery proof |
| W5500 interrupt | Unconnected | Poll status initially |
| GP4 | Unused in this profile | Remains electrically connected to PSRAM quad IO2 |

Use serial-only PSRAM commands. GP5 is unused by the memory's single-bit
protocol, but is still physically its IO3 pin: never enter quad mode or send
quad-address/data commands in this shared profile. Do not send speculative quad
reset/exit sequences while an external device is attached. Require a complete
cold power cycle for the initial transition from unknown firmware; if a serial
probe fails, report unavailable rather than trying increasingly invasive modes.

Espressif specifies memory output release after deselection; WIZnet explicitly
specifies MISO high impedance when SCSn is high. These support shared-bus
feasibility, not proof about the user's W5500 Lite module's buffering, pulls,
unpowered behavior, cable length, rail budget or signal quality. Add/verify a
W5500-select pull-up so it stays inactive during boot/reset and GPIO handoff.

The old breadboard SCK2/MOSI3/MISO4/CS5/reset21 proof remains valid for that
standalone RP2040 setup only. Label it historical; do not silently retarget its
lab firmware. Do not fabricate a PicoCalc adapter from the old table without
reviewing this revised plan. No physical rewiring is requested in this session.

## Exclusive first release and later sharing

| Combination | First release policy | Later possibility |
|---|---|---|
| PSRAM plus LCD, SD, keyboard, Wi-Fi | Allowed by pin ownership; PIO/CPU/rail coexistence still tested | Normal supported operation after acceptance |
| PSRAM plus J703 SPI or I2C | Exclusive until a compiled physical profile is proven | Approved SPI devices can share transactions; generic wiring is never assumed safe |
| PSRAM plus W5500 on old reset21 wiring | No shared profile | Rewire to the candidate profile or stay exclusive with explicit physical handling |
| PSRAM plus W5500 on new aligned wiring | Both services not enabled together initially | Separate logical leases, serialized bus transactions; keep TCP session alive between turns |
| PSRAM plus GP0-only IR | No inherent PSRAM pin overlap | Permit after independent IR mux/power/PIO and simultaneous-operation proof |
| PSRAM plus unknown connected accessory | Do not probe/use PSRAM | Require disconnection or a reviewed isolating/profile circuit |

"Accessory not leased" does not mean "accessory electrically absent." J703
has no verified universal presence detector or controllable isolator. A simple
user-selected connector mode is required before memory first use: internal
memory with shared-pin accessories disconnected, or an approved accessory
profile. Unknown/default state leaves PSRAM unavailable and deselected. Do not
persist a claim that an arbitrary connector is empty across power cycles and
then auto-probe it. Confirm the physical configuration for the session; later
hardware detection/isolation may remove that step. No hot-plug guarantee.

In exclusive mode a memory lease blocks the whole J703 expansion domain,
including alternate I2C profiles, not just the lines used by serial PSRAM.
This conservative rule prevents a generic GPIO/I2C request from bypassing the
physical profile. Unrelated GP0 IR need not be banned merely because it is an
accessory. Physical restrictions are separate from logical allocation conflicts.

The public `Broker` already has hidden/service-managed endpoints and conflict
groups. The new resident `Coordinator` now serializes the shared expansion
domain beneath physical HAL calls; the public broker itself remains unchanged.
The existing W5500 backend and shell link polling cannot initialize SPI around
that guard. New memory/aligned-W5500 transports must use the same coordinator,
not create a second authority. Foreground lifecycle and restricted operator
admission are implemented; production profile UI remains future work. The
core alone does not establish physical admission.

For later shared operation, distinguish device leases from a short physical
bus lock. A PSRAM allocation may coexist with a W5500 TCP session, but only one
selected device may transfer. Both selects are high before changing speed or
engine state. Ensure output-disable/setup/hold gaps. Keep reset stable, bound
bus occupancy and scheduling fairness, and release the bus between chunks.
Never hold a mutex across app input waits or network deadlines. The generic
accessory endpoint must not expose PSRAM's select or reset/mode commands.

## Application service shape

Add a separate optional buffered-memory capability (final ABI names/version
chosen at implementation). Do not repurpose `CalcMemoryRegion.data` into an
offset and do not claim that the old external-pointer capability is available.

- Query configured capacity, availability and reason: absent/unverified,
  physical profile, resource busy or memory health. Query does not probe the
  chip or reserve PIO resources; acquisition can still report exhausted PIO.
- Acquire one app-scoped volatile allocation, returning an opaque handle and
  byte capacity. The app may subdivide it by offsets. No base CPU pointer.
- Bounded read/write by handle, offset and length, copying to/from internal
  SRAM. Begin with a maximum 4 KiB public call split into much smaller physical
  transactions, with measured scheduling/cancellation checkpoints. No caller
  buffer retained after a synchronous call.
- Validate owner/generation, overflow and complete range before touching pins.
  Read/write success means the full requested count; on hardware failure report
  the error and invalidate the allocation if integrity is uncertain. A failed
  write is not atomic and must not silently return success.
- Release explicitly or on app exit, failed launch, F10, fault/watchdog recovery.
  Quiesce transfers before reclaiming buffers or admitting another owner. All
  handles become invalid after reset; retained power is not persistent storage.
- Contents are initially unspecified, not guaranteed zero. No execution, DMA
  pointer, ordinary heap, or transparent SD-spill guarantee. Save durable data
  through existing private/shared file services.

Keep OS-critical state, radio/network stacks, framebuffer policy and ordinary
app heap/stack in SRAM initially. Hidden OS PSRAM use would defeat exclusive
accessory ownership. Do not retrofit existing apps or inflate their memory
requirements just to demonstrate the service. A dedicated conformance fixture
is the first client; later large documents/datasets can opt in with an SRAM/SD
fallback or a clear unavailable-memory message.

## Driver constraints and bounded timing

Use a dedicated PSRAM transaction engine, not `AccessorySpi::begin/transfer/end`
unchanged. The current HAL services byte FIFOs in a CPU loop, permits long
selected transactions, and deasserts select in software. Preemption could
therefore leave CE low far beyond the memory's refresh limit.

The reviewed Espressif specification requires CE-low no longer than 8 us,
CE-high between bursts at least 50 ns, and power-up initialization including
150 us stabilization and reset. Ordinary read 0x03 is limited to 33 MHz. Those
are constraints, not targets to maximize. Verify the fitted part/revision
before choosing final timings; do not copy overclock claims from examples.

Implemented private candidate: single-bit mode, read 0x03/write 0x02, at most
4 data bytes per transaction. Command/address/data take up to 64 clocks; the
whole CE-low path is 393 PIO cycles. At system 150 MHz, integer divider 2 gives
SPI 12.5 MHz and CE-low 5.240 us. Supported clocks are checked against a 7 us
bound, with a 1 us CE-high guard. Four bytes supersede the original eight-byte
planning example to fit a count, data and spare autopull word in the FIFO.
Split at capacity/1 KiB-page boundaries; a 4 KiB request is many CE pulses.

Design PIO to control CE and finish/deassert autonomously even if the CPU is
preempted. Preload the entire tiny transaction before assertion and pack words
so TX and RX fit their hardware FIFOs without CPU/DMA servicing while selected.
Prove every path has no blocking pull/push inside CE-low. Drain RX after
deselection; bound the host wait and abort safely. DMA is optional later, not
a substitute for proving that a stalled bus cannot starve refresh. Validate
read sampling phase, output release, clock idle and instruction-count timing.

This also permits a small constant scratch buffer instead of another large
resident allocation. Measure end-to-end throughput before choosing larger
bursts, fast-read commands, caching or quad mode. Do not promise a speedup over
SD for every workload or treat nominal clock rate as achieved app throughput.

## Implementation and acceptance queue

### Aligned W5500 transport follow-up (source review, 2026-11-18)

Changing pin constants alone is insufficient. Review of
`firmware/src/hal/accessory_spi.cpp`, `hal/serial_psram.cpp` and
`app/w5500_backend.cpp` identifies these concrete prerequisites:

- The legacy SPI HAL acquires `generic_spi`, claims a contiguous three-pin
  window from the old clock pin and initializes GPIO under an exclusive lease.
  The aligned device must use a reviewed `w5500` lease, compute its full GPIO
  range, and hold a transaction ticket before any shared-line mux changes.
- Both engines may claim different PIO blocks/state machines. A transaction
  must restore the correct mux, idle output levels, direction and timing before
  selecting its chip. Logical leases alone do not guarantee the pins still
  point at that engine after the other device runs. Prefer a single resident
  physical handoff implementation rather than duplicating ownership rules.
- Legacy SPI enables MISO synchronizer bypass; the PSRAM timing proof assumes
  normal synchronization. The aligned MISO pin would be shared, so restore the
  intended per-pin synchronizer setting on each handoff and verify both orders.
- Legacy SPI end/abort leaves its state machine enabled. That is not adequate
  for shared ownership: complete/disable the engine, restore idle clock and
  deselect both chips before releasing the transaction. Closing one logical
  lease must not leave the other device's next transfer using stale pin state.
- Keep W5500 reset on the separately reviewed candidate GP28, not GP21. A
  device reset must not reset the memory or invalidate its live data. Preserve
  the old loose-RP2040 laboratory route as a separate historical test setup.

Host tests should exercise opposite acquisition/transfer/release orders,
different/same PIO blocks, partial claim/init failure, abort during traffic,
clock changes, synchronizer restoration and both chip selects never active
together. Hardware still needs module/rail/MISO-idle and contention proof.
The private HAL, resident backend and host handoff coverage are implemented.
Runtime admission and physical acceptance remain; the isolated PSRAM kit does not
admit shared wiring. Host fake-PIO checks do not prove electrical timing or
actual W5500 network traffic.

Operation scopes are now implemented and host-tested: admission occurs before
the socket call, ownership persists between its SPI frames, and explicit end
releases even after an error. Do not hold the scope across a network wait or
socket lifetime. The resident adapter now binds this transport, translates only
pre-operation contention into a retry, and integrates fault/F10 cleanup with
retained leases. Core TcpStream close/reset/shutdown now preserve
failed cleanup, including partial opens without an app handle.
The resident provider restore hook now returns a result; Services propagate
failure and retry before starting a new app while refreshing its TCP capability.
This closes the former void-hook gap; the complete aligned-owner tests also
cover cached failures and explicit recovery. Physical acceptance remains separate.

### Staged acceptance

1. **Ownership first:** add explicit GP20 deselection, audited boot/rail rules,
   connector profile state and a resident, RTOS-safe expansion arbiter. Cover
   acquisition order, conflicts, initialization rollback, F10, faults, stale
   handles and no-side-effect rejection. Keep hardware capability disabled.
2. **Service and simulator:** define the optional buffered-memory ABI and SDK
   wrapper; implement a bounded simulated bank and conformance app. Test range
   overflow, boundaries, partial hardware failures, busy reasons and cleanup.
   Rebuild all in-repository contracts/packages for any ABI change.
3. **Private driver proof:** implement serial-only engine and ID/health checks.
   Test PIO cycle counts and FIFO bounds; cross-build standard Pico 2 W only.
   Check firmware flash, stacks, libc headroom and PIO resource exhaustion.
4. **Restricted physical PSRAM test, J703 disconnected:** verify rails/identity,
   address uniqueness across all 8 MiB, walking-bit/address and pseudorandom
   readbacks, page/end boundaries and long idle retention. Measure CE/clock
   timing and test under Wi-Fi/input/SD load, preemption, reset and cancellation.
   Destructive memory patterns are confined to the exclusively owned test bank.
5. **Exclusive app acceptance:** run the real conformance app; confirm conflict
   requests do not touch pins or destroy data, verify cleanup then the reverse
   acquisition order. Profile changes require no active lease/transfer and the
   documented physical disconnection/power procedure.
6. **W5500 candidate adapter:** review the actual Lite module/pulls/power and
   adopt aligned SPI/reset28 if approved. Generalize hardcoded SPI pin/CS/range
   assumptions, migrate the backend through the arbiter, and prove new wiring
   independently. Preserve the existing loose-RP2040 lab as historical evidence.
7. **Optional sharing proof:** add shared-device leases plus serialized bus
   transactions. Repeatedly hash PSRAM while sending verified Ethernet data;
   include idle MISO, CS timing, both orders, reset, cable/power loss, IRQ/RTOS
   load, cancellation, latency and no-starvation checks. Promote only this
   exact profile if it passes; keep exclusive fallback for others.

PSRAM work is an optional feature track, not a new prerequisite for using the
already-tested launcher/apps. Safe deselection and corrected pin inventory are
prerequisites for enabling physical expansion, even if PSRAM remains unused.

## References and review evidence

- Pinned ClockworkPi [mainboard schematic](https://github.com/clockworkpi/PicoCalc/blob/fdcfe2c87a56b6dbcd540e91de1161d483872af9/clockwork_Mainboard_V2.0_Schematic.pdf),
  PICO/U301/R302 and DEBUG/J703 blocks. Rendered locally with Poppler; inspected
  whole sheet and enlarged U301/module mapping. This is design evidence, not
  continuity/rail measurement on the user's unit.
- Pinned [upstream example pin definitions](https://github.com/clockworkpi/PicoCalc/blob/fdcfe2c87a56b6dbcd540e91de1161d483872af9/Code/picocalc_helloworld/CMakeLists.txt).
- Espressif ESP-PSRAM64/H v1.0, sections 2, 3, 5, 6, 8 and 10.5:
  [manufacturer datasheet mirrored by Adafruit](https://cdn-shop.adafruit.com/product-files/4677/4677_esp-psram64_esp-psram64h_datasheet_en.pdf).
  The original Espressif URL redirected to a documentation 404 during review.
- WIZnet [W5500 v1.1.0 datasheet](https://docs.wiznet.io/assets/files/W5500_ds_v110e-226ffec190c588b69f88d629789585e1.pdf),
  MISO/SCSn behavior and SPI timing; module-specific electrical proof still due.
- Local implementation review: `sdk/include/calc/external_memory.hpp`,
  `sdk/src/accessory_io.cpp`, `firmware/src/hal/accessory_spi.cpp`,
  `firmware/src/hal/accessory_spi.pio`, `firmware/src/app/w5500_backend.cpp`,
  `firmware/src/main.cpp`, and pinned SDK PIO GPIO-range claim API.

The initial planning session introduced no new runtime/build dependencies,
firmware changes or physical test results. The later implementation checkpoint
at the top of this document supersedes its software status only.

Documentation checks confirmed the ten affected documents reference this plan
and D-135 remains a single contiguous decision-table row. Pin-role comparison
confirms the candidate uses identical clock/MOSI/MISO, distinct selects and a
reset outside the memory pins. The 96-clock/4.8-us example is arithmetic only.
Existing demo, saved restricted restore and next restricted candidate hashes
remain 6733099A, F3EC2829 and E93FA817 respectively (full hashes in the tracker).
