# Control subregions and scroll order — 2026-11-17

## Scope and deployment

User requested checkbox-only toggles, smaller repaint regions throughout the
controls library, and bottom-up painting during downward scrolling when it does
not add work. This is app-linked SDK work, with no ABI or dependency change.
The Calc is away for the overnight demo: no USB connection, transfer, firmware
flash, or hardware result is part of this work.

Live demo remains `outputs/PicoOS Temporary Demo - Pico 2 W.uf2`, SHA256
6733099A77BBC24031D2DD5803A7B286AA49C020412A4CEDEF3F32102722E6A0.
The saved restricted restore image remains F3EC2829CCCEE524A21B9B16707E82305468EEEFAFE6EADF23FB411C1E8F13D7.
The previous matched combined ZIP is preserved under
`build/control-damage-before/PicoOS Feature Test - combined.zip`, with prior
native package sizes/hashes in that directory's `packages.json`.

## Implemented behavior

- Control records up to six pending rectangles. Explicit full invalidation,
  geometry/style changes, and overflow retain a conservative full repaint.
  No allocations or screen framebuffer. Form processes regions sequentially,
  avoiding its previous capacity-scaled temporary damage array.
- Form acknowledges damage only after success, restores overlapping layers
  with a clip, and avoids clearing/repainting opaque controls' hidden underlayers.
- CheckBox checked/focused changes affect only its small box. Text changes
  affect its label band. Button/Label text changes repaint their text bands.
- TextBox edits repaint the affected suffix (or band on viewport/placeholder
  changes); cursor-only motion paints old/new strips. TextArea cursor-only
  motion also uses strips; edits invalidate potentially reflowed rows, including
  the preceding row where a word can rewrap.
- ListBox selection uses old/new rows. Focus includes its border and scrollbar
  color. ComboBox reuses row damage inside its popup; closing restores the old
  popup footprint. ProgressBar changes use the gained/lost fill strip.
- DataGrid retains cell damage and no longer reads/paints an unchanged selected
  cell on every Form update.
- DataGrid, TextArea and ListBox visit bottom rows first when scrolling down
  and top rows first when scrolling up. Erase and text painting are adjacent
  for each row/cell. Vertical grid scrolling preserves its frame/headings.
  TextArea collects at most 32 line offsets/ends in one forward layout pass;
  oversized non-Calc viewports use the forward fallback. No reverse DMA/SPI
  mode is involved.
- Existing apps that explicitly clear/full-draw a page still need migration to
  Form::draw_updates; this does not claim all apps are now flicker-free.

## Verification

Four affected host tests pass: UI behavior, complete Calculator workflows,
Controls Demo rendering, and DataGrid/Form pixel equivalence. The expanded
render regression covers checkbox bounds, UTF-8 editing/wrapping, cursor/focus,
list selection/scrolling, progress strips/no-op values, popup restoration,
paint failures/retry, directional order and equal direction-dependent drawing
counts. Grid scroll tests also compare model reads and rectangle pixel totals.
Calculator checkpoints accept the actual rendered text when incremental
drawing splits a string into separate glyph calls.

Full host build and all 114 tests passed (`build/control-damage-full-host.log`).
The Grinding Tracker test now verifies row screen coordinates rather than
assuming column-major command order. Native applications rebuilt successfully
and all stack audits passed (`build/control-damage-native.log`). Controls Demo
reserves 20,480 rather than 16,384 stack bytes: measured entry 8,032 + largest
helper 752 + the unchanged 8,192-byte allowance = 16,976 bytes. Other app
budgets remain unchanged. The Arm compiler's enum/result conditional warning
was corrected with an explicit CalcResult cast; no warning gate was relaxed.

Final host rebuild after the compiler cast/manifest update again passes all114
tests (`build/control-damage-final-host.log`, 13.30 seconds). Final native
rebuild/stack checks: `build/control-damage-native-final.log`.

Restricted combined firmware and ZIP verified:

- UF2 SHA256: B699C91C262C1F8CF096F1F484AE6F02276FF4AAAAC7A605037FE62E6F6E83A4.
- Image: `build/validation-combined-kit/firmware/picoos-pico2w-validation-combined.uf2`.
- Matched bundle: `outputs/PicoOS Feature Test - combined.zip`.
- BIN 1,068,288 bytes (+24 versus the previous restricted F3 image); static
  libc headroom 50,192 unchanged. Firmware stack/flash-lockout/size audits pass.
- Logs: `build/control-damage-firmware.log`, `build/control-damage-package.log`.
- Calculator 274,856 bytes (+4,352), SHA256
  336BCDED5D3F43897DA401BE5F1F0076FC220660ECC26FEF4DB38ADF7632AB0A.
- Controls Demo 121,134 bytes (+13,048), SHA256
  874D253EB23207C820FCB87F2CCA013CACA2A5BB0FF5880D28AFBF7D76CE3BE9.
- Rebuilt Notepad 95,480 bytes (+17,736), SHA256
  CC3045C2192F2814730CDA12072EF0BF26B9BEADD38889307044B57F6FBDFE89.
  Its explicit full-page loop still needs migration; rebuilding its SDK does
  not remove the app's own canvas.clear(). It is not a combined fixture.
- Hashes and deltas: `build/control-damage-packages.json`.

Both saved demo/restore output UF2 hashes were rechecked unchanged. The generic
combined firmware build and kit/ZIP now contain the new restricted candidate,
not the demo. **None of this candidate or its packages has been deployed.**

Later same-day app-only follow-up: the list-editor focus color change supersedes
the current kit/ZIP with E93FA817 (see the main/app trackers). The exact B699
paired bundle from this proof is preserved in
`build/control-subregions-B699-before-list-focus.zip`. Shared controls code is
unchanged by that follow-up.

## Hardware acceptance still needed

Restore restricted testing with matching packages when the Calc returns.
Confirm checkbox labels remain steady, text cursor/edit behavior and no stale
glyphs, dropdown/scrollbar focus, and both scroll directions in Controls Demo
and Calculator. Measure actual LCD timing/smoothness; equal host drawing counts
are not a hardware latency measurement. The factory STM32 and Plus target are
unchanged/deferred.
