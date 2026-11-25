# PicoOS project inspection — 2026-11-15

Artifact note: the dual-target build results and hashes below capture this
review. A later user decision on the same date deferred Pico Plus 2 W work;
the three bring-up ZIPs were subsequently replaced with standard-board-only
kits. Consult D-128 and the latest session entry in `PROJECT_TRACKER.md` for
current target scope. These review results remain historical evidence.

## Scope and evidence

Requested: a comprehensive inspection of the existing project, including work
from earlier sessions. This review uses repository contracts, source inspection,
the complete Release pipeline, a separate MSVC `/analyze` build, and actual Arm
compiler stack reports/disassembly. It is not a claim that every possible defect
has been excluded or that third-party libraries received a full security audit.

No hardware was flashed or driven during this review. Production activation
gates remain closed. The user's PicoCalc has arrived, but that is not the same
as passing integrated hardware acceptance. The brother's device remains out of
scope. No new dependency or app ABI/package-format revision was introduced.

## Confirmed defects and corrections

### 1. Critical: permanent shell objects exceeded the shell task stack

`firmware/src/main.cpp` allocated long-lived services and launcher state in
`picoos_shell_main`. The Arm Release frame was **28,688 bytes**, against a
**16,384-byte shell task stack**, before any callees or scheduler context.
The objects occupied this frame throughout the main loop. Windows tests and
the separate loose-board runtime fixture did not exercise this full shell.

The objects now have function-local static resident storage. Hardware-dependent
construction still occurs at the appropriate point after RTOS startup; their
lifetime already spanned the entire boot session. The measured shell frame is
**1,032 bytes**. This moves storage, rather than making those objects disappear.
The overall RAM budget was consequently reworked and measured as described below.

### 2. High: flash-journal commit exceeded the same task stack

`firmware/src/app/flash_store.cpp` retained multiple 4 KiB sector buffers and
allocation tables in one commit. The pre-fix Arm prologue reserved over 18 KiB;
MSVC independently reported an 18,604-byte frame. This could corrupt memory or
fault during cache/pin metadata updates.

A guarded **7,228-byte resident workspace** now holds the encoded sector and
candidate table. Validation precedes mutation, the footer-containing page is
still programmed last, and readback compares 256-byte pages against the encoded
snapshot. The measured commit frame is **336 bytes**, load frame **56 bytes**;
decoding adds its own bounded 3,328-byte frame. Overlapping workspace access
fails immediately instead of reusing scratch memory. NOR interruption tests
remain applicable; a regression also checks reentrant rejection.

### 3. High: deep folder traversal accumulated excessive stack

Compaction source scanning previously retained **1,584 bytes per recursive
level**, up to nine levels, on top of a **4,240-byte compaction caller** and
the package validator. Identity auditing retained **1,704 bytes per level**.
The supported nesting limits could therefore exceed the shell stack.

Compaction now retains bounded directory/path storage in its existing resident
workspace, isolates leaf package inspection, and separates the allocation-table
query from the compaction frame. Measured frames: recursive traversal **48 bytes**,
compaction **1,112 bytes**. Identity auditing keeps package metadata in a leaf
helper; each recursive frame is **656 bytes**. Entry/depth limits, preflight,
identity checks, file closure and recovery ordering remain in place. Physical
deep-directory and compaction tests are still required.

### 4. High: interrupted atomic saves could publish partial files

`sdk/src/atomic_file.cpp` treated an orphan `.picoos-new` file as proof of a
completed save. A reset during the first write could promote a truncated file;
an interrupted replacement could prefer uncommitted new data over the old file.

Recovery now restores `.picoos-old` when the target is absent and discards the
uncommitted temporary. An interrupted first save leaves no target. Successful
rename of the new file is the commit point: failure to remove the old backup
afterwards no longer reports a failed save and makes callers roll back live
state despite committed disk contents. Cleanup is retried by later recovery.
Regression cases cover partial first saves, interrupted renames, deferred
backup cleanup, and the expected restored contents. Actual FAT/card power-loss
behavior remains a physical acceptance gate.

