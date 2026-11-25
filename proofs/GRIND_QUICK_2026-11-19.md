# Grinding Tracker Quick Points — 2026-11-19

## Accepted behavior

User requested theoretical corners with average actual projection factors, plus
separate quick inset points. Confirmed corner inset means four points inset from
both adjacent edges, and edge inset means four inward edge midpoints. User
explicitly chose ACTUAL Quick Points and existing point editing for values/names.

- F6 Corner creates theoretical points at exact corners. Manual F2 theory and
  generated corners share an arithmetic mean of all actual projection factors,
  rounded to the stored millionth; theory is excluded. With no actuals, 1 is the
  explicit editable default. This is initialization, not an automatic override
  of later per-point edits. Actuals with blank profiles still have defined factors.
- Theoretical profiles remain evaluated from the best-fit actual-profile plane;
  at least three non-collinear actual profiles are required. Existing saved
  actual corners are preserved, never silently reclassified.
- F7 Quick opens a retained form with corner/edge layout, immediate inset typing,
  Create/Cancel, units/suffix handling, validation feedback. It creates actual
  points with unique names, blank profile/dial and projection1. F3 Point can
  name/measure/change factors as usual. Tab/Alt+Tab and ComboBox cancellation
  use shared controls; the existing F6 action remains separate.
- Same-type duplicate locations skipped without overwriting measurements.
  Insufficient capacity adds nothing; save failure rolls back new points.
  Rectangle/square only because polygon outlines have no physical scale.
  Zero inset allowed. Positive inset must be below half both dimensions and
  remain distinct after normalized 0.1% coordinate rounding; too-small/center-
  collapsed values are rejected. No new schema, ABI, dependency or memory limit.

## Verification

Both affected host suites pass. Model tests cover exact theoretical type,
average/default/rounding/exclusion, fitted profiles, non-square corner/edge inset
coordinates, repeated generation, preservation, bounds/overflow/resolution,
capacity atomicity, polygons and serialized roundtrip. Actual-app pixel/input
suite checks Quick form idle no-paint, dropdown restoration, error display,
cancel preservation, unit suffix, layout selection, generated actual name/profile/
factor editing and manual theory default persistence. No unrelated broad rerun.

Standard native package and all app-stack gates pass. Version0.6.0 package151036B,
XIP71168B, SRAM code71116B, app RAM86488B (static36312, heap1024, stack49152),
2 pin units. Entry10392+largest helper11528+8192 allowance <=49152. No Plus work.
Package SHA256 E5D04DC1B9DF53EF68335519ABC5CADD2BC153889F2530BDCF31C442486E3C94.

Matching restricted storage firmware gates pass:
- Remote14E4C7BD7B5A8FB6DFE75C9168BAFA8F8EAF8C331173EF48DCC84F4620E78E10,
  BIN1076832/libc49392.
- Nonremote6E8F2B36F02A768418695DD8200B5D670434B5ED1B9D5A2919A9E7D78F9D1B43,
  BIN1073744/libc50984.
Only exact package admission changed; ordinary production image not rebuilt.

Device: standard Pico2W, stock keyboard, COM11, both USB/batteries out. User
confirmed app closed; actual initial screenshot showed launcher. Backed up app
and saved blocks before mutation. SD upload/readback verified. Full4MiB before/
after flash images preserve all bytes from0x120000 onward including Calculator
Slot2. Startup devices ready, no fault/safe mode. No peripheral/print activation.

Actual remote checks on disposable QUICK TEST rectangle4x2in:
- F7 corner inset0.25 creates four actuals, insets rendered correctly.
- Edited first actual to CHECK TL, profile0.001 and factor0.5.
- F6 adds theoretical corners, projection0.875 = mean(0.5,1,1,1).
- Entered two more non-collinear actual profiles0.001; theoretical Top Left
  then displays +0.00100. Manual theory placement shows same profile and0.875;
  cancelled that draft, preserving saved points.
- F7 edge inset0.25 adds the four actual edge-midpoints; map shows existing
  corner insets and blue theoretical exact corners together. Buttons aligned.
- Deleted only QUICK TEST, F10 exit status0/app0, left launcher visible.
- Original 347-byte BLOCK1 record section (bytes24 onward), count and unit are
  byte-identical before/after. Only document next-id and CRC advance after the
  disposable create/delete. App-private data boundary unchanged.

Before saved-data SHA B275D1CC726B83E4EE0D2EA3A03B1BEEA33D95884BF4F8C650EB0D693CB07D95;
after43AEFC136DE58A32299CA25D6AF4BECBDC0EC6CE9AFBE82CD928BF2EB5E2FDD9.
Evidence/backups/logs/screenshots: build/grind-quick. Settled LCD captures do not
measure physical flicker. Human redraw/feel acceptance remains separate.
Portable /MT Grind module and native catalog replaced; all51 archive entries
verified, live emulator data untouched. Emulator ZIP:
E56FC2ABE6DF40FF115BB51FC1CD2456339E2309259F4DB560F20B7B5FD2CF41.
Universal Remote and accepted Slider appearance unchanged. No serial owner.

Published Controls/storage archive aliases verified38 entries/17 packages:
4F567D89C154926B9D7EC7E934B581EC6F2AE346AB2639010C2F4D0071A2055E.
Remote UF2/helper folder and nonremote Controls UF2 refreshed to matching hashes.
Full flash preserved-region SHA256:
F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
The final launcher shows Grind Tracker0.6.0, selected in the grind search.

Human acceptance follow-up, 2026-11-19: user confirms Quick Points inset typing,
Alt+Tab, layout changes, readability/responsiveness and cancel behaved correctly
without whole-screen flicker. User also explored beyond the prescribed steps and
reported that the app feels strong. This closes the named Quick Points physical
UI check; do not infer exhaustive coverage of every Grind workflow from the
unspecified additional exploration.
