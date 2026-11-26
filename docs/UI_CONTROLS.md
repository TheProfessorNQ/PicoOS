# PicoOS Application UI Controls

Status: **allocation-free SDK implementation.** The toolkit is app-linked
and may evolve without changing the Calc ABI. Include it with:

```cpp
#include <calc/ui.hpp>
```

## Placement and ownership

Controls compile into each application's `.capp`. Their code normally executes
from the managed flash/XIP app slot; only live control state occupies the app's
SRAM arena. The toolkit uses no heap, exceptions, RTTI, firmware-private APIs,
or operating-system facilities.

The toolkit is intentionally not a firmware service. This keeps widget behavior
out of the long-lived binary ABI while applications establish the controls and
interaction patterns they actually need. A proven low-level drawing operation
may later move into the ABI without moving the control model itself.

`Label`, `Button`, and `CheckBox` retain their `std::string_view`; the referenced
UTF-8 text must remain alive as long as the control uses it. Their width fitting
stops only between complete code points. The text editors own fixed
`N`-byte UTF-8 editing buffers. Controls and forms do not own one another and
must remain alive while registered with a form.

## Damage within a control

The test-only [remote UI route](REMOTE_UI_TEST.md) can capture actual Calc LCD
memory and drive normalized key taps for layout, value and focus checks. These
settled screenshots do not prove flicker-free repaint timing. Retain the host
damage/pixel tests and targeted physical visual checks for that requirement.

Use `Form::draw_updates()` after a batch of model/input changes. Built-in
controls record screen-relative damage themselves; apps should not recreate
this bookkeeping. A checkbox value/focus change touches its small box, not its
label. TextBox caret movement restores the old/new caret strips; edits repaint
the affected suffix or the text band if horizontal scrolling changes. TextArea
caret movement uses strips, while edits repaint the potentially reflowed rows.
ListBox selection repaints the old/new rows; ProgressBar changes repaint only
the gained/lost fill strip. Buttons and list/choice controls update their focus
borders separately. Text setters repaint the text band, and ComboBox popup
selection uses the list's row damage. Geometry, visibility, style changes and
explicit `invalidate()` can legitimately require a complete footprint repaint.

`Control::invalidate(Rect)` is available to custom widgets. Damage coordinates
are screen-relative. Six pending regions are stored without allocation; overflow
falls back to the whole control. A Form acknowledges damage only after every
paint succeeds, so failed updates can be retried. The Form reconstructs layers
through a clip and skips hidden underlayers when an opaque control covers the
damage. Do not bypass this by clearing the page on every input event. Older apps
with explicit full-page redraw loops still need to adopt the Form update path.

Vertical scrolling necessarily changes the visible contents. DataGrid,
TextArea and ListBox paint bottom rows first when scrolling down and top rows
first when scrolling up. Each row/cell is erased immediately before its contents
are painted; vertical DataGrid scrolling preserves the headings and outer frame.
Horizontal DataGrid scrolling replaces headings and body cells in place, keeping
the outer frame intact. Any uncovered space after the last column is cleared by
row. It does not blank the entire grid before showing the new columns.
TextArea collects up to 32 visible line offsets in one forward layout walk, then
visits them in either order; larger non-Calc viewports fall back to forward
painting. There is no display framebuffer or reverse SPI/DMA transfer. Host
tests check final pixel equivalence, order, and equal drawing traffic in either
direction; physical timing and visual acceptance remain pending.

## Common properties

Every control derives its common state from `calc::ui::Control`:

- numeric `id` used in event results;
- `Rect` bounds with signed position and unsigned size;
- foreground, background, border, focus, disabled, and accent colors;
- text scale and padding through `Style`;
- visible, enabled, focused, and opaque state;
- setters for bounds, position, size, style, and individual common colors.

Invisible controls do not draw or receive focus. Disabled controls draw with
disabled colors and are skipped by focus navigation. Labels are transparent by
default; call `set_opaque(true)` when their background should be filled.

## Controls

