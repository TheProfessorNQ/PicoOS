# PicoOS Emulator Enablement Changes

Status: **Planning handoff. The ABI 0.8 external-memory foundation described in
section 2 is implemented and accepted; the remaining emulator-specific work is
still a proposal.**

This document is a handoff for the core PicoOS conversation. It identifies the
platform changes needed to support native console-emulator applications while
preserving the existing `.capp` model and compatibility with both the standard
Raspberry Pi Pico 2 W and Pimoroni Pico Plus 2 W.

The initial target order should be NES, Sega Genesis/Mega Drive, and then SNES.
The Plus board's 8 MiB PSRAM and 16 MiB flash remove important memory limits,
but do not by themselves provide the application services, display bandwidth,
audio streaming, or CPU performance that emulators require.

## Compatibility requirements

- Keep the current `.capp` v0 profile unchanged. Existing packages must retain
  the fixed first-4-MiB XIP layout and 192 KiB application SRAM arena.
- Do not silently make a package unsafe on the standard Pico 2 W merely because
  it was installed or built on the Plus target.
- Keep hardware ownership in PicoOS. Emulator applications must not access the
  LCD, SD card, PWM, DMA, clocks, PSRAM controller, or second core directly.
- Add optional services through the ABI's existing append-only table and
  capability rules.
- Declare Plus-only resource requirements in package metadata so the launcher
  can reject an incompatible application before installation or launch.
- Continue to run one trusted foreground application at a time and reclaim all
  of its memory, audio, input, and performance resources when it exits or
  faults.
- ROM images are user-supplied content and must not be embedded in PicoOS or its
  emulator `.capp` packages.

## Current blockers

The present platform has the following emulator-specific limitations:

1. `.capp` v0 initialized data, BSS, heap, and stack remain limited to the
   192 KiB internal-SRAM arena. ABI 0.8 now lets a Plus app explicitly lease
   unused PSRAM as data, but packages cannot yet declare that requirement before
   launch.
2. The display ABI supports drawing primitives, text, and indexed4 images, but
   not a fast RGB565 or indexed8 scanline/frame transfer.
3. The audio ABI generates one square-wave tone. It cannot accept PCM samples.
4. The input ABI exposes only a small abstract key set and has no complete
   simultaneous-key state snapshot.
5. Private application files cannot enumerate or open a user-selected ROM
   library outside the application's data directory.
6. PicoOS has no application-facing performance policy. Emulator projects for
   the RP2350 commonly rely on clocks above the nominal 150 MHz.
7. Extra Plus flash above the first 4 MiB has no cache/storage contract.
8. The simulator models standard/Plus PSRAM capacity and lease semantics, but
   cannot yet model ROM selection, PCM backpressure, or the proposed
   high-throughput display path.

## Required platform work

### 1. Package resource requirements

Define a backward-compatible package-format revision rather than reinterpreting
reserved `.capp` v0 fields. The revision should be able to declare:

- required ABI version and service capabilities;
- minimum external-memory capacity;
- whether external memory is mandatory or only an optimization;
- minimum supported performance class, if performance classes are adopted;
- content types accepted at launch, such as `.nes`, `.sfc`, `.smc`, `.gen`,
  `.md`, and `.bin`;
- optional minimum bulk-display and PCM-audio service revisions.

The launcher must show a useful incompatibility reason before installation or
launch. A Plus-only emulator package may remain ordinary RP2350 code in the
existing XIP slot while obtaining its large working memory through a new ABI
service. A package-format revision is still needed so incompatibility can be
detected without executing the application.

Do not assign final format fields or capability-bit numbers until the package
validator, packager, launcher, simulator, and firmware changes are designed
together.

### 2. External-memory service — ABI 0.8 foundation implemented

ABI 0.8 appends optional `CalcMemoryApi`. It exposes one OS-selected external
data arena rather than a fixed PSRAM address or a general-purpose heap. Apps can
query total/available capacity, 16-byte alignment, and readable/writable/
volatile/external properties; request a minimum and best-effort preferred size;
release the exact pointer; and suballocate the granted region themselves.
PicoOS automatically reclaims an outstanding lease on normal return or fault.

The standard profile advertises no service. The Plus profile supplies the
detected PSRAM left after firmware-reserved PSRAM, while the simulator supplies
a deterministic 8 MiB Plus backing store. The contract is explicitly data-only,
non-executable, not zero-initialized, and carries no DMA-safety guarantee.
Hardware capacity, correctness, and performance remain physical validation
gates. A later package revision still needs to declare a minimum external-memory
requirement so the launcher can reject Plus-only apps before launch.

The loader should continue placing initialized data, BSS, heap, and stack in the
portable internal-SRAM arena. Emulator cores can explicitly allocate ROM,
framebuffers, save-memory mirrors, and other large data in external memory.
Performance-critical tables should remain in internal SRAM when their measured
access patterns justify it.

### 3. User-mediated ROM/content access

Do not grant emulator applications unrestricted SD-card paths. Add a
shell-mediated content service or launch attachment model that lets the user
select a ROM and gives the foreground app an opaque read-only handle.

