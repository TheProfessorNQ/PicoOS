# Calculator project tracker

Last updated: 2026-11-24

This is the Calculator-specific backlog. Read the repository's
[main tracker](../../PROJECT_TRACKER.md) and agent instructions first; shared
OS/controls work and hardware acceptance remain tracked there. This file does
not replace the [app documentation](README.md).

## Current UI follow-ups

- [x] Calculator0.9.1 adds RAND() in [0,1) and inclusive RANDINT(min,max), using
  resident entropy with explicit failure and unbiased integer rejection sampling.
  Math/Prob additions preserve prior shortcuts; alphabetical catalog includes both.
  Focused engine and actual-app UI tests pass: extrema, arity/types/ranges,
  negative/equal/wide bounds, rejection, source failure, menu insertion and storage.
- [x] Standard native package279480B validates; stack5152+6368+8192 <=24576.
- [x] Package0.9.1 deployed2026-11-24 after user confirmed launcher. USB upload
  and SHA256 verification pass; launcher screenshot shows0.9.1. Previous
  package backed up. Evidence: build/calculator-random-install-20261124.log.
- [ ] Physical random-function acceptance remains unreported.

- [x] Graph Calculations Zero on Y1 X^2-4, lower0/upper4 -> X2, clean
  focus/edit/result repaint physically passed (2026-11-18, 1AF800AA/DFE59267).
- [x] Graph calculation invalid-bracket recovery:3..4 gives No result/RANGE
  ERROR, corrected0..4 gives X2 without stale text (physical, 2026-11-18).
- [x] Graph Derivative X3 ->6 and Integral0..3 ->-3, changing input fields
  and clean repaint physically passed (2026-11-18).
- [x] Graph result publication: To Ans saves integral -3 and main-screen
  ANS*2 returns approximately-6 (physical, 2026-11-18).
- [x] ABI0.21 Calculator on storage-test firmware18BCAD3C: 2+3*4 returns14;
  Mode & Display Space toggle/restore and Tab/Alt+Tab work with steady checkbox
  label and surrounding controls (user physical confirmation, 2026-11-18).
- [x] Y= Functions Tab/Alt+Tab focus-only redraw physically passed (2026-11-18).
  Existing Y1 is `X^2-4`; kept unchanged for plot tests.
- [x] Plot pan/zoom redraw physically passed: Right/Left and F3/F4 zoom pair,
  correct curve and steady title/buttons, no stale curves/full-screen flash.
- [x] Trace X0 -> Y1 -4, X2 -> Y1 0 and Right/Left crosshair movement passed
  visually (2026-11-18), but user reported coordinate-strip flicker.
- [x] Physically recheck Trace coordinate repaint fix: unchanged X/Y labels and
  X input frame now remain steady; Form-owned labels update changed values and
  clear shortened text. Automated UI pixel/write checks pass; new native package
  is 277672 bytes, SHA256 CE354877C64546B9D417AB41727F9480A8DECA950960CBE9BAD696573C63B346.
- [x] Recheck Trace anchored arrow steps and eight-significant-digit display.
  User observed near-zero rounding residue after several steps out and back.
  Preserve real small inputs: no blanket near-zero cutoff. Tests now include
  seven steps out/back from zero and from typed 1E-20.
  User confirmed seven Right/seven Left returns plain0/Y1=-4, shorter intermediate
  coordinates and steady labels on E22ABA46 / firmware83822168 (2026-11-18).
- [ ] Remaining window/trace checks. User confirmed Y1 was unchecked,
  independently restored -10/+10 window and enabled Y1; X^2-4 is now visible.
  Saved scatter configuration explained the missing curve. Prior bounds were
  not reported. Preserve that chosen view and existing scatter/list data.
  Preserve user data; source proof is `../../proofs/CONTROLS_HARDWARE_2026-11-18.md`.
- [x] Invalid Window bounds rejected on Apply (2026-11-18). Initial report was
  expectation of validation while typing; user confirms Apply reports error.
  Actual current bounds were -5/+5. Correction/return and Table checks pending.
- [x] Table first rows0/-4,1/-3,2/0 and clean Up/Down movement physically
  confirmed (2026-11-18). User reached Table after correction instructions.
- [x] Table Start minus/plus physically passed: -10/96,-9/77,-8/60 then
  restored0/-4,1/-3,2/0, with steady headings/surroundings (2026-11-18).