| Type | Purpose | Focus behavior |
|---|---|---|
| `Panel` | Filled, bordered grouping surface | Never focusable |
| `Label` | Fixed non-owning text | Never focusable |
| `Button` | Bordered action | Confirm returns `activated` |
| `CheckBox` | Boolean option with label | Enter or unmodified Space toggles and returns `changed` |
| `TextBox<N>` | Fixed-capacity single-line UTF-8 editor | Focused text inserts immediately, Left/Right move the caret, Backspace deletes, and Enter commits and advances focus |
| `TextArea<N>` | Fixed-capacity multiline UTF-8 editor with wrapping and vertical scrolling | Text inserts at the cursor, arrows move, Enter adds a line, and Backspace deletes |
| `ListBox` | Scrolling single-selection list | Up/Down highlight a row, Enter activates it, Tab moves to the next control |
| `ComboBox` | Compact field with a fixed set of choices | Enter opens or commits, Up/Down browse the open list, Escape closes it and keeps the committed value, Left/Right change a closed field |
| `DataGrid<N>` | Scrollable table with headers and optional inline editing | Arrows select cells, typing starts a draft, Enter commits and advances down a row |
| `ProgressBar` | Displays completed units through `set_progress(completed, total)` | Never focusable |
| `Slider` | Horizontal integer value with configurable ticks and Left/Right/None readout | Left/Right adjust; Home/End select endpoints; Enter advances focus |
| `Image` | Displays a named 16-color resource from the current package | Never focusable |

`TextArea<N>` owns its bounded document buffer, inserts at the cursor, wraps
at spaces where possible, and keeps the cursor in a vertically scrolling
viewport. Multiline layout uses PicoOS's shared simulator/firmware 5x7 font
envelope: characters advance six pixels horizontally and lines advance ten
pixels vertically, leaving three pixels of leading. Ordinary display text uses
an eight-pixel line advance. Tab remains reserved for form navigation so
keyboard users can leave the editor without a pointer.
Long words wrap at the field width. Only Enter inserts a newline. A focused
`TextBox` shows its caret at the insertion point and scrolls to show the
trailing characters while typing.

Home/End and Ctrl+Left/Right move to the beginning/end of a TextBox. In a
TextArea they target the current newline-delimited logical line, even when it
wraps. Shift+Left/Right selects complete UTF-8 characters, including newlines.
Shift+Up/Down extends a TextArea selection by visual row. Plain Left/Right
collapses a selection to its near/far edge. Ctrl+Space toggles selection by
plain arrows, and Ctrl+A selects the entire field. Typing replaces selected
text if the replacement fits. Backspace and Delete remove the selected range.
Forward app-level Ctrl+A and Ctrl+Space events to the focused text editor.
These keys also work inside an active DataGrid cell editor; they do not commit
the draft or navigate out of it. See `KEYBOARD.md` for the PicoCalc green labels.

`Form<N>` stores at most `N` non-owning control references. Registration order
is drawing and focus order. Tab, Down, and Right move forward; Alt+Tab, Up and
Left move backward. Alt may be held or tapped first on PicoCalc. Shift+Tab is
Home, not reverse focus. The desktop may intercept a held Alt+Tab chord for
window switching; the shared event contract still supports Alt-modified Tab.
Focus skips labels, panels, hidden controls, and disabled controls.
The first enabled control receives focus and typing goes directly to a focused
text box; Enter commits it and advances focus without a separate edit mode.
Backspace is first offered to the focused editor so it can delete; when empty or
otherwise unhandled, it remains a no-op and never leaves the form. Escape
(`CALC_KEY_BACK`) returns `cancelled` to the application. This distinction is a
toolkit contract: custom controls must not turn an unhandled Backspace into
navigation or cancellation.

