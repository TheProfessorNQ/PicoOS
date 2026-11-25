# Stock-derived controller input integration — 2026-11-20

Stage: implemented, host-tested and cross-built for standard Pico 2 W plus its
STM32F103R8 controller. **Neither updated image installed.** The user's Calc
remains on 979C8356 with factory STM32. This does not close hardware acceptance,
factory recovery, RTC/power work or the unrelated printer discovery fault.

## Behavior and deliberate protocol change

- Probe the unused 0x0f register without consuming a stock key. Factory input
  stays FIFO at 10 kHz. Unknown recognized versions fail closed; no speculative
  framed requests to factory firmware.
- Protocol 1.2 plus key-event/held-snapshot capabilities enables 100 kHz framed
  input. Session nonce, framed identity/build, CRC/padding/shape and sequence are
  validated. Input never sends RTC, power, GPIO or extended-output commands.
- STM32 adds coherent debounced Caps to KEY_NEXT bit4 and STATUS flags bit5,
  replacing the unsafe idea of combining legacy Caps with new delayed events.
  Candidate build ID changes to 0x53540102. Uninstalled 1.1 is intentionally
  superseded. No app ABI/package/input-event layout changes; no app rebuild.
- Physical matrix mapping feeds existing OS policy. Simultaneous modifiers are
  applied before ordinary keys; both Shift keys aggregate; printable release
  matches its press even when Caps changes. Sticky Shift/Alt, repeat, Home/End,
  Alt+Tab, Backspace and F10 remain OS behavior.
- Failed/corrupt exchange, sequence gap, overflow or counter restart clears
  queued actions/latches/repeat and releases old app-held keys. Matching snapshot
  pages/status establish a cutoff; earlier FIFO events are discarded. Keys held
  at startup, loss recovery or app transitions must be released before acting
  again. This prevents guessed text/shortcuts; it does not reconstruct missed
  intentional taps. Retry interval 100 ms; status interval 250 ms.
- Producer uses existing I2C mutex and RTOS queue, consumer owns Policy.
  Sample remains 16 bytes, queue size unchanged. New controller state allocates
  once from RTOS heap only when detected, at most 256 bytes; probe retries reuse
  it. Allocation failure refuses admission and allows startup retries. Task
  allocation failure retains the synchronous polling fallback. No allocations
  during ordinary polling. This memory is separate from libc headroom.

## Verification

Five focused host suites pass (0.25 s): input policy, controller protocol/model,
stock extension/actual board bridge, controller input, and actual Keyboard HAL.
Tests include simultaneous Shift/F10, sticky Alt+Tab, dual Shift, Caps during a
held letter, repeat/release, lost-reply exact retry, CRC/malformed ID, overflow,
controller reset, incoherent snapshot rejection, held-key quarantine, real
debounced stock Caps/session restart, factory-only traffic, unknown protocol,
allocation/task failures, worker queue and shared-lock brightness access.
Logs: `build/controller-input-20261120/host-build.log`, `host-tests.log`.

Standard RP build passes stack/flash/scratch/allocator guards:
- BIN **1,162,204 bytes**, +3,288 from prepared19B8F1E9.
- Initial libc headroom **49,240**, -8; engineering limit1,163,264 and hard
  boundary1,179,648 unchanged. No app-slot/heap/stack budget expansion.
- New controller path and its wire codec/client/keyboard driver compile for
  size. A local immutable keymap is static, avoiding an 80-byte stack copy.
- Largest new reader frames in the inspected Arm reports were 112 bytes for
  client exchange and 96 for snapshot; these are not total stack/high-water proof.
- UF2 SHA256 `35497D7ED65A0FEB528E20A566B42229E970E53C24089CA2E341C0AC660BD2AE`.
- Prepared output: `outputs/PicoOS Everyday - Pico 2 W.uf2`.

Matching stock-derived STM32 build passes provenance/stock power-block guards:
- BIN **47,472**, tool program47,152; globals3,524/20,480 (not peak usage).
- SHA256 `3D803818587689B55249D398202EE1FFFC8ED0717932F7E6BA41B555E594BA5B`.
- `build/stm32-stock-candidate-output/picocalc_keyboard.ino.bin`.
- Old prepared RP19B8 and controllerF28D preserved under this proof's build
  directory. No Plus build, new dependency, device flash or network operation.

## Next physical session

Provision a verified loader, double-read/preserve and prove restoration of the
user's factory controller as required by STM32_RECOVERY.md. Install matched
images only afterward. Check ordinary keys, Caps and sticky/held chords, repeat
release, F10/app boundaries, brightness/battery coexistence and controller/RP
restart. Measure input-worker stack and RTOS heap margins with custom input.
100 kHz controller communication is new and needs real transport acceptance.
Do not repeat unrelated flash pinning, defrag or broad app matrices.