The first useful contract needs:

- a launcher or OS file picker with extension/content filtering;
- open, close, read, seek, size, and stable identity operations;
- directory enumeration owned by the shell rather than arbitrary application
  traversal;
- optional streaming into an OS-managed PSRAM allocation;
- clear removal/ejection behavior;
- separate application-private storage for save RAM, settings, and save states.

ROM selection should work without repackaging the emulator. Save files should
be keyed by a stable ROM digest or another collision-resistant identity, not
only by the display filename. Recoverable replacement should be used for save
RAM and save states.

### 4. Bulk display service

Extend the display service with a synchronous bulk-pixel operation suitable for
scanlines or complete frames. The minimum useful operation is an RGB565 blit
with explicit width, height, source stride, clipping, and byte order. Indexed8
with a caller-supplied RGB565 palette is also valuable for NES-class systems.

The contract must define:

- whether the call consumes the source before returning or retains it for an
  asynchronous transfer;
- permitted source-memory classes and alignment;
- clipping and stride validation;
- frame/present semantics and exit-request handling;
- whether scaling is supported by PicoOS or remains the application's job;
- how display ownership and cleanup are restored after an app exits or faults.

The device backend should investigate 16-bit RGB565 LCD mode, DMA-assisted SPI,
scanline buffering, and safely increasing the display SPI clock. These changes
must be physically tested. At the current 25 MHz and three-byte pixel mode, a
256x240 transfer alone takes about 59 ms, limiting the theoretical rate to about
17 frames per second before emulator work is counted.

Target source sizes include NES 256x240, common SNES 256x224/239 modes, and
Genesis 256- or 320-pixel-wide modes. High-resolution and interlaced modes can
be deferred until the basic paths are proven.

### 5. Streaming PCM audio

Append a PCM-streaming facility to `CalcAudioApi`, or add a separate optional
audio-stream service. The shell must continue owning PWM, DMA, interrupts, and
buffer lifetime.

The initial contract should provide:

- signed 16-bit interleaved PCM;
- at least mono, with stereo included only if the PicoCalc output path and
  memory budget support it cleanly;
- a small set of supported sample rates reported by the service;
- nonblocking writes that report frames accepted;
- a query for available queue capacity and underflow status;
- explicit drain/stop behavior;
- unconditional cleanup on application return or fault.

The emulator must be able to pace itself from audio backpressure without
blocking the shell indefinitely. The simulator should model queue capacity and
timing even if host audio playback is initially optional.

### 6. Emulator-suitable input

Preserve the current abstract navigation keys, but add access to enough
physical/logical PicoCalc keys for console controls. Required functionality
includes:

- reliable key-down and key-up events for the full supported key set;
- a simultaneous pressed-key snapshot or `is_down` query;
- user-configurable mappings for D-pad, A/B, Start/Select, and, for later
  systems, X/Y/L/R;
- an OS-reserved exit or menu chord that the emulator cannot consume forever;
- identical logical behavior in the simulator.

The service should expose stable PicoOS key identifiers, not raw keyboard-MCU
register values. Text input and console-button input must remain distinguishable.

### 7. Performance and clock policy

The Pico Plus 2 W adds memory, not a faster processor. The upstream RP2350
emulator projects use elevated clocks as important reference points: NES ports
commonly use approximately 252 MHz, Genesis ports approximately 324-384 MHz,
and the current SNES project approximately 378 MHz. These are not automatically
safe PicoOS settings.

Add an OS-owned performance policy if measurement shows it is necessary:

- applications request a named performance class rather than programming PLLs
  or voltage directly;
- the OS may deny or lower a request;
- the shell restores its normal profile after exit or fault;
- performance classes are board-specific but their ABI meaning is stable;
- battery impact, audio/display clocks, USB/radio behavior, temperature, and
  long-running stability are validated on physical hardware;
- unsafe voltage/clock combinations are never exposed as normal app options.

The resident shell should retain ownership of the second core. A first emulator
port should not require an application to launch arbitrary core-1 code. If a
measured bottleneck later requires a worker facility, that needs a separate
bounded lifecycle and fault-recovery design.

### 8. Plus flash and ROM caching

PSRAM should be the first ROM location used on the Plus because it avoids flash
erase latency and wear. The 12 MiB of flash above the portable first-4-MiB
layout may later provide a persistent large-ROM cache, but only after defining:

- a non-overlapping partition separate from the resident firmware and `.capp`
  XIP slot;
- a power-failure-safe validity record and content digest;
- erase/program progress and cancellation behavior;
- flash-wear policy;
- cache eviction and coexistence with future OS storage uses;
- XIP/flash-operation coordination while application code is executing from
  the managed XIP slot.

This flash cache is an optimization, not a prerequisite for the first NES or
Genesis prototype.

### 9. Emulator application integration

Each imported emulator should be separated into a hardware-independent core and
a small PicoOS adapter. Remove or replace upstream code that owns clocks, DMA,
HDMI/DVI, SD, USB controllers, audio hardware, flash layout, or reset behavior.

For each emulator:

- compile the core as freestanding C/C++ under the existing application
  toolchain;