Use `form.focus(id)` to move directly to a known editable control after an
app command. `calc/symbol_grid.hpp` provides the same extended-symbol grid
used by Notepad and Character Map. Apps can use `selected().codepoint` with
their editor's TEXT event handling to insert the selected Unicode character.
`SymbolGrid::draw_updates` retains its last selection/page/origin and paints only
the old/new selected cells when movement stays on the same page. A category/page
change replaces grid cells, including clearing unused cells on a short page;
unchanged/boundary input does not repaint. Use `draw` for initial or forced
restoration after an overlay, and pass the surrounding background color when
it differs from the default dark panel. Character Map0.3 uses this path and
updates only the changed suffixes of its codepoint/name/UTF-8/item text.

Keep the `ListBox` and `ComboBox` item array and its strings alive while the
controls use them. Both expose a zero-based `selected_index()`. An empty list
or combo skips focus. A combo's dropdown draws above the other form controls
and opens above the field when there is more room there.

## Slider

Include `<calc/slider.hpp>` and register the control with the same Form as other
widgets. It is app-linked, allocation-free and does not change the app ABI.

```cpp
calc::ui::Slider slider(7, {12, 76, 296, 32});
slider.set_range(0, 100);              // inclusive signed 32-bit endpoints
slider.set_step(1);                    // positive integer keyboard increment
slider.set_tick_count(11);             // includes both endpoints
slider.set_value_position(calc::ui::SliderValuePosition::right);
slider.set_value(85);
```

`SliderValuePosition` has `left`, `right`, and `none`; Right is the default.
The numeric field reserves space for the range's widest endpoint so changing
the digit count does not move the track. None gives that space to the track.
The value is an integer; apps may map it to scaled units in their own model.
Default range is 0..100, value 0, step 1 and 11 ticks. Inverted ranges and zero
steps return false without changing the configuration; equal endpoints are
allowed. Values clamp to the range. Ticks are visual divisions independent of
step size: zero hides them, one centers a mark, and two or more include both
endpoints with evenly rounded pixel spacing. Counts exceeding the available
track pixels coalesce to one mark per pixel. The thumb does not snap to ticks.

Left/Right change the value; Home/End or Shift+Left/Right select the endpoints.
At an endpoint, an arrow keeps focus on the slider. Enter advances focus;
Tab/Alt+Tab and Up/Down use normal Form navigation. Backspace does nothing.
Common bounds, visibility, enabled state and Style properties apply; accent
colors the filled track, border the unfilled track, and focus the thumb ring.

Call `Form::draw_updates()` after input/model changes. Slider compares against
its last successful paint, coalescing many value changes. Movement restores
only the old/new thumb, changed fill strip and changed numeric suffix. Focus
only repaints the thumb. Unchanged polls draw nothing. Range, tick count,
readout position, geometry or style changes can repaint the whole footprint;
Form still owns restoration of popup overlap and moved/hidden controls. No
framebuffer is required. Controls Demo 0.4.5 has a Slider page with live readout
position and tick-count selectors. Physical movement, release, readout placement
and tick changes passed on 2026-11-19. The user found the white inset visually
left-biased despite geometric centering; the one-pixel shift tried in 0.4.1
looked right-biased and was rejected. The centered 3x3 square in 0.4.2 was
confirmed centered but disliked. The 5x5 circle in 0.4.3 still looked off-center
on the physical panel despite symmetric captured pixels. Per the user's request,
0.4.4 replaced the inset with a centered 3x13 vertical line; the user liked it.
Version 0.4.5 trims its four outer tip pixels: the body is 3x11, and only the
middle column extends one pixel above and below the 11x11 circle (35 white
pixels total). The old/new damage bounds remain 11x13 so
both extensions are erased during movement. Pixel tests check the marker mask
and complete incremental restoration; physical appearance awaits confirmation.
The outer circle and value position are unchanged.

## DataGrid

Include `<calc/data_grid.hpp>`. A grid reads the visible cells from the app's
data source and holds only the selection, viewport, and one `N`-byte UTF-8
editor. Rows can come from an array or be computed on demand. Keep the column
descriptors, heading strings, and source context alive while the grid uses
them. Cells show one line of text. The read callback returns a view valid until the next read or write
callback. When a write succeeds, save or copy the supplied text during that
call. Returning `false` leaves the draft visible and available for correction.

