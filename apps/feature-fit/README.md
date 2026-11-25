# Feature Fit

Native PicoOS point-fitting app, opening with a new **2D** feature. The library
also creates **3D** features; each saved feature retains its own mode, units,
name, coordinates and Auto/manual type selection. No OS update is required.

## Working with points

- Type a name, choose mm/in and Auto or a specific type. Units label the input;
  changing the unit selector does not convert existing coordinates.
- F3 adds a point. Type directly in X, press Enter to commit, then Right to Y
  (and Z in 3D). Enter moves down in the same column; Tab moves between controls.
  Alt+Tab reverses focus. The grid scrolls horizontally for Z and vertically for
  additional points. Physical Backspace edits only; Escape cancels a cell edit.
- F4 removes the selected point. F2 saves. F1 computes fits from committed cells.
  Commit or cancel an active cell before invoking these actions.
- F5 opens the saved-feature library: Enter opens, F3/F4 page, F1 creates 2D,
  F2 creates 3D. An unsaved feature requires repeating the same replacement
  action to discard it. Escape returns to the current feature.
- F6 opens the guide. Escape returns; F10 is the OS global exit. Save first.

## CSV import

F7 or the visible **CSV** button opens the OS file picker. **Shared** accesses
the SD card's `/shared` folder; saved SMB profiles access network shares.
Choose a CSV, then confirm the column form with F1. Two columns preset X/Y and
2D; three preset X/Y/Z and 3D. Wider files offer every column in the X/Y/Z
selectors, identified by column number and first-row text. Choose **None (2D)**
for Z to import a planar subset. Unselected columns may contain names or other
text. Coordinate columns must be distinct.

Version 0.1.1 reuses the private CSV staging directory on subsequent imports,
checking that an existing path is a directory. Storage failures retain an error
code and leave existing points/files intact. The page title uses the standard
larger orange text, with separate space for the CSV button.

The form also lets you correct the detected header flag: an entirely nonnumeric
first row is presumed to be headers. Column mapping is available even for two-
and three-column files. CSV accepts UTF-8/BOM, CRLF/LF, blank lines, quoted fields,
embedded commas/newlines and doubled quotes, decimal dots and scientific notation.
Every data row must have the same column count; missing, nonfinite, out-of-range
or malformed coordinates produce a row error instead of silently skipping data.
Limits: 256 points, 32 columns, 127 bytes per field, 256 KiB input.

Import creates a **new unsaved feature**, named from the filename, using the
current mm/in label and automatic feature guessing. Save it with F2. Unsaved
work requires a repeated import action before replacement. Cancel/error retains
the current feature, and source files on SD/network are never modified. Only
the app's temporary downloaded copy is removed after parsing/cancellation.

## Features and results

| Mode | Feature | Size and reference |
| --- | --- | --- |
| 2D | Line | Sampled projected span and its midpoint |
| 2D | Circle | Diameter and center XY |
| 2D | Round slot | Overall length/width, semicircular ends, center XY, angle |
| 2D | Flat slot | Rectangle with square ends; length/width, center XY, angle |
| 2D | Ellipse | Major/minor full-axis lengths, center XY, angle |
| 3D | Line | Axis direction, sampled projected span and midpoint XYZ |
| 3D | Plane | Normal and sample centroid projected onto the plane |
| 3D | Sphere | Diameter and center XYZ |
| 3D | Cylinder | Diameter, axis direction, sampled axial span and its midpoint XYZ |

An infinite plane or line has no unique geometric center. Cylinder length and
center along its axis refer to the sampled extent, not an inferred end face.
Drawings are equal-scale XY or rotatable orthographic 3D views, with measured
points in amber, the fit in blue and the reference point in white. F3 rotates
and F4 tilts the 3D view. Plane grids and cylinder end rings are illustrations
of the sampled area, not additional fitted boundaries.

All three methods appear together, **Least squares first and selected**. Up/Down
selects a method and updates its drawing and complete results:

1. Geometric least squares: minimizes squared perpendicular distances. Damped
   Gauss-Newton, with algebraic circle/sphere and PCA/bounds initializations.
2. Least absolute: minimizes summed absolute perpendicular distances.
3. Minimax (local): minimizes the largest absolute perpendicular distance.

The two nonsmooth alternatives use bounded Nelder-Mead initialized from LS.
Nonlinear fitting is local and reports convergence or iteration limit. Neither
alternative is advertised as a certified minimum-zone, maximum-inscribed or
minimum-circumscribed solution. No probe-radius or datum compensation is applied.

RMS, maximum absolute residual and **sampled form** are shown. Form is the range
of signed residuals (max minus min); for a 3D line it is twice the maximum radial
distance. This is form relative to the selected fitted feature, not a formal
GD&T verdict or a claim about unsampled portions. Results use nine significant
display digits; scale-level floating-point residue is displayed as zero without
altering input or computed data.

Auto compares normalized LS residuals with a parameter-count penalty and labels
close choices ambiguous. Override it when the engineering intent is known.
Sparse, partial, clustered or noisy samples can suggest another plausible shape.
Coincident/collinear and deficient 3D spread are rejected where the requested
feature is not determined. Sample around the boundary; cylinders require
multiple axial levels. Three points minimum for circle/plane, four for sphere,
six for ellipse/slots/cylinder, two for line. Those counts alone do not prove
adequate coverage.

## Storage and resource bounds

The SD-backed library pages eight entries and keeps only the current feature
in RAM. There is no small fixed collection cap: IDs are 32-bit and available
SD capacity is the practical limit. Each feature supports **256 points** on
the standard Pico 2 W. Coordinates accept decimal/scientific notation up to
absolute value 1e9; one unit applies to all coordinates in that feature.
Names are up to31 printable ASCII characters. No deletion of saved features is
provided in this initial release; existing features can be edited and saved.

Private `fXXXXXXXX.fit` records use schema1 PSET length/CRC protection around an
explicit little-endian payload: mode/unit/type flags, count, name, IEEE754 XYZ
coordinates. `library.idx` holds the committed highest ID. New feature data is
recoverably replaced first, then the small index; startup adopts an orphaned
next record after an interrupted creation instead of overwriting it. Corrupt
or incompatible files fail visibly and remain preserved. Save errors retain
the current in-memory feature. This uses the existing OS recoverable replace
service; no app filesystem or resident fitting service is introduced.

## Numerical references and verification

The implementation uses geometric distance objectives described in
[NIST's least-squares fitting reference](https://www.nist.gov/publications/least-squares-fitting-algorithms-nist-algorithm-testing-system).
This is a new implementation, not NIST-certified fitting software. Its local
minimax estimate is deliberately distinguished from the constrained reference
algorithms described in
[NIST's Chebyshev/envelope fitting work](https://www.nist.gov/publications/reference-algorithms-chebyshev-and-one-sided-data-fitting-coordinate-metrology).

`calc_feature_fit_tests` checks analytic geometry, rotated/translated shapes,
automatic type selection, all three objectives, noisy/outlier data, degenerate
rejection, cancellation, CSV grammar/mapping/bounds and document decoding. `calc_feature_fit_ui_tests`
executes the actual app with grid editing, save/reopen, a41-feature library,
paging, fit-method changes, cancellation, orphan recovery and CRC rejection.
It also exercises the actual import UI, automatic XY and reordered XYZ mapping,
private-file cleanup and saving/reloading the resulting coordinates.
It renders pixel screenshots and checks full clears occur only on page changes.
Standard Arm package validation and stack/resource gates are separate from
physical keyboard/display/performance acceptance on the Calc.
