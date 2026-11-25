# Shared control painting and Calculator workspace — 2026-11-17

The user physically confirmed significant Calculator Mode & Display flicker.
Space did not toggle CheckBox (the old control only accepted Enter). Graph
screens have not yet been physically tested; their unconditional clear was a
source finding, not a hardware result. The user also requested Alt+Tab reverse
focus while retaining Shift+Tab=Home, then requested shared control painting
instead of per-app dirty-control/focus/popup bookkeeping.

## Design decision

Keep physical display ownership and drawing APIs in the resident OS. Put
deferred control invalidation and compositing in the shared, app-linked GUI
framework; do not add a resident widget ABI or framebuffer. Applications own
page/layout changes and custom graph/model content. This follows the existing
ownership model while centralizing the previously duplicated painting logic.

- Control revisions track common properties and input-visible changes.
- Form `draw_updates` stores bounded prior bounds/visibility/revision/popup
  metadata, restores damaged regions in registration order and clips painting
  so a large underlying Panel cannot redraw outside a small damaged region.
- ClippedCanvas handles rectangles, UTF-8/scaled glyphs and packed indexed4
  pixels without heap allocation or a framebuffer. Native operations are used
  directly when fully contained.
- DataGrid retains cell-level `draw_updates`. Ordinary app code does not need
  a special grid-ID dispatch. Explicit model invalidation remains necessary
  when apps modify external table data without the control's editor/setters.
- CheckBox accepts Enter or unmodified Space. Alt+Tab reverses Form focus and
  respects cell validation; sticky Alt works through the existing input policy.
- Controls Demo has removed its app-owned dirty-ID and popup-restoration logic.
  Calculator Workbench delegates its controls to Form, keeping only custom
  graph/result annotation handling. Trace status moves below its entry field.
- Other existing app forms still using whole-page paints need adoption when
  reviewed; the new helper does not intercept arbitrary app `canvas.clear()`.

## Verification in progress

`build/automatic-ui-host.log`: UI, Calculator UI, Controls rendering and DataGrid
tests pass, including shared Form pixel equivalence after typing, programmatic
changes, movement/hiding/style changes, dropdown selection/cancel, transparent
underlays, reverse focus and failed-paint retry. An unchanged simple Form emits
no rectangles. Shared input tests cover checkbox Space and reverse Tab without
bypassing rejected cell edits.

`build/automatic-ui-workbench-tests.log`: Calculator workflow tests pass, with
clear counts restricted to page entries for settings, function editing, graph
pan, trace and table selection. Dropdown cancellation restores exact saved pixels.

Full host build and all114 tests passed, including the newest odd-width,
transparent indexed-image clipping check (`automatic-ui-full-host.log`).
All native packages compiled. The stack audit then caught two larger form
layouts needing more declared stack: Gage Worksheet requires33,048 bytes
including the standard8KiB call allowance (was32,768), and Thermal Adjust
requires12,840 (was12,288). Their budgets are now36,864 and16,384 respectively;
the audit is unchanged. No other app failed this budget scan.
Repacking, all app stack audits, combined firmware gates and ZIP verification
passed (`automatic-ui-apps-retry.log`, `automatic-ui-firmware.log`). Manifest
tests passed again after the stack allowance edits. Resident BIN remains
1,068,264 bytes; static libc headroom remains50,192. Candidate UF2:
`F3EC2829CCCEE524A21B9B16707E82305468EEEFAFE6EADF23FB411C1E8F13D7`.
Calculator package270,504 bytes:
`F52F65BBE1E6D23321CCA2F003352936B49822A9576D6FE560068DAB7AE330E3`.
Controls Demo package108,086 bytes. These sizes are complete packages (Controls
contains both placement variants); not resident OS RAM consumption.

After the user confirmed exiting Calculator again, launcher telemetry verified
the foreground app was closed. Updated and hash-verified Calculator, Controls
Demo and the rebuilt PDF fixture overUSB; the remaining five fixtures match
unchanged. Old packages were downloaded and independently hash-verified under
`build/hardware-app-backups/automatic-ui-before/`. Transfer evidence:
`build/automatic-ui-transfer.log`, `build/automatic-ui-deployed-packages.json`.

The candidate UF2 is now deployed after verifying BOOTSEL reported RP2350.
Clean boot reports display/keyboard/radio/storage ready, fault0, no safe mode
and no watchdog reboot. Passive COM11 capture43428 owns the port and writes
`build/automatic-ui-hardware.log`. No builds or file operations during review.

Physical retest pending: Calculator F6 Mode & Display, Space toggles/restores
a checkbox; Tab twice then stickyAlt+Tab goes back one control; no whole-screen
flicker. Dropdown, graph/pan/trace/table and Controls Demo checks follow. These
are not yet claimed as hardware passes.

User subsequently confirmed "Flicker is gone." He did not separately report
Space/Alt+Tab results before requesting a temporary unlocked app demo to take
home. The remaining checks are deferred, not marked passed. See
`TEMPORARY_DEMO_2026-11-17.md` for the live demo image and exact morning restore.