- [x] Table scrolling and column navigation acceptance.
  Up stops at configured Table start; F4/F5 shift the start by ten steps.
  User confirms column headings/values stay aligned, but horizontal scrolling
  is slow/flickery compared with vertical (2026-11-18). Shared DataGrid fix
  installed: replace cells in place instead of clearing the entire grid first.
  Host tests5/5 and native checks pass. Calculator1AF800AA / storageDFE59267;
  Physical right-through-Y6/left-back-X twice and brief vertical retest PASS:
  reduced blanking, steady frame, aligned cells/headings, clean right edge.
- [x] List editor active-cell outline uses the Controls Demo/shared focus blue
  (`default_style.focus`, RGB16/108/255), replacing the darker menu-selection
  color. The normal inline editor uses the same blue; rejection keeps its
  existing warning color. Host Calculator workflows and native build/stack
  audits pass (2026-11-17).
- [x] Brighter outline physically confirmed on 2026-11-18: visible blue matches
  Controls Demo; cell movement and later-column scrolling preserve alignment
  without changing existing list values (1AF800AA/DFE59267).

## Regression functions

User requested these notes on 2026-11-17 after reviewing the available regression
features. This records future app work; no new functions are implemented by this
planning update.

### Existing implementation

- [x] Linear regression: `y = aX + b` from paired named lists.
- [x] F3 → Regression / scatter plot → LinReg displays slope, intercept,
  correlation r, r² and number of pairs.
- [x] Scatter plots the selected data; Fit → Y1 stores and graphs the fitted
  line with the data.
- [x] Expression form `LINREG(x,y)` returns `[slope, intercept, r-squared]`;
  for example, `LINREG(L1,L2)`.
- [ ] Complete the physical Calculator statistics/regression workflow on the
  PicoCalc. Existing implementation/host coverage is not hardware acceptance.

### Planned additions

- [ ] Quadratic regression.
- [ ] Higher-order polynomial regression, with a documented bounded degree.
- [ ] Exponential regression.
- [ ] Logarithmic regression.
- [ ] Power regression.

For each addition, define the fitted equation and coefficient order clearly;
provide expression and statistics-screen access, appropriate fit-quality
information, and the existing Scatter / Fit → Y1 workflow where applicable.
Document whether fitting minimizes errors in the original or transformed data
and what the reported goodness-of-fit value means. Reject invalid domains,
insufficient/mismatched data and singular/ill-conditioned fits explicitly.
Use independent numerical reference cases and test the actual app workflow.
Follow shared focus/input and partial-redraw rules rather than introducing
per-app rendering bookkeeping. API names and numerical methods are not yet
selected; this list is not an implementation claim or a frozen contract.

## Session log

### 2026-11-23 — Random functions

Implemented RAND() and RANDINT(min,max), app0.9.1. Runtime-only callback uses
resident SecureRandom; no OS, ABI, settings format or dependency change. RAND
uses53 random bits divided by2^53. RANDINT validates scalar integral ordered
safe-integer bounds and rejects the incomplete uint64 residue block. A bounded
retry limit prevents a failed source from hanging evaluation. Single-value
ranges need no entropy. Runtime pointers are omitted from serialization.
Engine tests cover extrema, invalid arities/types/bounds, inclusive endpoints,
negative/wide/singleton ranges, deterministic residue balance/rejection and
source failure. Actual-app tests cover Math K/L insertion, resident-service
binding and saved evaluated answer. Both focused suites pass. Standard package
and stack audits pass; SHA256
1D71CCFBF48E5C8263E9C63FEF59F14B1A8C4BB60F8AF696AEB2A1B7AC28F201.
No device transfer performed because COM11 was absent. Human acceptance pending.

### 2026-11-17 — Regression backlog recorded

- Created a dedicated app tracker because none existed in the current tree.
- Separated implemented linear regression from the five planned fit families
  above and kept physical acceptance explicitly open.
- Documentation only; no app/OS code, build, or device changes.

### 2026-11-17 — Brighter list-editor selection

- User found the active cell difficult to distinguish and requested the blue
  used by Controls Demo. Applied the shared focus color to the list DataGrid.
- Rebuilt Windows Calculator and native calculator.capp; existing Calculator
  UI workflows and app stack audits pass. Logs: build/calculator-list-focus-*.log.
