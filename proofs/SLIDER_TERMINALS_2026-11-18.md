# Slider and terminal deployment — 2026-11-18

Scope: standard Pico 2 W, stock keyboard controller. No Plus build, ABI or
dependency change. The new SDK Slider is app-linked; firmware changes only
admit exact updated packages in the restricted storage validation image.

## Implementation and automated evidence

- `sdk/include/calc/slider.hpp`: configurable signed 32-bit inclusive range,
  positive step, independent evenly spaced tick count, Left/Right/None numeric
  readout (default Right), common styling/bounds/enabled/visible properties.
  Left/Right adjust; Home/End and shifted arrows choose endpoints. Backspace
  is ignored. Enter advances focus and Alt+Tab uses normal reverse navigation.
- Slider owns old/new-thumb, changed fill-strip and numeric-suffix repainting.
  Focus repaints the thumb; equal polls draw nothing; multiple changes before
  painting coalesce against the last successful frame. Layout changes repaint
  the footprint. Form handles popup composition and restoration. No heap or
  framebuffer. Dense tick requests are bounded to available pixel positions.
- `tests/host/test_slider.cpp`: signed-range/overflow/boundary/key behavior,
  all three value positions, varying ticks, every value in a signed test range,
  incremental/full pixel equality, operation budgets, batched movement, focus,
  visibility/geometry/style, paint failure/retry and dropdown overlap/restore.
- Final focused host suite: 5/5 passed (Slider, UI, Controls simulator, SSH
  Terminal, TCP Terminal). Native app builds and all package/stack gates pass.
  Controls entry11120 + helper752 +8192 headroom fits its20480-byte stack;
  inspection backing rows moved to app static storage and reset on entry.
- Controls Demo0.4.0 adds a Slider page with live value-position/tick selectors.
  Actual headless renderer preview inspected at `build/slider-preview/slider.png`.
  Portable Controls DLL built; only its DLL and catalog package replaced in
  `outputs/PicoOS Emulator` and its ZIP, with entry hashes verified. Saved data
  and unrelated modules preserved.
- Earlier terminal behavior and actual Keyence M0 test evidence remain in
  `TERMINAL_REDRAWS_2026-11-18.md`; no extra device command was sent this session.

## Uploaded artifacts and installed firmware

PFT1 backed up the previous three SD packages in
`build/slider-terminal-backup/`, then atomically uploaded and hash-verified:

| Package | Bytes | SHA-256 |
|---|---:|---|
| Controls Demo0.4.0 | 151594 | `9BCC669A3B7A03836F1FD8A8C29EEF407B881ED77914AF2EB1B2A6803D2617D1` |
| SSH Terminal0.3.1 | 309288 | `EDF764ADF06763B90AC2DC3EEF9DFDE622BB7A8CC167A1BCE29863F00EE28653` |
| TCP Terminal0.2.1 | 130972 | `1FFCD42AE5E925F4437E463F2233915C72ACA4106ECCE032915315CD708DD44F` |

Controls XIP73216/RAM22312 (static808, heap1024, stack20480), resources886B.
Resident firmware1073024B, +240B from134DA325; engineering limit1114112B,
hard resident boundary1179648B. UF2 SHA-256:
`C581FFDF7AAF367EB7EF57BF0A1CD54774C7EB1E6EE409393E26E8C13EF4BEF4`.

Device COM11/serialD386A372154FB6FE remained at the launcher during upload.
Full4MiB backup saved and verified before firmware load; load and full readback
verified before reboot. Backup hashes:

- Before: `50A9E001B89135F27E9F5CE519D1F98C238C454A22CC69C24A608DFE7A0695DE`
- After: `B84F9EC8701A2404DC6F5C984A652F1622E7FACC6B9EC427BCE46174D18FFBB1`
- All bytes from flash offset0x120000 through0x3fffff are identical:
  `282FE57EB485E29A18EB70610142DE854EB3A038E7FC2EDA89D871A620B972A8`.
  Calculator Slot2, transient cache and journal are preserved.

`build/slider-startup.log` reports display/keyboard/radio/storage ready,
boot_fault0, safe_mode=no and PFT1 ready. Watchdog_reboot=yes is the commanded
picotool restart path; no application crash is recorded. Printing, SMB,
Bluetooth and wired activation remain restricted as in the storage image.

## Remaining acceptance

Physical Slider visual/key acceptance is requested but not yet confirmed.
Integrated Calc SSH/TCP sessions and live memory margins are not established
by this upload or host tests. No app was remotely launched for this check.
Existing hardware/readiness gates remain in force. Do not repeat already
completed pin/defrag testing solely because the app allowlist was extended.
