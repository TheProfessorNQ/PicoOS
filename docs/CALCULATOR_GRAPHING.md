# Calculator graph workspace — 0.9.0

The persistent workspace contains six enabled/disabled 96-byte Y expressions,
a validated Cartesian window, table start/step, grid/axes/connected/scatter
flags, angle and complex mode, display policy, and six named list columns.
It uses private `calculator.pset`, PSET schema 3, a 791-byte payload. The envelope
is SDK VersionedSettings with CRC. The payload explicitly encodes flags, six
little-endian binary64 values, six enabled-byte/97-byte expression records,
six 25-byte NUL-terminated list names, and display precision. Decoding validates
the complete payload into a small candidate before replacing the document.
It rejects earlier schemas and malformed bounds/names/flags. Schema 3 has no
compatibility promise during development.

## Screens and controls

- Y= has six inline TextBoxes and CheckBoxes, then Graph, Window, Table,
  Analyze, Solver, Home buttons. Enter advances directly between expressions.
- Graph uses a 288×190 cached indexed4 raster, six curve colors, white scatter
  crosses, and optional grid/axes. Visible buttons are Y=, Window, Zoom +,
  Zoom −, Trace, Table. F7 opens calculations; F9 fits Y. Arrows pan 10%.
- Window exposes all four bounds and table start/step together. Standard is
  ±10; Trig is ±360° or ±2π with Y ±1.5; Square makes world-unit pixel scales
  equal; Fit Y samples enabled functions and selected scatter points.
- Trace uses typed X plus Enter, one-pixel X steps with Left/Right, and
  function selection with Up/Down. A crosshair appears when inside the plot.
  Coordinates use eight significant display digits; calculations retain binary64
  precision. Arrow steps are computed from an anchor and integer step count,
  so returning the same number of steps restores the exact starting X, including
  tiny nonzero values. Enter, reentering Trace or changing the X step size starts
  a new anchor. Small values are not indiscriminately rounded to zero.
- Table uses the shared read-only DataGrid, X plus Y1–Y6, 1,000 rows, and
  on-demand visible-cell evaluation. Start ± moves ten table steps. Empty or
  disabled functions show a dash. Enter/Tab can focus visible toolbar buttons.
- Calculations share a focused form for function, operation, X/lower, upper,
  and second function number. Solver exposes f(X), lower, and upper together.
  To Ans is the only analysis action that publishes a mathematical value.
- Statistics can graph arbitrary paired lists and store a linear fit into Y1.
  Plotting disables other curves without deleting expressions.

F1–F6 activate visible buttons in reading order. Escape backs out/cancels;
Backspace never navigates; F10 remains the resident exit. Rendering, fitting,
and numerical analysis are bounded. Plot/analysis sampling cooperates with
the OS and observes exit/cancel; a bounded event queue preserves other input.

## Numerical contract

`X` is a local, read-only binding that shadows a saved X. Expression evaluation
rejects assignment and non-real results. Graph/table/trace/analysis do not
change X, ANS, or the shared file. Domain errors create gaps rather than
rejecting an entire curve. Structural errors are reported. Connected points
use a screen-jump heuristic, not a mathematical discontinuity proof.

Window endpoints have absolute magnitude ≤1e12; spans are 1e-9 through 1e12
and greater than abs(low)×1e-12. Invalid edits, zooms, and pans retain the
previous valid window. Table start/step must be finite and step nonzero.

| Operation | Algorithm and bound |
|---|---|
| Zero / intersection / solver | Sign-bracket bisection, at most 80 iterations; residual check rejects poles |
| Minimum / maximum | Golden-section search, at most 80 iterations; assumes one extremum in interval |
| Derivative | Central differences with Richardson extrapolation, up to 10 refinements |
| Definite integral | Adaptive Simpson, explicit 18-segment workspace, depth ≤16; reversed bounds supported |
| Analysis expression samples | Shared 4,096-sample budget and OS-yield callback |
| Y fit | 97 samples per enabled curve, plus paired scatter points |

These are approximate numerical tools, not certified bounds. Oscillatory
functions can alias sampling, poles may be missed, even-multiplicity roots may
not form a sign bracket, and a multimodal interval can select an unintended
extremum. Narrow the interval and examine the graph. No CAS, parametric/polar/
sequence graph, contour, or exact symbolic calculus is implemented.

Pure algorithm tests compare roots, derivatives, integrals, extrema and poles
with known results and verify evaluation budgets. The UI ABI workflow tests
exercise field focus, bad window correction, trace/table, graph calculation,
regression/scatter, persistence, and resident exit during sampling. Screenshots
use the actual app draw calls and shared PicoOS font. On the standard Pico 2 W,
function-page focus, plot pan/zoom and Trace coordinates/crosshair passed visual
checks on 2026-11-18. Trace's coordinate-strip flicker prompted a follow-up fix:
X/curve/value labels now belong to the Form, with only changed values damaged;
stepping the graph does not clear the coordinate strip or invalidate the X input.
Automated checks protect the static labels/input frame and verify long-to-short
value restoration. Physical acceptance of that repaint fix passed on 2026-11-18.
The subsequent eight-digit display/anchored-step refinement also passed the
physical zero/seven-steps-out-and-back check on 2026-11-18. Remaining
graph workflows and the deferred Pico Plus 2 W target are not hardware-validated.