- Matched restricted combined bundle rebuilt/verified: UF2 E93FA817BF919CB694B542DB0FACF9C0186E49E4054F70838640931C3BD16729;
  Calculator A982060A32A8F21CA8A01BBE81BFCAFA5BF8F9693DCE4C0E12A76DF827ED457E
  (275112 bytes). See outputs/PicoOS Feature Test - combined.zip.
  No device access/deployment. Physical appearance remains pending.

### 2026-11-18 — Physical arithmetic/options fine-damage acceptance

- Uploaded/hash-verified ABI0.21 Calculator c48921d5 after preserving previous
  package; storage firmware18BCAD3C installed/verified. Native stack/package
  checks and targeted Calculator UI host test pass.
- User confirms2+3*4 ->14, F6 Mode & Display checkbox Space toggle/restore,
  Tab/Alt+Tab and stable labels/surroundings. Plotting/regression and brighter
  list outline physical acceptance are still separate pending checks.

### 2026-11-18 — Y= focus check passed; plot check pending

- User confirms Y= Functions Tab/Alt+Tab without page flash. Existing X^2-4
  retained. Plot/pan/zoom check requested next; no formula/source changes.

### 2026-11-18 — Plot check paused for saved scatter configuration

- User sees saved scatter from last night. Source confirms Scatter disables
  function enables and fits/saves window, without deleting formulas. Awaiting
  actual Y1 checkbox and window bounds; do not infer a rendering bug or graph
  acceptance yet. No data/formula modifications requested.

### 2026-11-18 — Y1 enable/window confirmed

- User independently enabled previously unchecked Y1 and restored -10/+10 window;
  parabola now visible. Saved configuration explained the observation. Pan/zoom
  acceptance remains pending; no app fix needed for this finding.

### 2026-11-18 — Plot pan/zoom hardware PASS

- User confirms Right/Left pan and F3/F4 zoom pair move/resize curve correctly
  while title/buttons remain steady; no stale curves/full-screen flash.
- Trace numerical/crosshair check requested next. Same c48921d5 package and
  storage18BCAD3C firmware; no implementation changes.

### 2026-11-18 — Trace rounding and coordinate precision

User accepted numbers-only repaint on CE354877 / storage3C03D62F, but observed
near-zero X residue after multiple arrow steps out/back. Decision: use eight
significant display digits for Trace X/Y only, keeping binary64 evaluation and
other Calculator formatting unchanged. Replace repeated floating additions with
anchor + integer step-count * step-size. Enter/reenter/changed step-size reanchors;
a bounded billion-step rebase prevents counter overflow. No blanket near-zero
threshold: legitimate tiny typed coordinates remain valid. Tests compare exact
screens after seven steps out/back from0 and1E-20, plus unchanged-label/frame
write checks. UI tests2/2 pass against rebuilt binaries; native stack checks and
all23 package validations pass. Logs: trace-rounding-build.log and
trace-rounding-storage-build.log in build/.

User exited and authorized update. Prior CE354877 package preserved at
build/hardware-backups/2026-11-18-controls/calculator-before-trace-rounding.capp.
New Calculator277928 bytes (256-byte increase), SHA256
E22ABA46E8B9DAEEE4E61C051C5BC0986CC1EF7989A2718D9AA684778E157ECC,
uploaded and verified by PFT1. Matching storage UF2 SHA256
83822168C5AFED7C65B6DEFD058705E27A2A87AE752518BB0B983BBA2E6F2B86
flashed/verified on D386A372154FB6FE. Resident BIN1069712/libc52432 unchanged,
all stack/flash gates pass. COM11 boot: display/keyboard/radio/SD ready,
settings134, boot_fault0, safe_mode=no. Existing formulas/list/scatter data kept.
Controls Test outputs refreshed; ZIP SHA256
A88D00929D03D47EAE91D1CAA407C05785F027BD1C7139FB9A691C600C0687B4,
22 manifest entries verified. No Plus/STM32 changes.

Physical step/precision acceptance PENDING: requested X0/Enter, seven Right then
seven Left returns plain0/Y1=-4, shorter intermediate coordinates, steady labels.
Leave Trace open. Passive capture build/trace-rounding-acceptance.log session79483,
600s; stop before maintenance. Earlier capture confirms status0/app0 Calculator
return and settings134; recorded separately from pending new behavior.