### 5. Medium: copy cleanup could remove another writer's temporary

`sdk/src/network_transfer.cpp` could lose an exclusive-create race, then remove
the competing writer's staging file while handling failure or reclamation.
The copy job now records ownership only after successful exclusive creation and
clears ownership after publication. Failure/cancel/reclaim remove only an owned
temporary. The regression injects a competing file between preflight and open,
then verifies its exact contents survive both failure and reclamation.

### 6. Medium: SD reinitialization retained stale ready state and clock

`firmware/src/hal/storage.cpp` could retry initialization at the previous
12 MHz transfer clock, retaining `initialized_` from a prior success. Each
attempt now clears ready/addressing state and restores the 250 kHz startup
clock before initialization commands. Both target builds verify compilation;
card removal/reinsert and failed-mount recovery still require hardware.

### 7. Medium: STM32 duplicate replay could return an unrelated error

`controller/src/transport.cpp` remembered the last valid request but used the
current response buffer for replay. A malformed frame or reused transaction ID
could overwrite that buffer; retrying the original valid request then returned
the intervening error rather than its original response.

The endpoint now retains the encoded reply associated with the remembered
transaction separately. Tests check byte-identical replay, including a prepared
power token, after ID misuse and malformed traffic. Session reset also clears
the saved reply. This is portable protocol work; it does not authorize flashing
the custom controller image.

### 8. Low: journal generation wrap selected an older snapshot

Commit already skipped zero after `UINT32_MAX`, but recovery used a plain
greater-than comparison, preferring the old maximum generation over new
generation 1. Recovery now uses modular serial-number ordering. The sixteen
snapshot journal retains only a short sequence of generations. A regression
commits across the wrap and verifies the selected snapshot. This is a very
long-term edge case, separate from ordinary flash endurance expectations.

## Memory corrections and continuing build checks

Moving the permanent shell state exposed a link-time overflow in the former
allocation scheme. That intermediate build was rejected; its artifacts were
not accepted as corrected firmware. The resulting changes preserve the **320
KiB resident / 192 KiB application SRAM boundary** and do not require PSRAM:

- Printer/share managers encode into existing resident buffers instead of
  materializing additional 4/6 KiB return-value temporaries. Tests compare
  exact wire bytes and reject incorrectly sized destinations without writing.
- Printer discovery no longer permanently reserves its approximately 66 KiB
  scan state. It retains candidate/results state, allocates bounded scratch
  only during a scan, and shares that scratch between mDNS and HTTP/IPP phases.
  UDP callbacks are detached before changing phase; TCP callbacks are detached
  before destruction/free. All return paths release scratch. Allocation failure
  returns an error. Candidate strings are owned copies, not views into scratch.
- The scheduler heap is **48 KiB**, separate from libc and static CYW43/idle/
  timer stacks. Explicit dynamic task stacks are shell 16 KiB, network job
  8 KiB and keyboard 3 KiB, plus lwIP and scheduler queues/control blocks.
  Runtime concurrency/allocator peaks still need measurement on both boards.
- Project firmware sources emit `.su` reports and reject frames over 8 KiB.
  `scripts/check-firmware-stack.ps1` imposes smaller limits on the shell,
  journal and recursive traversal frames. A deliberately oversized fixture
  was rejected by the checker.
- `scripts/firmware.ps1` requires at least **48 KiB of initial libc headroom**
  from the linker map, in addition to existing flash budgets. This is not a
  promise that every network operation's dynamic peak fits.

Known call chains were inspected in addition to individual frame sizes.
Compiler reports do not include every possible indirect call, library peak,
interrupt interaction or workload. Physical high-water checks remain required.

### 9. High: application stack reservations missed nested calls

