# Feature Fit — 2026-11-24

## CSV staging follow-up, v0.1.1

User reported CSV/F7 only redraws. Device screenshot
build/feature-fit-csv-before.png shows Cannot prepare CSV storage. Firmware
f_mkdir correctly returns ALREADY_EXISTS; the app incorrectly treated an existing
staging folder as fatal. App now stats that path, accepts a directory and rejects
a file collision or actual storage failure with a numeric result. Original
points/files are preserved. No Wi-Fi/OS/controller change for this app correction.

Actual-app UI regression with persistent-directory semantics failed before and
passes after. Repeated F7 and focused CSV-button activation both import/save;
file collisions/I/O failures never open picker or remove files. Existing mapping,
cancel, saved-library, rendering and fit UI cases pass. Standard Arm build/package
passes, stack entry26120 + helper11104 +8192 allowance <=57344. Host image
build/feature-fit-title-orange.png visually reviewed: scale2 orange title and
CSV button have separate bounds; wider results/guide title area remains available.

Package181624 bytes,494 relocations, version0.1.1:
SHA256 92546248FC9424A77A93E2905F5339CDF8316F7BE2B7BE5C8176406F0341F913.
Device CSV recheck pending; automated tests do not establish physical import.

## Scope and implementation

New native app, UUID `2b7e0ca4-6318-4b9c-a46b-9389dc72ee21`, v0.1.0,
ABI0.28. Standard Pico 2 W only; no Plus work, OS/controller flash or ABI change.
Default 2D; 3D creation in saved-feature library. 2D line/circle/round slot/
flat slot/ellipse; 3D line/plane/sphere/cylinder. Auto guess with manual override.
Geometric least squares first/default, least absolute and local minimax, all
listed together. Dimensions, center/reference XYZ, orientation/axis, RMS/max
and sampled form, plotted points and fit; rotatable orthographic 3D.

SD-backed library with32-bit IDs and8-entry pages; 256 points per feature.
Explicit little-endian PSET/CRC records, feature-first/index-second creation,
orphan recovery. No fixed small feature collection cap; SD capacity is practical
limit. No saved-feature deletion in this version. See app README for method and
reference-point definitions; no claim of certified global min-zone, envelope,
GD&T evaluation, probe compensation or unsampled surface form.

CSV addition requested before upload: F7/button uses existing OS import picker
for SD Shared and saved SMB shares. Automatic XY/XYZ presets; X/Y/optional Z
mapping for all files, including wider columns. Header checkbox, column-number/
first-row labels, quoted CSV/BOM/CRLF/LF/scientific values. Strict row shape,
finite coordinates and bounds; 32 columns,127-byte fields,256KiB CSV,256 points.
Parsing streams from a private temporary copy. A staged document is published
only after full validation; failure/cancel preserves current feature, saved
records and external source. New import remains unsaved until F2.

## Automated and desktop evidence

- `calc_feature_fit_tests` PASS: nine analytic feature families, translations/
  rotations, auto choice, three objectives, noisy form, outlier L1/max residual
  improvements, degenerate input, cooperative cancellation, codec and numeric
  parser. CSV XY/XYZ detection, headers/BOM, quoted comma/newline/escaped quote,
  arbitrary remapping, 2D from wide file, duplicate mapping, invalid/missing/
  nonfinite/over-range coordinates, malformed CSV and capacity boundaries.
- `calc_feature_fit_ui_tests` PASS: actual app grid edit/save/reopen,41-feature
  pagination, slot/cylinder methods and renders, fit cancel, interrupted-index
  recovery, CRC corruption. Actual import service adapter tests confirm XY and
  reordered XYZ reach saved records, and parse failure/mapping cancel retain
  the active feature and remove the private CSV copy.
- Last combined run: both tests PASS1.50seconds. Added cancellation/preservation
  cases then UI suite alone PASS0.41seconds; no implementation change after it.
- Windows home-screen emulator review: launched Feature Fit from icon, entered
  F7 OS picker, chose Network Share/circle.csv (isolated simulated share),
  observed detected X/Y, Z None, header checked; F1 imported4points and F1 fit
  circle with diameter10, center0/0, zero residuals. Changed method, returned
  to points, F2 saved, F10 returned to launcher. This is desktop evidence, not
  actual SMB network or physical Calc fit acceptance.
- Harness renders under `build/host-debug/feature-fit-screens`; logs in
  `build/feature-fit-final-host.log`, `build/feature-fit-final-ui.log`,
  `build/feature-fit-final-arm.log`, `build/feature-fit-stack.log`.

## Standard Arm package and installation

Package181112bytes; XIP175872; static35992 + heap1024 + stack57344 =94360bytes.
496 relocations,3 pin units. Package validation/budget and stack gate PASS.
Inspected nested stack path: main26120 + import11096 + parser4304 +8192 OS
allowance =49712, below57344. No recursive fitting, no whole CSV RAM buffer.

SHA256: `84B4A746FDA6C708CAB922AFBBF2165D10094AF0951BDF1C1F0D3FC19C0504C3`.
Uploaded `/apps/feature-fit.capp` over COM11; PFT COMMIT verified181112bytes
and matching digest. Original root listing had no Feature Fit package. Personal
package list updated for future coordinated root installs. User authorized
launcher idle, batteries out, both USB connected. No firmware/controller flash.
Deliverable and examples: `outputs/Feature Fit - 2026-11-24/`.

## Remaining acceptance

One grouped user check: F7 Shared/feature-fit-examples/circle.csv, accept mapping,
Fit (diameter10, center0/0), Save and reopen; then sphere-columns.csv mapping
X=column3,Y=column4,Z=column2 (3D), header checked, Fit (diameter10, center2/2/3).
Check usable latency, navigation, plotting, cancellation and no whole-screen
flicker for ordinary control edits. Existing SD/SMB picker acceptance is reused;
new app end-to-end physical import/fit remains pending. No repeated broad OS,
storage, network, controller or pin/defrag suite requested.

0.1.1 USB upload/commit verified, independent STAT confirms181624B/SHA92546248. User closed app before replacement; no firmware reboot. Release: outputs/Feature Fit - 0.1.1 - 2026-11-24. Physical picker check remains pending.
