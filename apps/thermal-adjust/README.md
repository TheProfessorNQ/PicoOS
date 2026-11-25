# Thermal Adjust

Thermal Adjust is a native PicoOS dimensional-metrology worksheet. It keeps the
selected UUT material, nominal dimension, UUT temperature, instrument
temperature, display units, custom UUT CTE, and instrument CTE in recoverable
application settings. The current measured value is intentionally not persisted.

## Measurement model

The result is normalized to the ISO 1 reference temperature of 20 °C (68 °F)
using the first-order correction

```text
instrument correction = measured × instrument CTE × (instrument temperature - 20 °C)
UUT correction        = measured × UUT CTE        × (UUT temperature - 20 °C)
adjusted measurement  = measured + instrument correction - UUT correction
deviation             = adjusted measurement - nominal
```

CTEs are stored in µm/m/°C. This is the ordinary first-order dimensional
metrology model, using the actual measured dimension for both expansion terms.
Nominal is used only for comparison: changing it changes deviation, not the
thermal correction or adjusted measurement. CTE values in the equations are
multiplied by 1e-6 to convert the stored units.
The sign convention accounts for a warm instrument scale reading too small and
a warm UUT being physically too large. NIST's general measurement model and
discussion of CTE uncertainty are in Ted Doiron, *Uncertainties Related to
Thermal Expansion in Dimensional Metrology*:
https://emtoolbox.nist.gov/publications/NCSLIMeasure011-2006.pdf

Built-in material values are nominal workflow defaults, not material
certificates. Alloy, heat treatment, temperature range, and supplier can change
CTE materially. The selected CTE is always visible, and `Custom` accepts a
traceable value from the UUT's documentation. The instrument CTE is likewise
editable in Setup and defaults to gage steel's 11.5 µm/m/°C.

## Interaction

The main worksheet is a persistent control form. Nominal dimension receives
focus first; typing goes directly into the focused field, and Enter validates,
commits, and advances. The current material, all entries, and the adjusted
result remain visible together. Typing into a previously committed field
replaces its displayed value; using Left, Right, Home, End, Delete, or Backspace
first edits that value in place. Alt+Tab moves focus backward.
Leaving an edited field with Tab, Alt+Tab, arrows, a field shortcut, or a
material/Setup shortcut also validates and commits it. An invalid draft keeps
focus and its text, with an error message, until corrected. Untouched empty
fields can be skipped. This prevents another field's refresh from erasing a
draft. The result panel shows adjusted measurement, signed correction, and
signed deviation from nominal together.

- `F1`: open the visible material/CTE selector
- `F2`–`F5`: focus nominal, UUT temperature, instrument temperature, or measured
  dimension without opening another editor
- `F6`: open the visible units/instrument-CTE setup form
- Arrow keys and Tab: move through the same controls without function keys
- Enter: commit a text box, activate a button, or choose a list item
- Backspace: delete within the focused text box; it is a no-op when empty and
  never leaves a field or screen
- Escape: cancel a secondary form or leave the worksheet
- F10: resident global app exit from anywhere

Temperature entries accept `F` or `C`, and dimension entries accept `mm` or
`in`, case-insensitively and with optional whitespace. A suffix overrides the
configured input unit for that entry without changing the display preference.
The displayed `°F` and `°C` suffixes are accepted on re-entry as well.

## Rendering and verification (0.4.0)

Worksheet, material selection, and Setup use retained forms and `draw_updates`.
Typing, focus, results, and status changes invalidate their own controls; only
page entry clears the screen. Result labels retain stable backing storage and
are updated only when their formatted value changes. The material CTE label
and Custom editor are mutually exclusive. Invalid Custom Use and Setup Save
display their error immediately, without waiting for another key.

The app reserves a 20 KiB stack for the retained controls and existing call
headroom. The settings schema is unchanged. Version 0.4.0 intentionally changes
the correction basis from nominal to measured and adds deviation. Host pixel
tests cover damage bounds, full/incremental restoration, dropdown cancellation,
validation errors, caret editing, and reverse focus. The standard Pico 2 W
package passes validation and stack/memory gates. The 2026-11-19 storage remote
route admits this exact revision; actual Calc typing, dropdown cancellation,
reverse focus and Setup cancellation pass, with saved settings unchanged.
The original 0.3.0 human check exposed lost nominal drafts and the undesired
nominal-based calculation. Regression tests now cover focus-loss commits,
invalid-draft retention, persistence, field preservation across secondary forms,
and signed correction/deviation with unequal nominal and measured dimensions.
The user passed the corrected revision's physical check on 2026-11-19:
F-key field changes without intervening Enter preserved nominal; the 100 mm
nominal/101mm measured/30C UUT/20C instrument example produced the expected
adjusted value, correction and deviation without whole-screen flicker.