```cpp
calc::ui::DataGridColumn columns[]{
    {"Feature", 100U},
    {"Actual", 80U, true, true},
    {"Notes", 116U, true},
};
calc::ui::DataGrid<32> grid(5, {12, 52, 296, 184});
grid.set_data(row_count, columns, {&worksheet, read_cell, write_cell});
grid.set_row_height(20);
grid.set_column_width(2, 144);
form.add(grid);
```

Column widths are in pixels. The application assigns them initially and can
change an individual width with `set_column_width`. The third and fourth
descriptor fields enable editing and right alignment. Omit the write callback
for a read-only grid. `selected_cell()` reports zero-based row and column
coordinates. A grid with no rows still draws its headers and skips focus.
The optional `DataGridSource::cell_foreground` callback can return a text
color for a displayed body cell or pass through its supplied default color.
Headings, disabled cells, and the active draft use their normal styles.

Arrows move the selection and scroll in either direction. Typing begins a
replacement draft. F2 starts editing the current value. While editing,
Left/Right move the caret and Backspace deletes one code point. Backspace on a
selected editable value starts a draft and removes its last code point. An
empty cell stays selected. Enter or Up/Down commits the draft and moves to
the next or previous row. Tab commits and moves to the next form control.
Escape discards the draft. Enter on a read-only cell reports `Action::activated`
so an app can open the selected record. `Action::changed` signals a committed
edit, while `commit_rejected()` lets an app show its own validation message.

### DataGrid incremental painting

Use `grid.draw(canvas)` for the initial paint or after restoring a page/overlay.
For subsequent input and focus changes, call `grid.draw_updates(canvas)` and
then present. The grid repaints the old/new selected cells (one cell while
editing), affected column headings and, on focus changes, its outer border.
It does not erase the grid first. Vertical scrolling repaints body cells;
horizontal scrolling repaints headings and body cells, plus any uncovered row
tails. Both preserve the outer frame. Row/column geometry changes, style/enabled
changes, first paint and recovery after a drawing error trigger a complete grid
repaint. No framebuffer or heap allocation is involved.

The app still schedules painting; the control decides which cells to paint.
When registered with a Form, `form.draw_updates(canvas, background_color)`
automatically calls the grid's cell-level update path. Apps need no special
grid-ID dispatch or dirty-control list. Standalone grids may use their own
`draw_updates` directly. Alt+Tab commits and moves backward; rejected edits
retain the draft and focus, just as forward Tab does.

After changing model values or cell colors outside the grid's editor, call
`grid.invalidate_cell({row, column})` for each affected cell, or
`grid.invalidate()` for a broad change. Eight distinct pending cells fit in
the bounded damage list; overflow safely requests a full repaint. If a write
callback recalculates other cells, the app must invalidate those too. Changing
column descriptors directly (headings, widths or formatting), hiding/showing
without a paint between, or restoring obscured content requires `invalidate()`
or `draw()`. Use `set_column_width` for automatic layout invalidation. When
moving/resizing/hiding a grid, the app must restore its old footprint. Transparent
grids require app-owned background restoration and use complete painting.

## Packaged images

Convert a small indexed or limited-palette PNG to a resource before packaging.
The converter accepts up to 16 colors including one optional fully transparent
color. Save the output inside the app's `resources/` directory and enable that
directory in `app.toml`.

```powershell
.\scripts\pack-image.ps1 -Source .\diagram.png -Destination .\apps\my-app\resources\diagram.pim4
```

```cpp
calc::ui::Image diagram(5, {16, 48, 128, 96},
                        calc::sdk::Resources(api), "diagram.pim4");
```

`Image` draws at native resolution inside its bounds with optional
transparency. It reads at most 512 pixel bytes per row and closes the package
resource after each draw. A `PIM4` file starts with the four bytes `PIM4`,
little-endian 16-bit width and height, a palette count, and a transparent index
(`255` for opaque). Three RGB bytes per palette entry follow, then
high-nibble-first rows padded to whole bytes. Use ABI 0.17 or later for apps
that require the resource service.

