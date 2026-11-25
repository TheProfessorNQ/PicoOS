# Calculator 0.9.0 comprehensive overhaul

Work began November 14 and completed November 15, 2026. This is a feature
candidate for user review, not a declaration of frozen ABI/data formats or
integrated PicoCalc readiness.

## Delivered behavior

- Eight command categories and an expanded alphabetical syntax catalog;
  eight-expression history, correction in place, and a full Answer Details grid.
- Six color-coded enabled Y functions, persistent Window/Table settings,
  Standard/Trig/Square/Fit presets, pan/zoom, typed-X trace and scrolling table.
- Value, zero, minimum, maximum, intersection, derivative, integral, and a
  bracketed numeric solver with explicit To Ans publication.
- Arbitrary named list columns in the SDK DataGrid; named X/Y statistics,
  scatter, and linear fit stored into Y1. Matrix cells also use SDK DataGrid.
- Complex numbers and mode, real matrices through 5×5, matrix arithmetic and
  powers/inverse/determinant/RREF/transpose, list generation/transforms,
  normal/binomial/Poisson functions, hyperbolic functions and implicit products.
- Normal/scientific/engineering display, 1–14 significant digits, default 12;
  full precision is retained internally. CROSS, NORM, UNIT remain available.
- CVAR v3 typed shared storage, transactional value edits, immutable validation
  before decode, and explicit backup-before-reset recovery of incompatible data.
- Private PSET schema 3 for graph, mode, display, and named-column preferences.
- Cached graph raster and cooperative plot/fit/analysis sampling. Exit is
  observed during computation; other input is queued rather than discarded.

## Verification

- All **96 Release host/simulator tests passed** after the final source changes.
  Debug testing also passed during development. Release log:
  `build/calculator-release-verification.log`.
- Extended engine tests check complex products/division/root, implicit products,
  matrix powers/inverse/RREF/indexing, singular/ragged rejection, list helpers,
  normal/inverse-normal/binomial/Poisson reference values, formatting, CVAR v3
  type round trips, workspace validation, derivatives/integrals/extrema/roots,
  poles and exhausted budgets, in addition to the previous calculator tests.
- A new real-entry-point ABI workflow test covers home evaluation, Answer
  Details, failed variable overwrite, Y=, graph, trace, table, invalid-window
  correction, zero calculation, named columns, rejected DataGrid save,
  regression/scatter, matrix editing, numeric display, fresh-launch persistence,
  resident exit during plotting, and exact preservation of recovery bytes.
- Screenshots come from the actual application C ABI drawing calls rendered
  with PicoOS's shared 5×7 font and indexed raster. They are not design mockups.
  `calc_calculator_ui_tests.exe build/calculator-screens` reproduces the PPM
  captures; final PNGs are in `outputs/screenshots/calculator-0.9.0/`.
- All **22 portable packages** built and passed strict validation/budget checks.
  Calculator is **239,528 bytes**, with **189,184 XIP bytes**, **88,992 static RAM
  bytes**, **1,024 heap bytes**, and **24,576 stack bytes**: total mutable arena
  **114,592 / 196,608 bytes**. No PSRAM is assumed. Package SHA-256:
  `869b8ea22aea653e32fc790777531ad23b123c1c31008be1b85b6871ae7cf363`.
- The SD bundle and 22-app portable Windows emulator were rebuilt. Existing
  standard Pico 2 W and Pico Plus 2 W UF2 artifacts were reused in the bundle;
  no resident/ABI/firmware source changed and neither firmware target was
  rebuilt in this calculator-only session.
- `outputs/PicoOS Emulator.zip` SHA-256:
  `2c9394a41aa70d927732c626afe66e9e789d39fdac3e211bb1404dac638dc9bb`.

## Device stack audit

The pinned Arm GNU 15.2.rel1 compiler, Release flags and `-fstack-usage` were
used again; the reproducible command is in the preceding
[0.7.1 proof](CALCULATOR_REVIEW_2026-11-14.md). Current output is
`build/apps-pico2w/calculator-stack-review.su`.

| Function/frame | Bytes |
|---|---:|
| calc_main | 4,424 |
| evaluate / evaluate_expression | 6,008 each |
| evaluate_expression_with_variable | 6,368 |
| numerical_integral | 1,408 |
| Workbench::activate | 1,024 |
| deserialize | 1,136 |
| Parser::primary | 176 |
| Parser::unary | 80 |
| Parser::expression | 56 |
| Parser::combine | 1,032 |
| Parser::function | 536 |

An intermediate revision materialized complex Value temporaries in recursive
parser frames. In-place scalar/complex assignment removed those temporaries;
depth and scratch storage remain bounded at 16. The main/evaluator/recursive
frame accounting plus bounded analysis/leaf helpers fits the 24 KiB allocation.
This compiler audit is not a hardware stack high-water measurement; newlib
leaf calls and complete runtime paths still require integrated device checks.

## Deliberate contracts and limits

- Calculator now uses relocatable **format 0.4 XIP-only** packaging. The expanded
  code exceeds the hybrid SRAM code partition. This uses an existing loader
  contract; no whole-firmware app or PSRAM requirement was introduced.
- Binary64 transcendental math uses bundled newlib 4.5.0 `libm`/`c_nano` from
  the existing pinned Arm toolchain; the host uses its standard math library.
  Lock metadata documents this usage. No new toolchain or runtime download is
  required for builds. The upstream notice is checked in under
  `apps/calculator/licenses/newlib.txt` and accompanies emulator/SD/app releases.
- CVAR v1/v2 and old private settings are intentionally incompatible. Launch
  preserves unreadable data. Recovery requires a second F9 and refuses to
  overwrite an earlier recovery copy. A failed shared write does not commit
  live mathematical values; preference failures are explicitly session-only.
- Lists remain bounded at 32 real elements, names at 48 variables/24 bytes,
  strings at 96 UTF-8 bytes, matrices at 5×5, and ordinary magnitudes below 1e100.
- Numerical calculus/graph sampling is approximate. It cannot prove all roots,
  poles, oscillations, or extrema were found. The guide documents brackets,
  signatures, finite limits, and the left-tail NORMALCDF convention.
- TI-BASIC, symbolic CAS, exact fractions/surds, parametric/polar/sequence graphs,
  nonlinear regression and inferential tests are not implemented. No TI parity
  claim is made. Familiarity is in organization and common workflows.

## Remaining validation

Standard Pico 2 W: integrated PicoCalc input/display/SD/XIP execution,
responsiveness, repeated launch/exit, interrupted writes and stack high-water
remain pending. Pico Plus 2 W: the same integrated checks remain pending
separately. Physical keyboard feel and dense-screen legibility need user review.
The next calculator work is acceptance and defects found in those workflows,
not an automatic new feature tranche. The user has not removed the repository's
pre-final compatibility rule.
