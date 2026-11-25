# PicoOS Agent Instructions

These instructions apply to the entire repository. They exist so a new Codex
session can continue development without re-deriving the product or toolchain.

## Required reading order

Before changing code or architecture:

1. Read `PROJECT_TRACKER.md` completely.
2. Read `docs/ARCHITECTURE.md`.
3. Read the document relevant to the task, especially `docs/APP_ABI.md`,
   `docs/APP_DEVELOPMENT.md`, `docs/APP_FORMAT.md`, or `docs/HARDWARE.md`.
   For accessory, connector, GPIO, serial-bus, or waveform work, also read
   `docs/ACCESSORY_IO.md`; read `docs/IR_REMOTE.md` when the accessory is IR.
   For interactive app or controls work, also read `docs/UX_GUIDELINES.md` and
   `docs/UI_CONTROLS.md`; for input, keyboard, or game-control work also read
   `docs/KEYBOARD.md`. For any text, formula, metrology, or symbol work, read
   `docs/CHARACTER_SET.md`; do not invent substitute glyphs without checking it.
4. Read `DEVELOPMENT.md` and `dependencies.lock.json` before changing builds or
   dependencies.
5. Inspect the working tree and preserve unrelated user changes.

For firmware work, also read `docs/FIRMWARE_READINESS.md`; never call the
firmware ready while one of its required gates remains pending.

## Product contract

- This is a TI-calculator-shell-style native application environment for a
  ClockworkPi PicoCalc using the standard Raspberry Pi Pico 2 W.
- **Pimoroni Pico Plus 2 W development is deferred until the user resumes it.**
  Preserve its existing board configuration and implementation for future work,
  but do not routinely build, test, package, optimize for, or add features for it.
  Plus-only failures and missing physical validation do not block standard-board
  progress or readiness. Existing hardware/data-integrity gates still apply to
  the active standard target. Historical dual-target results are not current
  Plus support guarantees.
- Applications are separately compiled native C/C++ packages, not Python scripts
  and not Arduino sketches.
- The Pico SDK requires a local Python interpreter during the host build. This is
  build plumbing only; do not introduce Python into PicoOS firmware or applications.
- `.capp` packages live on the SD card and embed their metadata, launcher icon,
  and optional immutable resources. Resource bytes remain in the package and
  must be accessed through the package-scoped ABI rather than copied into app
  flash or exposed as unrestricted filesystem paths.
- The resident shell owns hardware and exposes a versioned C-compatible ABI.
- Application source must not depend on whether code is loaded into SRAM or
  installed into the managed flash/XIP cache.
- Interactive applications use focus-first GUI controls: focused single-line
  text boxes accept typing immediately, Enter commits/advances, and avoidable
  modal editor screens or one-question-at-a-time workflows are not acceptable.
- Prefer partial redraws whenever practical. Input, selection, status and
  progress updates repaint only changed controls/cells/regions; unchanged polls
  do not repaint. Reserve full-screen drawing for initial entry, page/layout
  changes or necessary scene restoration. Follow `docs/APP_DEVELOPMENT.md` and
  `docs/UI_CONTROLS.md`; diagnostic fixtures are not exceptions for real app UI.
- Physical Backspace is an editing key only: it deletes within editable text
  and is a no-op when there is nothing to delete. It must never navigate,
  cancel, close a screen, or exit an app. Escape performs back/cancel
  navigation, and F10 is the resident global app-exit shortcut.
- The initial model runs one trusted foreground application at a time.
- Portable `.capp` v0 applications must not assume PSRAM. The Plus target may
  use its board-defined PSRAM internally only through an explicit OS policy.
- Do not replace this model with whole-firmware UF2 applications or a reboot-only
  launcher without an explicit recorded architecture decision from the user.

## Build and verification commands

Run from the repository root in PowerShell:

```powershell
.\scripts\bootstrap.ps1      # one-time pinned Pico SDK and Arm toolchain setup
.\scripts\dev.ps1 doctor     # dependency report
.\scripts\dev.ps1 all        # configure, build, and test host tools
.\scripts\firmware.ps1                         # build the standard Pico 2 W UF2
```