Grind Tracker's Arm entry frame was **20,440 bytes**, with a document decoder
frame of **11,520 bytes**, against a **24,576-byte** reservation. The nested
path exceeded its budget before allowing for further calls. Several other apps
had too little space for their own frames plus synchronous resident ABI calls,
which execute on the application's stack. Windows execution cannot reveal this
device-only reservation problem.

Grind Tracker now reserves **48 KiB**, Gage Worksheet **32 KiB**, Notepad and
Universal Remote **24 KiB**, and the small apps affected by 4/6/8 KiB budgets
now reserve **16 KiB**. Calculator, SSH Terminal, TCP Terminal and Thermal Adjust
retain their independently inspected budgets. All 22 packages remain within
the unchanged **192 KiB** application arena and their placement-specific limits.

Application builds now emit Arm `.su` reports. `scripts/check-app-stack.ps1`
checks available XIP/SRAM variants against an entry-frame + largest other
project frame + **8 KiB** allowance. This deliberately conservative minimum
catches the observed under-reservations; it is not a full call-graph analysis
and cannot prove arbitrary nesting, recursion, third-party crypto frames or
interrupt peaks. The original inadequate budgets were rejected by the check.
The manifest parser regression now expects Hello's updated 16 KiB reservation;
the native-app template also starts at 16 KiB.
Hardware stack high-water testing remains required, particularly for complex
Calculator expressions, Grind Tracker loading, SSH and OS file selection.

## Coverage by subsystem

| Area | Inspection / verification | Remaining limits |
|---|---|---|
| Architecture, tracker, ABI, formats | Contracts, activation gates, board split, app ownership and current handoff reviewed. Stale arrival/Calculator instructions and duplicate decision ID corrected. | ABI and formats remain provisional. |
| Loader, RAM/XIP, cache, pins, recovery | Validator/relocation boundaries, journal ordering, mutation interruption tests, stack reports, guarded flash ranges and native task handoff reviewed. | Real SD/XIP execution, power cuts and both-target recovery. |
| Files, settings, resources | Atomic replacement, scoped paths, package resource lifetime, catalogs and lifecycle tests reviewed. | FAT/card durability and physical concurrent I/O. |
| RTOS and device HALs | Task stacks, shared worker ownership, keyboard I2C locking, SD init, SPI/PIO and display DMA fallback reviewed; both boards cross-built. | Electrical behavior, PSRAM, latency, stack/heap peaks and coexistence. |
| SMB, TCP, W5500, SSH | Provider boundaries, cancellation/cleanup, copy races, TCP backpressure and existing driver/loopback/session evidence reviewed. | Integrated Calc/NAS sessions; this review did not initiate network/hardware tests. |
| Printing/PDF/discovery | Renderers/spooler/profile tests, callback ownership, discovery phase memory and persisted profiles reviewed. | Integrated Wi-Fi printing and scan/cancel/allocator acceptance. |
| Bluetooth and accessories | Existing model tests, selected-peer policy, ownership and dormant production gates reviewed. | Pairing/profile/electrical acceptance; no new capabilities unlocked. |
| STM32 and keyboard/power | Codec/client/server/model tests, malformed/replayed requests and logic/diagnostic cross-builds. | Factory backup/restore and board adapters before custom flashing. |
| SDK controls, fonts, application models | Existing UI/font/model tests, all app builds and targeted analyzer-warning inspection. Calculator matrix/list bounds, graph work queues, formatting, terminal buffers and IR encoders inspected. | No exhaustive manual walkthrough of every app screen in this session. |
| Simulator, tools, packaging | Host build/tests, package validation/mutation cases, portable emulator and firmware-kit regeneration/checksums. | Windows execution does not execute the RP2350 instruction stream. |
| Dependencies | Pinned doctor checks and upstream baseline build; no dependency version changes. | Not a clean-machine installation test or third-party security/license audit. |