## Minimal example

```cpp
calc::sdk::Canvas canvas(api->display);
calc::ui::Label title(1, {16, 16, 288, 20}, "SETTINGS");
calc::ui::TextBox<24> name(2, {16, 48, 288, 28}, "NAME");
calc::ui::CheckBox sound(3, {16, 88, 288, 24}, "SOUND", true);
calc::ui::Button save(4, {16, 128, 96, 28}, "SAVE");

calc::ui::Form<4> form;
form.add(title);
form.add(name);
form.add(sound);
form.add(save);

canvas.clear(CALC_COLOR_RGB(9, 13, 25));
form.draw(canvas);
canvas.present();
```

Pass each successfully polled `CalcInputEvent` to `form.handle(event)`. The
returned `EventResult` identifies both the action and control ID, so application
code can react without callbacks, allocation, or captured ownership.
After processing the event and updating model-dependent properties, call:

```cpp
form.draw_updates(canvas, CALC_COLOR_RGB(9, 13, 25));
canvas.present();
```

Do the same after asynchronous model changes. Batch related setters before
painting. No app-owned old-focus, dirty-ID or dropdown-footprint list is needed.

## Incremental drawing on the LCD

Prefer the smallest practical redraw region. This applies to status and progress
screens as well as interactive forms: unchanged polling results require no
painting, and changing a byte count must not erase the title or whole page.
Where practical, update only the changed strip of a progress bar. Throttle
visual progress updates if needed while continuing prompt input/cancel polling.

`canvas.clear()` followed by `form.draw()` is an initial-page paint, not the
ordinary response to typing or moving focus. The PicoCalc displays drawing
operations as they arrive; repeatedly erasing the screen creates visible flashes.
`present()` does not turn those operations into a buffered frame swap.

Use `form.draw_updates(canvas, background_color)` for ordinary updates. Controls
invalidate themselves when properties/input change; Form tracks previous bounds,
visibility, revision and popup footprints. It restores moved/hidden controls and
closed dropdowns, repaints intersecting layers in registration order, and keeps
the active popup on top. Software clipping bounds every operation to its damage
region, including when a full-page Panel or packaged Image lies underneath.
DataGrid keeps its finer cell-level damage. No framebuffer or heap is added.

Common scalar/style setters skip unchanged values. Non-owning text setters
invalidate explicitly because their backing bytes can change in place; call
`control.invalidate()` after changing a borrowed buffer without its setter.
List/model changes require their setter or explicit invalidation. Custom widgets
derive from Control and invalidate on a visible change; they may supply their
own `draw_updates` for finer damage like DataGrid. Full `draw()` must remain
available for restoring an overlapped region.

The app owns page/layout changes and custom content outside the Form. Register
custom content as a control if other controls can cover it, so Form can restore
that layer. Initial page entry still clears once and calls `form.draw(canvas)`;
`present()` follows the batch, not each setter. `draw_control` remains available
for deliberate manual painting, but is not the normal app-development pattern.
The OS owns the physical display and drawing ABI; the app-linked GUI framework
owns control repaint bookkeeping, avoiding a new resident widget ABI.

The complete interactive reference is `apps/controls`. It runs in the desktop
simulator and cross-compiles into `controls.capp` from the same source.
All app workflows must also follow `docs/UX_GUIDELINES.md`.

## Deliberate first-version limits

- Explicit pixel bounds rather than an automatic layout engine.
- One text scale per control; labels, buttons, check boxes, and text boxes remain single-line.
- Text editing moves by Unicode code point. The keyboard supplies ASCII by
  default, and apps can supply extended symbols through TEXT events.
- Keyboard focus only; there is no pointer/touch input.
- No dynamic child collection, callbacks, animation, or retained screen stack.

These limits match the PicoCalc's keyboard-driven 320x320 interface and keep
memory use predictable. Add richer controls only in response to real app needs.
