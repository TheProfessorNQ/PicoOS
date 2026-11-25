# PicoOS Character Set

Status: **implemented in provisional ABI 0.10**. This is the required quick
reference for any conversation that creates PicoOS UI, labels, formulas, or
metrology output. Read it before inventing a replacement glyph or modifying the
font.

## Contract

- Text passed to `CalcDisplayApi::draw_text` is UTF-8.
- The resident OS owns the 5×7 bitmaps. Applications store only their UTF-8
  strings, so using an extended symbol does not copy the font into every app.
- Every glyph is five pixels wide by seven high, advances six pixels, and uses
  an eight-pixel ordinary line advance at scale 1.
- Printable ASCII U+0020–U+007E is complete. `a`–`z` are real lowercase
  designs, not aliases of `A`–`Z`.
- Invalid UTF-8 and unsupported code points render as the replacement/question
  glyph. Text fitting never splits a multi-byte UTF-8 sequence.
- `TextBox` and `TextArea` accept well-formed UTF-8 and move or delete by
  code point. Capacity is measured in bytes. An app can insert a symbol with a
  TEXT event. The stock keyboard produces ASCII text events. In Notepad, use
  **F2 Symbols**, arrows, Tab for the next category, and Enter to insert at
  the current position. Escape dismisses the picker.

The machine-readable source of truth is
`sdk/include/calc/font_symbols.hpp`; the actual bitmaps and allocation-free
codec are in `sdk/include/calc/font5x7.hpp`. The Character Map app reads that
same catalog. If this document, the app, and code ever differ, fix the document
and app to match the header in the same change.

## Quick inventory

### Metrology and GD&T (30)

| Characters | Included meanings |
|---|---|
| `° ± µ ′ ″` | Degree, plus-minus, micro, prime/foot, double-prime/inch |
| `↧ ∥ ⌀ ⌒ ⌖` | Depth, parallelism, diameter, profile of a line, position |
| `⌭ ⌮ ⌯ ⌰ ⌱ ⌲` | Cylindricity, all-around profile, symmetry, total runout, dimension origin, conical taper |
| `⌴ ⌵ ⏤ ⏥` | Counterbore, countersink, straightness, flatness |
| `Ⓕ Ⓛ Ⓜ Ⓟ Ⓢ Ⓣ` | Free state, LMC, MMC, projected zone, RFS, tangent plane |
| `□ ○ ◎ ⟂` | Square, circularity, concentricity, perpendicularity |

The glyphs identify symbols; they do not by themselves construct or validate a
feature-control frame. A future GD&T control should compose these glyphs with
boxes, datum references, values, and the applicable ASME/ISO rules.

### Mathematics and science (52)

| Characters | Included meanings |
|---|---|
| `¬ × ÷ − ∓` | Logical not, multiply, divide, mathematical minus, minus-plus |
| `² ³ ⁰ ⁺ ⁻ ₀ ₁ ₂ ₃ ₄ ₅ ₆ ₇ ₈ ₉` | Common superscripts and digit subscripts |
| `¼ ½ ¾` | Common fractions |
| `← ↑ → ↓ ↔` | Direction arrows |
| `∂ ∆ ∇ ∈ ∉ ∏ ∑` | Calculus, sets, product, and summation |
| `√ ∛ ∜ ∝ ∞ ∠ ∫` | Roots, proportional, infinity, angle, integral |
| `∧ ∨ ∩ ∪ ⋅` | Logic/set operators and dot operator |
| `≈ ≠ ≡ ≤ ≥` | Comparison and equivalence |

### Greek (26)

`Γ Δ Θ Λ Ξ Π Σ Φ Ψ Ω` and
`α β γ δ ε θ λ μ π ρ σ τ φ χ ψ ω`.

### Technical typography (12)

`– — ‘ ’ “ ” • … ℃ ℉ Å �`

## Application use

Source files are UTF-8, so a label can normally contain the glyph directly:

```cpp
canvas.text(12, 20, "Position ⌖  0.25 ± 0.02 mm", color);
```

For named, encoding-independent references use `calc/font_symbols.hpp`, then
encode into a five-byte buffer:

```cpp
char text[5]{};
const auto length = calc::font5x7::encode_utf8(
    calc::font_symbols::position, text);
canvas.text(12, 20, {text, length}, color, 3U);
```

Useful named constants currently include `degree`, `plus_minus`, `micro`,
`diameter`, `position`, `perpendicular`, and `parallel`. The full
`font_symbols::catalog` supplies code point, category, and display name for all
120 extended symbols, including the visible replacement character.

## Visual and on-device references

- Launch **Character Map** to browse by category with the arrow keys; Tab
  changes category and Escape exits. It shows the glyph, Unicode code point,
  UTF-8 byte sequence, and name.
- `outputs/screenshots/picoos-font-complete.svg` is generated from the actual
  bitmap functions by the `picoos-font-sheet` host tool. Regenerate it whenever
  glyphs change; do not hand-edit the image.
- `outputs/screenshots/picoos-font-complete.png` is the shareable raster render
  of that same specimen.
