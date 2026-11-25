# PicoOS Application Interaction Guidelines

For displayed symbols and UTF-8 text, `CHARACTER_SET.md` is the authoritative
inventory. Do not substitute `+/-`, `x`, or improvised ASCII for a resident
glyph such as `±`, `×`, `⌀`, or `⌖` when the intended symbol exists.

Status: **required design guidance for new applications and major app revisions.**

PicoOS has a keyboard rather than a touchscreen, but its applications should
behave like compact GUI programs—not like nested command prompts or a sequence
of modal questions. A person should be able to see the current values, move to
the value they want, type, and continue with as little ceremony as possible.

## Default interaction model

The resident F5 Settings page remains a single wrapping list, ordered by daily
use: LCD/keyboard brightness, keyboard dim timer and launcher view; Wi-Fi,
Ethernet, TCP route and Bluetooth; printers and file shares; date/time and UTC
offset; accessory mode, update status, clear recents and shutdown. Thin separators
group these rows without adding submenu steps. Accessory Mode displays a
restart-required hint when focused. The shared `calc/settings_menu.hpp` defines
the order for firmware and simulator; actions use semantic identifiers rather
than visual row numbers. Device edits retain partial row/value repainting.

- Build ordinary data-entry screens from persistent visible controls: labels,
  text boxes, check boxes, buttons, lists, and panels.
- Give the first useful editable control focus when a form opens. A focused
  `TextBox` accepts printable typing immediately. Never require Enter merely to
  enter an editing mode.
- Draw an obvious focus border and insertion cursor. Focus is the keyboard
  equivalent of pointing at a control.
- Enter commits a single-line text box and advances to the next useful control.
  Enter activates a focused button or check box. In a multiline `TextArea`,
  Enter inserts a new line.
- Tab and directional keys move predictably between controls. Do not make users
  traverse unrelated values to reach a common action.
- Alt+Tab moves backward through controls; Alt may be held or tapped first.
  Shift+Tab remains Home. Space toggles a focused CheckBox, as does Enter.
- Directional keys and physical Backspace repeat when held. Shift and Alt are one-shot
  sticky modifiers, so ordinary workflows must not require a two-key chord.
- Backspace is editing-only: it deletes within an editable control and is a
  no-op when the control is empty or no editable item has focus. It must never
  leave a field, navigate, cancel, close a screen, or exit an app.
- Escape cancels an operation or returns to the previous screen. Keep Escape
  separate from Backspace in every input handler, including custom editors.
- Keep primary actions visible as buttons. Function keys may accelerate an
  action, but must not be the only discoverable route.
- Numbered or lettered menu shortcuts must stay attached to the same item
  while scrolling. Do not renumber the visible rows and change what a key
  activates. Calculator uses `1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ` within
  each category; offscreen items remain directly selectable, in either case.
- Treat F10 as the PicoOS-owned global **Exit app** action. Do not assign F10 to
  cancel a form or perform app-specific work. Propagate the resident exit request
  from every input and presentation yield point.
- Prefer editing several related values in one form over a wizard that asks one
  question per screen. Use another screen only when the task or available space
  genuinely requires it.
- Preserve entered values when moving focus or visiting a secondary view.
  Avoid forcing the user to re-enter information after validation errors.

## Navigation budget

During simulator review, count the interactions for the most common task. A
normal field-to-field workflow should be roughly: focus, type, Enter; focus,
type, Enter; activate the visible action. If the user must repeatedly press
Enter to open editors, dismiss explanation screens, or walk through values they
do not want to change, revise the screen before adding features.

Custom canvases remain appropriate for graphs, geometry, games, and other
direct-manipulation surfaces. Surround their data entry and commands with the
same focus and control conventions where practical.

## Font and layout contract

Firmware and the Windows simulator use the same shared 5x7 bitmap glyphs:

- glyph pixels: 5 wide by 7 high;
- horizontal character advance: 6 pixels;
- normal text line advance: 8 pixels;
- control `TextArea` line advance: 10 pixels, adding three pixels of leading.

All values scale by the requested integer text scale. App layouts must use these
metrics rather than assuming a host font or the retired 3x5 firmware font. The
shared definition is `sdk/include/calc/font5x7.hpp`.

## Review requirement

Ordinary edits and focus changes must not clear/redraw the entire LCD. Repaint
affected controls, restore closed overlays, and reserve full-page painting for
initial entry, actual page/layout changes or scene-wide changes that require it.
Apply the same rule to status and progress updates: repaint changed regions,
leave fixed content alone, and skip painting when nothing visible changed.
This applies within each control: keep checkbox labels, unchanged list rows,
text outside an edit/caret region, and unaffected progress-bar pixels steady.
For vertical scrolling, favor newly exposed rows first when that can use the
same rendering work; do not trade responsiveness for a cosmetic scan direction.
See the incremental drawing contract in `UI_CONTROLS.md`.
Use shared Form automatic invalidation and `draw_updates` rather than maintaining
per-app dirty-control/focus/dropdown lists. Set properties, batch the repaint,
then present. Apps remain responsible for page transitions and custom canvases.
For large tables, use DataGrid's `draw_updates` so editing and selection repaint
individual cells; repaint the complete grid only when its viewport/layout needs
it or its model is broadly invalidated.
Check this on hardware: the simulator's presentation can hide intermediate
clears that are visible on the physical display.

Before calling an interactive app complete, run its main workflow in the
Windows home-screen emulator as a human would. Record and correct avoidable
modal steps, unclear focus, excessive navigation, clipped text, and controls
whose keyboard behavior differs from this document. Specifically verify that
repeated Backspace on an empty field cannot close the screen or app.