The MSVC analysis build completed all 443 jobs. Its warnings included useful
stack findings and several conservative bounded-loop/index reports. Selected
reported paths were inspected against their loop bounds and validated inputs;
the warning count is not presented as a clean static-analysis result. Upstream
crypto/library warnings remain visible in the log and are not claimed fixed or
fully disproved. MSVC host stack estimates were checked against Arm output
before applying firmware conclusions (for example, RecordSet clearing differs).

## Final verification and deliverables

The full `scripts/verify.ps1` Release pipeline passed: **96/96 tests**, pinned
STM32 upstream baseline and full-logic proof, **22/22 app packages**, both
ordinary firmware targets, SD bundle and portable Windows emulator. A separate
final host run also passed **96/96**, including the added reentrant-journal case.
The restricted STM32 diagnostic proof cross-built at **15,476 / 65,536 bytes**;
it remains explicitly non-flashable, with no board adapters.

| Ordinary Release image | BIN bytes | ELF text bytes | ELF BSS bytes | Initial libc headroom |
|---|---:|---:|---:|---:|
| Standard Pico 2 W | 996,688 | 1,000,784 | 224,724 | 59,852 |
| Pimoroni Pico Plus 2 W | 997,568 | 1,001,664 | 224,732 | 59,844 |

BIN length is the flash-budget measurement; ELF section accounting includes
other loadable regions and must not be substituted for it. BSS alone is not
total resident SRAM: initialized data, code copied to RAM, scheduler storage and
alignment also matter. Headroom is the linker-map interval from `__end__` to
`__StackLimit`, before runtime allocations, not a measured free-heap low water.

The portable emulator was rebuilt with all 22 apps. Its ZIP SHA-256 is
`e7ca5524b1daab7212b7b9b7595d66330b4132f19a1970ee90204ace55f1eb94`.
Stage 2 and recovery images were regenerated for both boards after the app
stack-budget changes, including their exact package-digest allowlists. Their
shell frame is 1,576 bytes; the same frame and 48 KiB libc-headroom gates pass.

| Restricted image | Standard BIN bytes | Plus BIN bytes |
|---|---:|---:|
| Stage 2 | 1,006,072 | 1,006,944 |
| Recovery validation | 1,006,280 | 1,007,176 |

`scripts/package-bringup.ps1` checked the number of board images/packages and
every manifest-listed archived file's SHA-256 before publishing all three ZIPs.
Final archives under `outputs/`:

| Archive | SHA-256 |
|---|---|
| PicoOS Stage 1 - First Boot.zip | `522a784c3000d03f5c3bc0e121b2d497f41dec07c7b506383820fad6d620bd7e` |
| PicoOS Stage 2 - Native Validation.zip | `260c53c12b62dc1d7813366d7a0251dc54e1e890d75904379d4cafef084dc476` |
| PicoOS Recovery Validation.zip | `9e2f5478f6d9b4f21f35098142fec3eba58e9692590782da405f33cee6750fd3` |

Evidence logs are under `build/`:

- `astra-review-verification.log` — full Release pipeline.
- `astra-review-host-final.log` — final host regression rerun.
- `astra-analysis-build.log` — separate MSVC analysis build.
- `astra-stack-build.log` — full Arm stack-report build before later corrections.
- `astra-memory-build.log` — intermediate memory/stack verification.
- `astra-stm32-diagnostic.log` — restricted F103 diagnostic proof.
- `astra-stage2-kit.log`, `astra-recovery-kit.log` — restricted firmware builds.
- `astra-app-stack-final.log`, `astra-app-stack.json` — all 22 app frame/budget results.
- `astra-bringup-packaging.log` — archive content/checksum verification.

Next physical task remains Stage 1 on the user's Calc, followed by review of its
log before Stage 2 or recovery fixtures. Repeat measurements with these revised
images; earlier loose-board resource figures do not validate the current shell.