Build products and downloaded dependencies belong in ignored `build/`, `.deps/`,
and `.downloads/` directories. Do not vendor generated toolchain files into source
control.

## Dependency policy

`dependencies.lock.json` is the machine-readable source of truth. Whenever a
dependency changes, update all of the following together:

- `dependencies.lock.json`, including exact version, source, and checksum or
  commit;
- `scripts/bootstrap.ps1` if installation behavior changes;
- `DEVELOPMENT.md` when developer steps or prerequisites change;
- `PROJECT_TRACKER.md` with the decision and verification performed.

Prefer official upstream sources and pinned releases. Avoid adding a runtime or
build dependency when a small, maintainable standard-library implementation is
sufficient.

## Tracker discipline

### Batched development and acceptance (user direction, 2026-11-21)

- Deliver larger coherent changes and test related features together. Finish
  applicable automated checks before asking for hands-on acceptance. An easier
  firmware-update mechanism does not justify more frequent tiny test cycles.
- Give the user one short, ordered checklist per candidate/session, with expected
  results and a clear stopping point. Collect a combined report; do not turn
  every keypress or assertion into a separate question. Split only when the
  next action genuinely depends on an observation or would be unsafe otherwise.
- Reuse accepted evidence. Repeat physical checks only for a concrete affected
  dependency, observed failure, or unresolved risk, and briefly explain why.
  Do not repeat broad app/storage/network matrices for unrelated changes.
- Use logs, screenshots and remote input for checks the agent can perform.
  Reserve user time for physical interaction, visual judgment and hardware
  conditions that cannot be established remotely. Never operate/update the
  device while asking the user to test it.
- Freeze each acceptance batch's scope and distinguish everyday-use blockers
  from optional features and cosmetic backlog. Do not keep extending the batch
  with unrelated improvements; record them for later unless the user redirects.
- Consolidate STM32 candidates to minimize case opening and reflashing. Preserve
  factory recovery, power/data safety and meaningful interruption checks, but
  do not demand a separate installed image for each feature admission step.

Readiness statements must name the exact stage and features: for example,
"Stage 1 with factory keyboard firmware". Never use "only hardware testing
remains" for the project while board adapters, production wiring, an app ABI,
or a required test-build route is missing. List missing implementation separately
from physical acceptance. `docs/PREHARDWARE_AUDIT.md` is the current cross-feature
inventory; update it when closing or discovering such work. Host tests, isolated
proofs and a dormant callback do not establish a complete device implementation.

At the end of substantive work:

1. Update the current snapshot and immediate next task.
2. Check off only work that is implemented and verified.
3. Record new architecture choices as explicit decisions.
4. Append a dated session-log entry listing changed behavior and verification.
5. Never claim PicoCalc hardware validation when only host or firmware
   cross-builds were performed; record each compute-module target separately.

## Pre-final compatibility rule

This rule remains in force until the user explicitly declares the initial
"final" revision and asks to remove it:

- **Do not consider backwards compatibility important.** Prefer the cleanest
  correct long-term design over preserving provisional application binaries,
  `.capp` revisions, ABI layouts or numeric values, keyboard-controller
  protocols, configuration files, simulator data, or previously generated
  artifacts.
- Rebuild or migrate every in-repository app, test, package, and tool together
  when a contract changes. Remove obsolete compatibility code instead of
  accumulating shims solely for old development snapshots.
- Clearly record intentional breaks and fail closed on incompatible old data or
  binaries. Never silently reinterpret them.
- This rule does not relax electrical safety, data-loss safeguards, recovery
  requirements, integrity validation, or preservation of a known-restorable
  factory keyboard-controller image.

## Format and safety discipline

- The public application ABI and `.capp` format remain explicitly provisional;
  do not call either frozen before the user removes the pre-final rule above.
- Use fixed-width integer types and explicit little-endian decoding for package
  files. Never cast untrusted package bytes directly to C/C++ structs.
- Validate offsets, sizes, alignment, integer overflow, ABI range, and integrity
  before displaying or executing a package.
- Keep app icons embedded and readable without loading executable segments.