- route video, PCM, input, time, ROM access, and saves exclusively through the
  PicoOS ABI;
- retain or create a host test harness for deterministic core tests;
- track XIP, internal SRAM, external RAM, stack, and worst-case framebuffer
  usage independently;
- audit upstream and core licensing before importing source;
- use public-domain/homebrew test ROMs in automated or repository-hosted tests;
- never commit commercial ROM images, BIOS files, or copyrighted game assets.

NES should be the first integration target because it can validate the new
services with the smallest memory and CPU burden. Genesis should initially be a
Plus-only target. SNES should remain experimental until the Genesis port and
hardware performance measurements are complete.

## Proposed system support matrix

| System | Standard Pico 2 W | Pico Plus 2 W | Initial role |
|---|---|---|---|
| NES | Expected to be feasible after service work | Supported; PSRAM optional optimization | First integration target |
| Genesis/Mega Drive | Defer initially | Candidate; PSRAM holds normal ROMs and large buffers | Second target |
| SNES | Unsupported without PSRAM | Experimental candidate requiring performance validation | Third target |

Exact external-memory requirements must be derived from the selected cores and
measured rather than copied from board capacity. In particular, a board with
8 MiB PSRAM does not guarantee that one application can reserve every byte.
PicoOS and the PSRAM implementation require their own bounded overhead.

## Simulator and automated verification

Before physical emulator testing, add host coverage for:

- package rejection when required capabilities or external memory are absent;
- external-memory lease, exhaustion, release, and cleanup (implemented);
- read-only content handles, seeking, removal, and path-scope enforcement;
- RGB565/indexed8 clipping, stride, overflow, and undersized-buffer rejection;
- PCM queue backpressure, underflow, stop, and cleanup;
- simultaneous key state and mapping behavior;
- performance-request grant, denial, and restoration;
- save-RAM and save-state recovery after interrupted replacement;
- deterministic emulator smoke tests using legally redistributable ROMs.

The simulator now offers configurations representing both supported boards so
Plus-only behavior is not accidentally treated as portable.

## Physical verification gates

Do not describe emulator support as ready based only on host tests or firmware
cross-builds. On the user's PicoCalc with the Pico Plus 2 W, record at least:

1. PSRAM detection, destructive test of a safe test allocation, capacity,
   alignment behavior, and sustained/random-access bandwidth.
2. LCD RGB565 correctness, orientation, clipping, DMA behavior, tested SPI
   rates, tearing, and sustained frame rate for representative frame sizes.
3. PCM sample-rate accuracy, underflow behavior, noise, stereo/mono wiring, and
   interaction with display and SD traffic.
4. Full key press/hold/release behavior and supported simultaneous key
   combinations through the keyboard MCU.
5. SD read bandwidth and latency while display and audio services are active.
6. Every proposed performance class under sustained load, including stability,
   battery impact, temperature, USB/radio interaction, and clean restoration.
7. Native `.capp` install, launch, normal return, fault cleanup, and recovery
   with external memory and streaming services active.

Results must be recorded separately for the standard Pico 2 W and Pico Plus 2 W
where both are tested. Plus results must not be generalized to the standard
board.

## Recommended implementation sequence

1. Make and record the package-requirement, content-selection, and
   performance-policy architecture decisions (the memory-service decision is
   complete).
2. Implement simulator versions and contract tests for those services.
3. Add RGB565/indexed8 bulk display and PCM streaming to the ABI, simulator, and
   device backends.
4. Expand input events/state and implement user-configurable console mappings.
5. Physically validate PSRAM, display, audio, input, SD concurrency, and safe
   performance profiles on the Pico Plus 2 W.
6. Port an NES core and validate it with homebrew/public-domain ROMs.
7. Port the Genesis core, initially as a Plus-only package.
8. Reassess SNES only after measured Genesis results establish the available
   CPU, display, audio, and PSRAM margins.
9. Consider a persistent Plus-flash ROM cache only if PSRAM loading time or ROM
   size produces a demonstrated need.

## Decisions for the core conversation

The core conversation should explicitly resolve these questions before code is
changed:

1. What package-format revision declares required capabilities and minimum
   external memory while preserving `.capp` v0?
2. **Resolved:** ABI 0.8 uses one managed pointer-returning external data arena
   per foreground app. It is 16-byte aligned, readable, writable, volatile,
   non-executable, not guaranteed zero-filled, and not guaranteed DMA-safe.
3. Should ROM selection be a shell file picker, a launch attachment, a managed
   per-system library, or a combination of these?
4. Which bulk pixel formats and synchronous/asynchronous lifetime rules become
   the stable display contract?
5. Which PCM formats and rates are guaranteed by the first streaming-audio
   contract?
6. Which PicoCalc keys become stable logical ABI keys, and what chord is always
   reserved for returning to PicoOS?
7. Are elevated clocks supported through named performance classes, and what
   physical evidence is required before enabling each class?
8. Is Genesis deliberately Plus-only at first, and is SNES explicitly marked
   experimental?
9. Which upstream emulator cores are selected, and are their licenses
   compatible with the intended private or future distribution model?

