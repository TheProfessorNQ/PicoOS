# Controls fine-damage hardware acceptance — 2026-11-18

## Scope and setup

Standard Pico 2 W in the user's PicoCalc, factory STM32 keyboard firmware,
COM11 / chip D386A372154FB6FE. After battery-only and mainboard-power transition
checks, user explicitly confirmed batteries removed with power off, mainboard
USB-C connected first, Pico USB afterward, and launcher idle. No J703 accessory
has been connected during this session.

This follow-up checks the already implemented shared Form/control repainting:
checkbox marker versus label, text edits/caret, list/grid scrolling and stable
unaffected content. No new implementation or physical acceptance is implied
merely by preparing the kit. TextArea will need a suitable authorized app; the
current Controls Demo covers TextBox, CheckBox, ListBox, ComboBox, ProgressBar,
Image and DataGrid. Calculator is also included for its pending display/forms.

## Preservation and verification

The existing generated storage kit was archived before regeneration at
`build/hardware-backups/2026-11-18-psram/pre-refresh-storage-kit.zip`.
The installed old packages were downloaded through PFT1 and hash verified in
`build/hardware-backups/2026-11-18-controls/` before replacement:

| App | Bytes | SHA256 |
|---|---:|---|
| controls | 108086 | ddbb87b610fb25c2c1fcfe38ca3515008b77defddae60d8a8a0b91ca78e26c0a |
| resource-check | 3365 | 88f9fc9e1b1a8d085e1bbcc8baa451753d636753bd150bf2cf6f6e446b07bf13 |
| files | 2708 | 7da00df2de7786cc028577de16e711ab76a8e389b8b32a372093a69418e461d0 |
| calculator | 270504 | f52f65bbe1e6d23321cca2f003352936b49822a9576d6fe560068dab7ae330e3 |

Current native build validates all 23 packages and app stack/budget checks:
`build/controls-acceptance-apps.log`. Existing shared UI, Calculator UI, saved
catalog and settings tests pass 4/4 (0.34s): `build/controls-acceptance-host.log`.
Build is sequential/BelowNormal to limit disruption to the user's CMM computer.
No Plus target, dependency change, app ABI change or source modification.

Storage feature firmware is building (`build/controls-acceptance-kit.log`). It
enables exact storage-test packages and pin operations only; printer/SMB/
Bluetooth/accessory activation remains locked. The isolated PSRAM output kit
76BA2C99/B1A060A7 and historical demo/restore/full flash backup are preserved.

## Pending physical checks

- Checkbox value/focus change paints the small box and any actual status change,
  leaving its label, image and surrounding page steady; Space/Enter toggle.
- Direct TextBox input, caret/Home/End/Delete/Backspace and Alt+Tab work without
  broad repaint or unintended navigation.
- List selection/scroll in both directions, progress/status changes and popup
  cancellation/commit leave no stale pixels or whole-page flash.
- DataGrid cell edit/commit/cancel and vertical/horizontal scrolling preserve
  correct contents/highlight; vertical scrolling keeps headers/frame steady.
- F10 cleanup, reopen, packaged resources and heap/stack margins.

No physical result recorded yet. Do not ask user to launch until the matching
firmware has been flashed, verified and reports a clean startup.

Replacement upload complete: PFT1 verified each remote package against its local
source before firmware installation:

| App | Bytes | SHA256 |
|---|---:|---|
| controls | 121134 | 23534f8148e3d2e2d99b890ef52a44dd2d85b5f62e00f75e62ed9d94101d395c |
| resource-check | 3365 | 5324f564d4ce68291aab293c5e65ca82fe221d6b825e136bcb2bc6b8b3c3783a |
| files | 2708 | 04762a1d0f3a05bc04063344c9f72353808713975d69b0ab062fe3b08a0e7f86 |
| calculator | 275112 | c48921d55f10d73810a944a258961be6755c22f71b80e2113c548384e8ed1886 |

Display + Input and Loader Check were already the matching ABI0.21 versions
from the PSRAM kit and are not overwritten. Memory Check stays on the card but
is not in the storage image's launch allowlist. Older unrelated ABI0.20 apps
remain INVALID until deliberately rebuilt/deployed; no private data is removed.

Storage feature build PASS: BIN 1,069,712 bytes / engineering limit 1,114,112,
libc headroom 52,432, shell frame 1248/2048, catalog scan3216/4096 and page loader
184/256. SRAM flash-lockout safety audit passes. UF2 SHA256:
18BCAD3C15E3D98371750A64D717B4A5BF0CDEC4B454A29F92AD4E5728D14BC5.
Previous storage kit archive SHA256:
C5A22CD4FF3B548F8EC9FAEC52598F2BBDC42307D8B1280482631DEBBCD2C7C7.
All builds stopped before flashing. PFT1 confirmed the current Controls Demo
remote hash again immediately before requesting BOOTSEL. Flash load underway;
wait for verify success before reboot or claiming deployment.

Deployment complete: picotool loaded and verified 18BCAD3C successfully
(build/controls-acceptance-flash.log), then rebooted without another write.
Fresh startup build/controls-acceptance-startup.log reports
feature-storage-validation-only, storage=1/printing=0/file_exchange=0, display/
keyboard/radio/SD ready, settings sequence130, boot_fault=0, safe_mode=no.
Batteries out, both USB cables connected. No PSRAM/accessory activation.

Published separate controls-test outputs (storage validation, not unrestricted
app firmware): UF2 hash18BCAD3C above; ZIP SHA256
95251F5D6A54A101F669E9E1AF38A85A68801CC7236A020F171B8CC392F02A46.
All22 archived manifest entries verified. Existing historical outputs preserved.
First user check pending: Sound Space toggles, stable label/image/background,
status-only update, then Alt+Tab back to Profile name. Leave Controls Demo open.

## Physical results

Checkbox fine-damage and reverse-focus PASS: user reports the full requested
sequence correct. Tab focuses Sound; Space twice changes only its small box and
status message, with Sound label/image/surrounding page steady. Alt then Tab
returns focus to Profile name. USB records Controls Demo SRAM launch with one
bound package resource; it remains running. No device command, reset or file
mutation during visual testing. Next is TextBox abcdef -> abcXdef -> abcXef ->
abcef plus caret-only movement and stable nearby controls.

TextBox fine-damage PASS: user confirms clearing via End/held Backspace,
abcdef -> abcXdef insertion -> abcXef forward Delete -> abcef Backspace, and
Left/Right caret movement without whole-box flash or disturbed nearby controls.
App remains open. Next: ListBox slow selection then scrolling to Final and back
to Draft, with correct progress/status and stable surroundings. This visual
result does not separately measure SPI traffic or timing.

ListBox/progress/status fine-damage PASS: user confirms slow selection and held
Down to Final / held Up to Draft, correct highlight/status/progress, stable
surrounding controls, no stale rows or whole-screen flash. This establishes
visual correctness in both scroll directions, not instrumented physical repaint
order/timing. Next: ComboBox mm cancellation, commit to in, reopen/cancel and
restoration of covered content. Controls Demo remains open.

ComboBox restoration PASS: user confirms mm -> provisional in -> Escape retains
mm; reopening and committing Down retains in; reopening/cancelling again restores
covered content with correct highlight, no stale text/borders or whole-screen
flicker. Controls Demo remains open. Next: DataGrid Actual42 commit/99 cancel,
then scroll to bottom/top while checking stable headings/frame and correct cells.

DataGrid cell editing/vertical scrolling PASS: user confirms Actual42 commit,
return to the cell, draft99/Escape restores42; held Down to the last rows and Up
to the top preserve correct rows and stable headings/frame, with cell-local
editing/selection and no leftover text. No instrumented physical scan-order or
latency claim. Next: Notes horizontal scroll/edit and alignment, return to the
main page/image, F10 exit/reopen/F10. Passive capture started before the prompt:
build/controls-acceptance-exit-reopen.log, bounded180s. No device mutation.

DataGrid horizontal scroll/page return and app exit/reopen PASS visually. User
confirmed Notes abc commit, left/right column heading/cell/highlight alignment,
no stale text, return to main controls with intact image, F10 exit, reopening
Controls Demo and a second F10 exit. The 180-second exit capture completed empty
before the user performed these actions; do not claim independently logged
returns or resource margins from it. New 600-second passive capture starts for
Calculator acceptance: build/controls-calculator-acceptance.log. No reset or
package change. All requested Controls Demo fine-damage checks are now visually
passed; TextArea and Calculator-specific pages remain separate acceptance work.

Calculator basic arithmetic/options fine-damage PASS visually: user confirms
2+3*4 ->14, F6 Mode & Display, Space twice to toggle/restore, Tab twice then
Alt+Tab backward, steady checkbox label and surrounding controls. New package
is c48921d5 above under storage18BCAD3C. Next: Y= Functions focus redraw and
report current Y1 before any formula replacement. No data mutation through USB.

Calculator Y= Functions focus redraw PASS visually. User confirms Tab/Alt+Tab
changes focus without page flash; existing Y1 is X^2-4. Formula preserved. Next:
F1 Graph, inspect upward parabola, Right/Left pan, F3/F4 zoom in/out restoring
view/scale, stable title/buttons and no stale curves/full-screen flashes. No
independent trace/coordinate measurement is claimed yet.

Plot check NOT completed: user reports seeing their prior-night scatter plot,
not the expected parabola. Source inspection of Workbench statistics Scatter
confirms it sets scatter=true, disables all Y functions without deleting their
formulas, fits the window and saves. That is a plausible explanation, not yet
confirmed against the device's checkbox/bounds. Do not label a rendering failure
or a pan/zoom PASS from this observation. Requested read-only Y1 checkbox plus
X/Y min/max values to preserve the user's scatter view before further tests.
Calculator stays open on Window; no code, package or stored-data change by agent.

User confirmed Y1 had been unchecked, independently restored the graph window
using -10 and10, enabled the curve, and now sees it. Missing parabola was due
to saved configuration; no renderer defect established. Previous scatter bounds
were not reported, so do not reconstruct or claim restoration of them. The
user chose the new view. Formula X^2-4 and scatter data were not replaced by
agent actions. Pan/zoom prompt repeated now that the curve is visible; pending.

Calculator graph pan/zoom redraw PASS visually: user confirms Right/Left pan,
F3/F4 zoom in/out, correct curve movement/resizing, steady title/bottom buttons,
no stale curves or whole-screen flash. This does not measure pixel-transfer
performance. Next: Trace X0/Y1=-4 and X2/Y1=0, followed by crosshair Right/Left
update/return. Existing X^2-4 formula retained; Calculator remains open.

### 2026-11-18 — Trace coordinate repaint follow-up

User confirmed Trace X0/Y1=-4, X2/Y1=0 and crosshair movement, but reported the
coordinate strip flashing. Removed its blanket erase and forced X-field
invalidation. Trace X/curve/value labels now use Form damage handling; only a
changed value/curve is invalidated, including clearing a shortened value's tail.
Actual ABI UI tests protect static-label/input-frame pixels from any writes and
compare the exact screen after a long-decimal-to-zero trace round trip. UI and
Calculator UI tests pass2/2. All23 native packages validate; Calculator stack
entry5144 + helper6368 + headroom8192 fits24576. No ABI or dependency change.

Calculator277672 bytes, SHA256
CE354877C64546B9D417AB41727F9480A8DECA950960CBE9BAD696573C63B346,
uploaded and read-back hash verified to /apps/PicoOS/calculator.capp while user
confirmed launcher idle. Previous package preserved as
build/hardware-backups/2026-11-18-controls/calculator-before-trace.capp.
Matched storage firmware SHA256
3C03D62F5D604BC03D902C758FE806674248828BF77F532604799744346833EB
loaded/verified on D386A372154FB6FE. BIN1069712, libc52432, shell1248/2048;
all firmware gates pass. COM11 boot shows display/keyboard/radio/SD ready,
settings sequence133, fault0 and safe_mode=no. Watchdog reboot flag accompanies
the commanded picotool restart; no app fault reported. Saved app data untouched.

Published outputs/PicoOS Controls Test - Pico 2 W.uf2 and matching ZIP
CC9ACF9DEF217C7665B68CF4DCAE51F34139D9935753B07FC1598D1D4AEC1625;
all22 archive manifest entries verified. PSRAM checkpoint/Plus target unchanged.
Physical recheck requested: F5 Y=, F1 Graph, F5 Trace, Right/Left, X0/-4 and
X2/0, stable labels/input frame and clean shorter numbers. PENDING user response;
leave Trace open. Passive logging build/trace-coordinate-acceptance.log600s,
session29431; close before any further USB maintenance.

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

2026-11-18 physical Trace refinement PASS: user replied "good" to X0/Enter,
seven Right/seven Left -> plain0/Y1=-4, shorter intermediate coordinates and
steady labels. Applies to Calculator E22ABA46 / storage83822168. Tiny1E-20
round-trip remains automated evidence only. No new firmware/package change.
Next human check requested: Trace F2 Window, change X minimum -10 to10,
F1 Apply rejects equal bounds, correct minimum to-10 and Apply returns graph.
Check partial editing repaint; leave graph open. Preserve all other bounds,
table settings, functions and user lists. Passive COM11 logging remains bounded
by original600s session79483; no USB maintenance while user is testing.

2026-11-18 Window invalid-bound check NOT passed: user says "it did not flag a
problem" after requested minimum10/Apply then correction. Need distinguish
invalid acceptance, failed action or missing/inconspicuous status. Asked whether
Apply stayed on Window or opened Graph, then explicitly type10 into BOTH X bounds
and Apply once, leave result visible. No code/device changes. Source commit_window
validates all six field texts and returns before modifying graph on invalid range;
GraphWindow rejects equal/reversed bounds and spans below1e-9 (plus relative bound).
Initial suggested hidden floating residue does not explain bypassing those checks;
corrected explanation to user. Await exact behavior before diagnosing.

2026-11-18 Window validation clarified/PASS for rejection on Apply. User reports
prior bounds were -5/+5 and expected error while entering an invalid value;
confirms Apply does reject it. No validator defect established and no code change.
Do not claim correction/graph return or flicker acceptance yet. Next restore
X/Y min=-5,max=5, Apply, verify graph, then F6 Table and report visible first
rows. Preserve existing table start/step and formulas/list data.

2026-11-18 Table basic acceptance PASS: user reports0/-4,1/-3,2/0 with clean
selection movement, reached Table after requested window correction. No separate
explicit report of Apply transition, so do not overstate that visual evidence.
User cannot go belowX0: source confirms bounded1000-row table starts at configured
Table start0, not an arithmetic/domain restriction. F4/F5 shift start by minus/plus
ten steps. Requested top-row F4 -> -10/96,-9/77,-8/60 then F5 restores0/-4,1/-3,2/0,
steady headings/surroundings; leave Table open. No code/package/device change.

2026-11-18 Table Start minus/plus PASS: user "good" confirms first rows
-10/96,-9/77,-8/60 after F4, then0/-4,1/-3,2/0 after F5, with headings and
surroundings steady. Start restored to0, step1 retained. Next vertical scroll
past initially visible rows, return to top, horizontal traversal through Y6
and back to X. Preserve formulas, list data and settings; no deployment change.

### 2026-11-18 — DataGrid horizontal scrolling refinement

User reports horizontal Table scrolling stays aligned but is noticeably slower
and flickerier than vertical scrolling. Source cause found: first-column change
forced full=true, clearing the entire grid before repainting content. Shared
DataGrid now treats horizontal movement as header/body-cell damage, erasing each
cell immediately before replacement and preserving the outer frame. Newly
uncovered right-hand tails are cleared per row. Full repaint remains for geometry,
style, explicit invalidation and failed paints. No framebuffer/dependency/ABI change.

Host grid-render tests compare incremental pixels with independent full renders
in both directions, unequal/oversized columns and wide-to-narrow tail exposure;
assert no whole-grid blank or outer-frame writes during horizontal scroll.
UI/Controls-render/grid-render/Calculator-UI/grinding-tracker tests5/5 pass.
Native rebuild in progress, build/grid-horizontal-build.log. User exited Calculator
and authorized replacement; launcher idle, both USB connected/batteries out.
Prior Calculator E22ABA46 and Controls23534F81 backed up locally under
build/hardware-backups/2026-11-18-controls/*-before-horizontal-grid.capp.
Old passive session79483 finished, COM11 closed; it did not capture latest exit,
so use user's explicit confirmation rather than claiming logged cleanup.
Next: complete build/stack/package checks, update both allowed apps and matching
storage firmware, then physical horizontal-scroll retest. Alignment is accepted;
redraw improvement is not yet physically accepted.

Horizontal-grid build verification completed: host UI/controls-render/grid-render/
Calculator-UI/grinding-tracker5/5 pass; native stack audits and all23 package
validations pass. Calculator278184 bytes (+256), SHA256
1AF800AAB622E3C8A36752520B47DDDEABDDDDAC87D502F87116E9719F233F8D;
Controls121250 bytes (+116), SHA256
70448F81053882D36BD27351D916B3C62CE4861EB2BBBC133D90D2DFF571432D.
Storage UF2 SHA256
DFE59267C6182FF0C5F0E7170ADC24C43E4697DFFFF40833B4E8EF9BF40FDBA7;
resident BIN1069712/libc52432 unchanged, stack/flash gates pass. Refreshed
Controls Test UF2/ZIP; ZIP SHA256
C5C46EA6F2E50932583AEBC4521F95CEA1CB93D03D0ED84A140F058EA1D30851,
all22 manifest entries verified. PFT1 installation underway; physical acceptance
still pending. Firmware flash/startup will be recorded separately after completion.

2026-11-18 horizontal-grid update DEPLOYED: user-confirmed launcher idle,
PFT1 uploaded/read-back-hash-verified Calculator1AF800AA and Controls70448F81.
Picotool flash verification OK for storageDFE59267 on D386A372154FB6FE;
COM11 startup ready for display/keyboard/radio/SD, settings135, boot_fault0,
safe_mode=no. Logs: build/grid-horizontal-flash.log and
build/grid-horizontal-acceptance.log. User data preserved, batteries out,
both cables connected. Passive capture session73237 runs up to600s, close before
maintenance. Requested Table Right throughY6/Left backX twice, less blanking,
steady frame, aligned headings/values, no stale right-edge text, then brief
Down/Up. PHYSICAL RESULT PENDING, leave Table open. No unrelated feature gates
unlocked. Controls Demo also updated for shared-grid follow-up after Calculator.

2026-11-18 Calculator horizontal Table redraw PASS: user "good" confirms two
Right-through-Y6/Left-back-X traversals, reduced blank-and-redraw flash,
in-place cells, steady frame, aligned headings/values, no stale right-edge text,
and brief Down/Up regression. Applies to Calculator1AF800AA/storageDFE59267.
No measured latency claim. Next: exit Calculator F10, Controls Demo DataGrid,
horizontal Notes edit/cancel and return to Feature/Actual; validate shared fix
with editable cells before continuing Calculator acceptance. No device mutation.

2026-11-18 editable DataGrid regression PASS on Controls70448F81/storageDFE59267:
user "good" confirms Notes abc/Enter, Up, xyz/Escape restores abc, horizontal
Feature-to-Notes alignment, no leftover text or whole-grid blanking, F10 exit.
USB independently logs Controls SRAM launch/resources1, status0/app0 return,
settings_save sequence137, heap_free/min24024, stack_low_water_free1304. Capture
build/grid-horizontal-acceptance.log. No new device mutation. Next Calculator
Graph Calculations Y1 X^2-4, Zero with lower0/upper4 -> X2; observe focus/edit/
result repaint. Do not overwrite user formulas/lists or publish To Ans yet.

2026-11-18 Graph Calculations Zero PASS: user "good" confirms Y1 X^2-4,
lower0/upper4 returns X2 with clean focus/edit/result updates, no whole-screen
flash. Calculator1AF800AA/storageDFE59267. Next no-root bracket3..4 rejection,
then correct lower to0 and recover X2, without stale success/error text. Leave
Graph Calculations open; do not publish To Ans yet. No device/code mutation.

2026-11-18 Graph Calculations invalid-bracket recovery PASS: user "good" confirms
Y1 X^2-4 Zero3..4 reports No result/RANGE ERROR, corrected0..4 returns X2 without
stale error text. Next Derivative atX3 ->6, then Integral0..3 ->-3, checking
hidden/reappearing Upper field and result updates. Calculator remains open;
no package/firmware mutation or user-variable publication.

2026-11-18 Derivative/integral physical PASS: user "yes, good" confirms Y1 X^2-4,
DerivativeX3 -> approximately6, Integral0..3 -> approximately-3, correct Upper
hide/show and X/Lower labels, no stale text/whole-screen flicker. Next F2 To Ans
publishes -3, F6 Home then ANS*2 -> approximately-6; explicit intended ANS
update as part of acceptance. Preserve named lists/formulas. No device mutation.

2026-11-18 Graph To Ans integration PASS: user "good" confirms integral near-3,
F2 Result saved to ANS, F6 Home then ANS*2 returns near-6. ANS intentionally
updated by this test; named data untouched. Next read-only List Editor F7 test:
bright blue active-cell outline, cell movement, later-column horizontal scroll
and back, clean alignment/repaint. No typing/deletion requested; leave editor
open. No code/package/firmware mutation.

### 2026-11-18 — Notepad preparation for TextArea acceptance

Calculator List Editor blue focus outline, read-only cell navigation and later
column scroll/alignment physically PASS (user "good"). User then exited F10 and
confirmed launcher idle for next update. Notepad had legacy clear+form.draw on
every input. Replaced with initial clear then Form.draw_updates. Symbol picker
now registers as an opaque, nonfocusable overlay; movement damages old/new symbol
cells and description, category/page changes damage its grid region, closing
restores covered document. Existing save/load/export/cancel behavior retained.
No new dependency or ABI change. Storage kit permits exact Notepad seal at
/apps/PicoOS/notepad.capp in SRAM/pinned placement, without enabling export.

New calc_notepad_ui_tests exercises actual entry point through fake ABI, save
content preserving spaces/newlines, exact document restoration after symbol
selection/category cancellation, UTF-8 insertion, scroll roundtrip and no further
screen clears. UI/Controls-render/Notepad-UI/grid-render tests4/4 pass, all23 native
packages and stack audits pass. Notepad entry12736+helper408+8192 headroom fits24576;
package117088, code56368/data33800 fits SRAM admission. SHA256
453F77CC4A6191767DB7842DE11C1A7BF0C141B70212D8F3D3802897C99738EF.
Storage UF2 SHA256
5BBFAF2194D530E88044F23C56D1706554ECC9CBEFF482BC15497F5051350158;
BIN1069808 (+96), libc52432, all stack/flash gates pass. Controls Test output ZIP
71F0068FEAC8A6DDB8E9FD0CC6426D4F82C569BD9B18A0A2B1EAA44FB460A208,
all23 manifest entries verified. Build logs: notepad-partial-build.log and
notepad-storage-build.log in build/.

Preserved existing SD Notepad68928 bytes via verified PFT1 download:
build/hardware-backups/2026-11-18-controls/notepad-before-partial.capp SHA256
15E6AC27DF434EC3569A207FFD8FB6DC4B2A9808400661C03C7261DA0991BED4.
Private /data/2bb70c8546b84d70b345c5fdd56ec12c listed no entries. Attempt to upload
picoos-scroll-test-1118.txt there returned ARGUMENT: /data is deliberately read-only
through PFT1. No file written or policy relaxed. Fixture remains local build/;
create scroll test inside Notepad instead. Old passive session73237 ended/closed.
New package upload underway; deployment/startup and human acceptance not yet claimed.

Notepad DEPLOYED: PFT1 upload/read-back hash matches453F77CC; storage5BBFAF21
picotool load/verification OK (build/notepad-flash.log), startup COM11 all devices
ready, settings138, fault0/safe_mode=no. New passive capture
build/notepad-acceptance.log session39378 up to600s. User confirmed launcher idle
before installation; Calculator/Controls unchanged. Requested first physical
check: open Notepad, type one two/Enter/three directly, Backspace then e restores
three, no full-screen flicker. Stop if existing text; otherwise leave open
unsaved. Physical Notepad behavior still PENDING. Both USB connected/batteries out.

2026-11-18 Notepad initial editing PASS: user "good" confirms immediate typing
one two, Enter then three, spaces do not create newlines, Backspace/e restores
three, partial text/status repaint without whole-screen flicker. No existing
text reported; current two-line note is unsaved. Notepad453F77CC/storage5BBFAF21.
Next F2 picker navigation/cancel restoration then ± insertion; leave app open
unsaved. No code/package/firmware change or USB file maintenance.

2026-11-18 Notepad symbol popup PASS: user confirms Right/Left/Escape restores
note cleanly, reopen/Enter inserts ± and closes cleanly. User added third line
hhh so the popup actually covered text, which was restored correctly. Exact
symbol insertion line not independently read back; do not assert a fixed file
payload. Note remains unsaved. Next choose test filename hw-note.txt, Save,
New clears saved document, Load restores text/symbol. Leave Notepad open; no
agent USB maintenance during editing. Default notes.txt stays untouched.

2026-11-18 Notepad local save/reload PASS: user "good" confirms filename
hw-note.txt, FILE SAVED, New clears document then Load restores original text,
third-line hhh and ±, without whole-screen flicker. Default notes.txt not
written. No independent SD byte readback yet. Next focus document, hold A until
wrapped rows scroll original top lines out, then Up/Down scroll/caret check;
leave long draft unsaved. Existing saved hw-note.txt remains recovery copy.

2026-11-18 Notepad long-text test adjusted by user: prolonged held-A request
was impractical (user described eight minutes); they instead inserted several
Enter newlines to move text up and added another line. A characters wrapped;
flicker was minimal and confined to current/part of previous line. Record
wrapping and insertion-driven scroll/local repaint PASS, not a claimed full
Up/Down/caret roundtrip. Do not infer measured repeat speed from this report.
Improve test ergonomics: bounded manual steps or prepared fixtures; no requests
to generate screenfuls by prolonged holding/typing. Long document is unsaved,
saved hw-note.txt contains earlier short note. Next Load warning retains draft,
second Load confirms discard/restores saved short note, F10 to launcher; then
independent read-only PFT1 backup/check. No firmware/package changes.

2026-11-18 Notepad discard/reload/F10 PASS: user "Good!" confirms first Load
warns PRESS LOAD AGAIN TO DISCARD and keeps long draft, second Load restores
saved short note, then F10 exits to launcher. Passive39378 had already finished
before exit; no independent logged return claimed. PFT1 singular hw-note.txt read
returned IO_OR_SIZE; directory lists actual hw-notes.txt (plural),19 bytes.
Read actual file successfully with verified SHA256
1563463C768E05C64312BAAAD90515F1D396663D8D54CC4F18D58ECDF718F3E4.
Strict UTF-8 decode succeeds: exact text one two\nthree\nhhh±, three lines.
Independent backup build/hardware-backups/2026-11-18-controls/hw-notes-readback.txt.
Long draft wasn't saved; no corruption established. Next reopen Notepad,
filename hw-notes.txt, Load (confirm if prompted), verify note then Escape normal
exit. No firmware/package changes; COM11 closed after readback.

2026-11-18 Notepad fresh-session load/ordinary exit PASS: user "good" confirms
reopen, select hw-notes.txt, Load (with confirmation if prompted), three lines
one two/three/hhh±, unchanged document Escape returns launcher. Existing passive
capture had ended; user visual evidence, not independently logged return.
Local text-control/save/reload acceptance complete for tested cases, physical
long-document arrow roundtrip still unconfirmed. Next OS managed flash case:
Calculator1AF800AA requires4 allocation units (xip228352, appRAM121272), unlike
prior small pin fixtures. Start bounded COM11 capture
build/calculator-four-unit-pin-acceptance.log, inspect Slot1 EMPTY before pin,
then test arithmetic/F10. Preserve any existing occupied pin; no auto-deletion.
No firmware/package change, batteries out/both USB connected.

2026-11-18 Calculator multi-unit pin FAILURE and maintenance correction:
User reports reboot during pin; no error text remembered. Input subsequently
unresponsive; USB alive, keyboard worker stack0. Original acceptance capture
expired before failure, so watchdog is a hypothesis, not a captured cause.
Stopped passive logging and saved/verified full4MiB flash before changing code:
build/hardware-backups/2026-11-18-pin-failure/after-failed-pin.bin,
SHA6F1CC96C985FFC2624BDB237E0677196E80330BACE36530BAA2179F04097D8A3.
Read-only backup inspection:16 committed CRC-valid snapshots, latest generation42,
Slot1 empty, transient228352-byte payload SHA matches. No pin was published.
USB restart reports display/keyboard/radio/SD ready, fault0/no safe mode;
watchdog_reboot=yes after picotool restart does not establish original cause.
Recovery log has continued processed Right repeats; physical key release and
responsiveness are awaiting user confirmation. Single boot probe unchanged;
intermittent keyboard startup remains open rather than claimed repaired.

Loader::pin now propagates WorkProgress through PackageFile and ProgressStorage,
including validation, relocated source hashing, install, readback and reuse.
Shared launcher maintenance view shows PIN WORKING / KEEP POWER CONNECTED and
bounded dot updates; begin/result/duration logged. Eight-second watchdog fed
only after successful work, outside lockout. Maintenance erase calls split at
64KiB; failure stops later chunks and never reports failed work as progress.
Host real Loader/FAT/NOR test adds228352-byte, four-unit fixture with thousands
of relocations; install and reuse exceed8s virtual I/O with bounded successful
work gaps, verified payload, no-write reuse. Partial erase and validation failure
checks pass. Storage/package/USB targeted4/4 and saved-catalog1/1 pass.
Debug build exposed existing checked-name snprintf truncation warning; replaced
with length-checked copy including terminator. Final builds Release; no claim
of completed Debug rebuild. Ordinary UF2940CAC9D, BIN1040136/libc52500;
storageUF2043B9A880434A3326308B05B64AB66CEF19D104658CD051790E3EAA2C4A8A39F,
BIN1070208/libc52432 (+400 bytes), shell1248/2048, pin1152/1536,
pin-manager240/512; all stack/flash-safety/memory gates pass. Installed storage
image with verified flash; startup devices ready/settings140/fault0/no safe mode.
App packages unchanged. Controls Test UF2/ZIP updated; ZIP23C2134F,23 manifest
entries hash-verified. Current passive capture session74203,1800s,
build/pin-progress-hardware-acceptance.log. Pending user Right/Left confirmation,
then pin retest/pinned execution/restart persistence. No multi-unit physical PASS
claimed. Preserve batteries-out/both-USB arrangement and existing SD data.

2026-11-18 resumption after PC restart: user confirms selection/keyboard is
responding. COM11 reidentified as Pico USB VID2E8A/PID0009; no firmware or app
changes this turn. Passive capture restarted as session93962 (1800s),
build/calculator-pin-retry-after-pc-restart.log. Next retry Calculator pin to
Slot1 only if EMPTY, observe PIN WORKING and final result before launching.
Original reboot cause and intermittent keyboard startup remain unresolved;
recovery confirmation alone does not close those gates.

2026-11-18 Calculator four-unit pin retry PASS (installation only): user "good"
confirms Slot1 EMPTY, PIN WORKING -> PIN INSTALLED without restart, App Storage
left open. USB capture calculator-pin-retry-after-pc-restart.log independently
records pin begin slot=0 path=0:/apps/PicoOS/calculator.capp and
pin result=0 store=0 elapsed_ms=12544. Subsequent telemetry shell minimum free
stack2800 bytes, heap free/min24024, keyboard2744, maintenance2800; no reboot.
Duration exceeds unchanged8s watchdog, supporting (not proving) original omitted-
progress hypothesis. Current firmware043B9A88 / Calculator1AF800AA unchanged.
Next pinned launch arithmetic14/F10 twice, then current-pin reuse and restart
persistence. Do not unpin or defrag yet. Passive session93962 remains the logger;
check its lifetime before any next test. No firmware/app writes this turn.

2026-11-18 Calculator large pinned execution PASS: user "good" confirms first
launch,2+3*4=14,F10 exit, second launch/F10 exit; Slot1 retained, launcher visible.
USB calculator-pin-retry-after-pc-restart.log independently shows two Calculator
placement=PINNED-XIP/cache2 runs, services0/resources0, returned status0/app0,
settings saves141/142, Wi-Fi up/time_state3 before/after. Shell minimum free
stack2800 bytes/heap24024 unchanged, keyboard2736/maintenance2776 latest.
Next same-app Slot1 pin reuse (ALREADY CURRENT) before controlled restart and
persistence; no build/flash/package changes. Passive session93962 continues.

2026-11-18 large Calculator same-version pin reuse PASS: user "good" confirms
ALREADY CURRENT, no restart, Escape to launcher. USB result0/store1 in7024ms
identifies reused path; host test verifies this path does not mutate flash.
Controlled picotool restart (no flash load or SD write); capture93962 closed,
new passive session27827 (1800s), build/calculator-pin-persistence-acceptance.log.
Clean boot display/keyboard/radio/SD ready, settings142, fault0/safe mode no.
watchdog_reboot=yes is expected from commanded USB restart, not a new failure.
Next user confirms Slot1 Calculator persists and arithmetic14/F10 launch works;
retain pin. Firmware043B9A88 and package1AF800AA unchanged.

2026-11-18 Calculator large-pin restart persistence PASS: user "good" confirms
Slot1 still Calculator after controlled restart, calculation2+3*4=14 and F10
exit. USB calculator-pin-persistence-acceptance.log independently confirms
Calculator PINNED-XIP/cache2, services0/resources0, returned status0/app0,
settings143, Wi-Fi up before/after. Post-restart shell minimum free stack5856,
heap free/min24024, keyboard2744/maintenance2792 latest. No new reboot/fault.
Next remove only Calculator test pin with F2/Enter in Slot1, verify EMPTY, then
normal SD-package Calculator launch/arithmetic/F10. Preserve package and data;
no defrag yet. Current storage043B9A88/Calculator1AF800AA unchanged; passive
session27827 continues. Larger-app pin install/reuse/execution/persistence pass;
remaining flash gates and intermittent keyboard startup remain open.

2026-11-18 Calculator multi-unit unpin/fallback PASS: user "good" confirms
PIN REMOVED/Slot1 EMPTY, normal launch2+3*4=14 and F10 exit. USB confirms
Calculator placement=XIP/cache1 (not PINNED-XIP), returned status0/app0,
settings144, Wi-Fi up before/after. Shell minimum free4944/heap24024.
No package or saved data removed. Next prepare larger overlapping relocation:
Resource Check in empty Slot1 (one unit), Calculator in empty Slot2 (four units),
then later remove Resource Check to create leading gap. Do not run Defrag until
both installations and Calculator launch confirmed. Existing occupied slots must
not be overwritten; stop if either target is occupied unexpectedly. Current
firmware/packages unchanged; passive27827 continues in persistence log.

2026-11-18 multi-unit defrag preparation confirmed: USB persistence capture
records Resource Check slot0 installed (result0/store0,249ms), then Calculator
slot1 installed (result0/store0,12728ms). User agreed to the distinct larger
relocation test after questioning repeated coverage. Keep this bounded to the
new case; Monday already covers small pin/unpin/defrag/persistence. Current
shell minimum free2800/heap24024; no reboot shown. Next remove only Resource
Check from logical Slot1, then Defrag: Calculator stays logical Slot2 while its
four-unit physical extent moves into the preceding one-unit gap (overlapping
old/new extents). Then verify execution, not merely the displayed slot label.
Do not repeat the earlier entire checklist. Firmware/packages unchanged;
passive session27827, calculator-pin-persistence-acceptance.log continues.

2026-11-18 large overlapping defrag move completed: user "good" confirms
Resource Check removal, DEFRAGMENT COMPLETE without restart, Calculator still
logical Slot2. USB independently records sources checked entries34/pins1;
defrag relocate slot=2 from=0x101d0000 to=0x101c0000; result0 completed1 total1
failed_slot=UINT32_MAX. Four-unit old/new extents overlap by three units.
Shell minimum free2784 bytes, heap24024; no reboot. This verifies completion
and logical identity, not yet execution of the moved app. Next one Calculator
launch2+3*4=14/F10, retain Slot2. No repeated small-fixture suite requested.
Firmware043B9A88/package1AF800AA unchanged; passive27827 remains active.

2026-11-18 four-unit overlapping relocation/execution PASS: user "good" confirms
Calculator2+3*4=14 and F10 return after Defrag. USB independently confirms
placement=PINNED-XIP/cache2, services0/resources0, returned status0/app0,
settings145, Wi-Fi up before/after. Shell minimum free2784 bytes/heap24024.
Together with logged move0x101d0000->0x101c0000 this closes the distinct larger
app relocation case. Do not repeat Monday's small-app suite or today's completed
pin sequence. Current pin state: logical Slot1 empty, Calculator retained in
Slot2; app/package/settings preserved. Next distinct storage gate is changed-
package pin refresh; requires disposable exact-allowlisted fixture preparation
before involving user. Edge-placement/interruption gates and intermittent
keyboard startup disposition remain open. No firmware/package changes this
turn; passive27827 continues in calculator-pin-persistence-acceptance.log.

2026-11-18 changed-package pin-refresh route implemented and staged:
Added capp-pack fixture-pin-refresh base|update and a disposable unique identity
9135c826-55ad-46ef-a743-8bd022a59c61, display Pin Update Check. Base0.1.0 has
256-byte XIP/one unit; update0.2.0 has65792-byte XIP/two units. Thumb code loads
revision1/2 through an absolute pointer with a required XIP relocation, subtracts
the matching executable immediate and returns CALC_OK. Native objdump confirms
ldr r1,[pc,#4]; ldr r0,[r1]; subs r0,#1; bx lr for base. This is a return-only
conformance fixture, not an interactive app or deliberately crashing test.
Storage kit stages base only; optional/pin-update holds same-ID replacement.
Both exact seals permit XIP and PINNED-XIP at the same path. No unrestricted
launch gate, ABI, dependency or ordinary firmware code change.
Actual Loader/FAT/NOR host tests cover base pin, same-ID changed digest using
new transient code rather than stale pin, explicit one-to-two-unit growth at
same address, relocated revision pointer/bytes, new pinned execution, no-write
reuse and preserved neighboring four-unit pin. Targeted tests5/5 PASS.
Host build passed; storage cross-build stack/flash/memory gates passed:
BIN1070416/libc52432, shell1248/2048,pin1152/1536,pin-manager240/512.
SD directory listed first: new path absent. Uploaded/hash-verified base1320 bytes:
81DAE3A36A979002795AA6D5FFD2D1E56B570ED0C7D3C1CD1964879B21C653C7.
Update66856 bytes remains PC-side (build/validation-storage-kit/optional/pin-update):
1B7EE187E4E18143E01F3738A407136E6CDB95FC522152B48801DEE0EA7F385E.
Installed/verified storageUF2:
822D3945B270C4AAC5E42C1820002E6AEAC60D7C34616A6D1F24261EAE82A825.
Clean startup all devices ready, settings145, fault0/safe mode no. No app data
or Calculator pin changed. Controls Test UF2/ZIP published; ZIPF61FB9BD,
25 manifest entries verified, including optional replacement. Docs record the
repeatable test route separately from acceptance. Capture27827 closed before
USB work; current passive20239 (1800s), build/pin-refresh-hardware-acceptance.log.
NEXT human baseline: pin Pin Update Check in EMPTY Slot1, launch once and confirm
normal immediate return. Preserve Calculator Slot2. Then host replaces same
package path while launcher idle, capture new transient launch, explicitly refresh
Slot1 and check updated pinned execution. Physical refresh not yet marked PASS.

2026-11-18 pin-refresh baseline PASS and replacement staged: user "good"
confirms base Pin Update Check pinned into empty Slot1 and immediate normal
return. USB pin result0/store0 in220ms, PINNED-XIP/cache2 returned status0/app0,
settings146. Shell free minimum2800/heap24024; Calculator remains Slot2.
Stopped capture20239. Downloaded base SD package to
build/hardware-backups/2026-11-18-pin-refresh/base-before-update.capp and verified
SHA81DAE3A3 before replacing exactly that SD path with optional update0.2.0,
66856 bytes, verified SHA1B7EE187. No pin/firmware/settings mutation was requested
by this transfer; old Slot1 pin intentionally remains. New passive capture:
build/pin-refresh-updated-hardware-acceptance.log,1800s. Next launch new package
before repinning, require XIP (not stale PINNED-XIP) and successful return.

2026-11-18 changed-package stale-pin avoidance PASS: user "good" confirms normal
return of updated Pin Update Check before repinning. USB confirms placement=XIP,
cache0 (installed), returned status0/app0, settings147, Wi-Fi up before/after.
Combined with verified update1B7EE187 on SD and old Slot1 pin retained, this
proves normal launch avoids the stale same-ID pinned version. No reboot/fault.
Resource report shell minimum free1304 bytes (down from2800), heap24024 unchanged;
this tighter transient-install stack margin requires call-chain/headroom review
before readiness, not proof of overflow. Next explicit Slot1 refresh should
install version0.2.0 and show128K allocation, then PINNED-XIP return and neighbor
Calculator launch/F10. No files/firmware changed this turn; passive76714 continues.

2026-11-18 changed-package refresh/growth and cleanup PASS; cache stack follow-up:
User confirmed Slot1 PIN INSTALLED/128K and normal returns for updated fixture
and neighboring Calculator. USB records refresh1789ms, updated PINNED-XIP status0/
app0/settings148, Calculator PINNED-XIP status0/app0/settings149. User then removed
Slot1 pin and confirmed EMPTY. Updated SD package downloaded to
build/hardware-backups/2026-11-18-pin-refresh/update-before-cleanup.capp and SHA
1B7EE187 verified before hash-checked PFT removal of only pin-update-check.capp.
Calculator Slot2 and user data preserved. No further repeat of completed pin suite.

Transient installation low-water1304 prompted stack-lifetime correction:
firmware/src/app/cache.cpp now separates install_cache_payload (4192-byte frame)
from read_valid_cache (3624) through install_cache wrapper (120), using no-inline
boundaries. Final independent journal/payload integrity verification remains;
large frames no longer overlap. No task-stack increase or new global buffer.
scripts/check-firmware-stack.ps1 gates payload4608, verifier4096, wrapper512.
Host cache/pins/compaction/package/memory tests5/5 PASS; ordinary and storage
Release builds, stack and flash-safety gates PASS. Ordinary UF2 BBB766D0,
BIN1040136/libc52500; storage D93FA1A3, BIN1070464/libc52432, shell1248.
Full storage flash verification PASS; clean startup all devices ready,
settings149, fault0/safe mode no. Controls Test ZIP02D80689 manifest25 verified.
Evidence: build/cache-stack-host-tests.log, cache-stack-firmware.log,
cache-stack-flash.log, cache-stack-boot.log. Physical stack-margin proof pending.
Automatic USB LOADER test was rejected TEST_LOCKED by storage image's zero test
mask; no app ran, no gate weakened. Manual root Loader Check requested instead.
Passive capture90047: build/cache-stack-hardware-acceptance.log,1800s, baseline
shell minimum free7976 bytes and heap24024. Keep Calculator pinned in Slot2.

2026-11-18 corrected transient-install stack margin hardware PASS:
Manual root Loader Check launch on storage D93FA1A3 freshly installed into XIP
(cache0), returned status0/app0, settings150 saved, Wi-Fi up before/after.
User confirms normal return without error or restart. Passive USB reports shell
minimum free4536 bytes (before launch7976), heap free/min24024, keyboard2744,
maintenance2792. Evidence: build/cache-stack-hardware-acceptance.log.
Earlier Pin Update Check install reported1304; this smaller Loader Check fixture
exercises the corrected path but is not an identical-workload comparison.
Independent verification retained; stack reservation unchanged. Physical margin
follow-up closed for the exercised path. Remaining distinct managed-flash gates:
last-unit/edge placement and controlled interruption/corruption recovery. No
permission to interrupt arbitrary writes is inferred from ordinary pin testing.
Slot1 empty, disposable SD package removed, Calculator remains pinned Slot2.
Passive capture90047 remains bounded1800s; stop before any USB maintenance.

2026-11-18 last-unit storage test prepared (physical result pending):
Added create_flash_edge_fixture and capp-pack fixture-flash-edge filler|edge.
Flash Space Filler a472eb19-30c6-49dd-9251-d38af0176201 is2032680 bytes,
SHA7BD1C0E82D8F0F3AC40B2CA79F8EE3F99E6B22BFCECE01319743E1F70F0D8D17.
Flash Edge Check ...6202 is66600 bytes,
SHA64FE52B910BA46DF4BB0DB092A3ED853FC2DB5240B45D73CB2A52EF341C276BC.
Exact31/1-unit payloads, entry at size-16, relocated pointer at size-8 to marker77
at size-4; Thumb ldr/ldr/subs77/bx verified. Storage kit optional/flash-edge only,
PINNED-XIP seals/path restrictions retained. No allocator, ABI or dependency change.
Real Loader/FAT/NOR host test fills units5-35 alongside a four-unit neighbour,
installs last logical Slot29 in unit36, checks pointer0x103ffffc and final word77,
prepares verified pinned code, refuses another pin without any mutation, removes
fixtures while neighbour remains intact. Targeted tests5/5 PASS.
Added stage2 prepared-XIP/entry USB logging. Ordinary and storage Release builds
pass stack/flash/memory checks. Storage BIN1070736/libc52432, UF2
A897DCDC3B9A5CAB98A4BF952DA80113D19DBAEBB3FB86F2DFCF7D1DE723527B.
Flashed and readback verified; boot display/keyboard/radio/SD ready, settings150,
fault0/safe mode no. Controls Test ZIP8144AC76 contains27 verified manifest entries.
Before-test full4MiB backup verified (28724B1FF9049987BC92773E02D2FDFFCF7F3B9ABB8C67652D5FC7D32DD2FC64),
build/hardware-backups/2026-11-18-flash-edge/before-edge.bin. Journal generation56,
16 CRC-valid snapshots, sole pin Slot2 units1-4/payload228352 with valid SHA;
transient Loader Check also valid. SD target paths absent before upload.
User confirmed launcher idle, both USB cables, batteries out, W5500 disconnected.
Next physical check: Filler Slot28, Edge Slot29, geometry verification, final-page
execution and full-area refusal, then remove only disposable pins/packages.
No arbitrary power interruption is part of this check. Earlier pin/refresh/defrag
acceptance remains complete and is not being repeated.

2026-11-18 edge fixtures staged: USB verified Filler2032680 bytes SHA7BD1C0E8 and Edge66600 bytes SHA64FE52B9 at their exact Diagnostics paths. No pins installed by the host. Passive capture86644, build/flash-edge-hardware-acceptance.log (1800s), now active; user asked to pin only Filler into EMPTY Slot28 and leave App Storage open. Calculator Slot2 preserved. Physical result pending.

2026-11-18 flash-edge filler installation PASS:
User reports PIN INSTALLED/1984K in logical Slot28. USB confirms flash-filler.capp
slot27 result0/store0, elapsed63253ms, without restart. Shell minimum free2800,
heap/free minimum24024, keyboard2744, maintenance2776. The long key-dispatch
maximum64471904us includes synchronous maintenance, not ordinary editing latency.
Evidence: build/flash-edge-hardware-acceptance.log (passive session86644).
Next: pin Flash Edge Check in empty Slot29, then independently verify allocation
and payload before running its final-page entry. Preserve Calculator Slot2.

2026-11-18 final-unit pin and independent readback PASS:
User good confirms Edge Slot29 PIN INSTALLED/64K and return to launcher. USB
slot28 result0/store0 elapsed1752ms. Stopped passive86644, commanded BOOTSEL
while apps closed, saved and verified full flash without writing it:
build/hardware-backups/2026-11-18-flash-edge/after-edge-pins.bin
SHA8AE0D7D8FC0F6987977277512086F81DCF55D4929401CDA6255BD2A00106883A.
Independent journal inspection finds16 CRC-valid snapshots, latestgeneration58:
Calculator Slot2 start1/count4/payload228352; Filler Slot28 start5/count31/
payload2031616; Edge Slot29 start36/count1/payload65536. All stored payload
SHA256 values match flash. Calculator's exact payload hash matches before-test
backup. Both test payloads independently match their SD package images after
applying the declared pointer relocation. Filler entry0x103efff1/final pointer
0x103efffc; Edge entry0x103ffff1/final pointer0x103ffffc; both final markers77.
This verifies placement/program/readback, not CPU execution yet.
Restarted without reflashing: display/keyboard/radio/SD ready, settings150,
fault0/safe mode no. New passive42022, build/flash-edge-execution-acceptance.log.
Next human action is one Flash Edge Check launch; preserve all three pins until
execution and full-area rejection checked. Do not launch the large filler.

2026-11-18 final physical flash-page execution PASS:
User good confirms Flash Edge Check returned normally, no error/restart.
USB: PINNED-XIP/cache2, xip_address0x103f0000, entry_address0x103ffff1,
returned status0/app0; settings151 saved, Wi-Fi up before/after. Shell minimum
free5856 bytes, heap/free minimum24024. Combined with independent readback,
this proves relocated execution on the final page and marker read at the final
word0x103ffffc. Evidence: build/flash-edge-execution-acceptance.log, session42022.
Next full persistent-area rejection: Resource Check into empty Slot1 must report
NEEDS CONTIGUOUS FLASH SPACE, retaining Calculator2/Filler28/Edge29. No repeat
of earlier general pin/defrag suite; fixture cleanup remains pending.

2026-11-18 full persistent-area rejection PASS:
User good confirms NEEDS CONTIGUOUS FLASH SPACE, Slot1 remains EMPTY,
Calculator2/Filler28/Edge29 retained and no restart. USB Resource Check pin
slot0 result3/store5(no_space), elapsed57ms; minimum free shell stack5856,
heap/free minimum24024 unchanged. Evidence: build/flash-edge-execution-acceptance.log.
This is observed refusal/preserved listed pins; physical unchanged-byte proof
for this attempt is not claimed from the UI/log alone (host test checks it).
Next confirm Edge and Calculator execution, then remove only disposable pins
and packages. Passive42022 remains active; no host mutations this turn.

2026-11-18 post-full-area-refusal execution PASS:
User good confirms Edge normal immediate return plus Calculator arithmetic14
and F10 return. USB confirms both PINNED-XIP/cache2: Edge xip0x103f0000 /
entry0x103ffff1, Calculator xip0x101c0000 / entry0x101c0001. Both status0/app0,
settings152/153; Wi-Fi up before/after, shell minimum free5856/heap24024.
Evidence: build/flash-edge-execution-acceptance.log (passive42022).
Final-unit execution/full-area refusal acceptance is complete. Cleanup pending:
user asked to remove only Edge Slot29 and Filler Slot28, confirm EMPTY and retain
Calculator Slot2, then return launcher for hash-checked USB package cleanup.
No automatic flash removal or USB transfer initiated while waiting.

2026-11-18 edge fixtures cleaned up; App Storage naming correction installed:
User confirms Slot28/29 EMPTY and Calculator2 retained. Both SD fixtures were
separately downloaded/hash-verified to build/hardware-backups/2026-11-18-flash-edge/
filler-before-cleanup.capp and edge-before-cleanup.capp, then removed with exact
expected SHA through PFT1. No user data or Calculator package/pin removed.
User reported both disposable pins had been labelled OTHER APP. Root cause:
Launcher::pinned_app_name only searched current loaded launcher page. It now
uses29 compact ID/name/status queries resolved across0:/apps on pin-manager
open/refresh using existing bounded identity audit. Rendering/navigation use
cached results, no filesystem reads during painting. Missing, duplicate and
incomplete results are explicit, and no icon array or pin-format change added.
Host regression resolves last query from another folder without modifying page,
all29 names beyond page capacity, duplicate-ID refusal, incomplete scan and
removed-package stale-label clearing. Catalog/pins/compaction tests3/3 PASS.
Ordinary/storage Release builds pass stack/flash/memory gates. Storage
BIN1071096/libc50984; ordinary BIN1040496/libc51052 (+360 bytes flash each,
1448 bytes less libc headroom for compact cache/alignment). ARM frames:
resolve_names96, refresh_pin_slots176, audit_package1080, audit_directory656.
Installed/full-flash verification PASS for storage UF2
23C937CFDDDBCB02373C7BEE69CED9CAA6BEB66DCB7AAFCE90B82E32798962AF.
Boot devices ready, settings153, fault0/safe mode no. Controls Test ZIP E06ECE52,
27 manifest entries verified. New passive25690 (1800s),
build/pin-names-hardware-acceptance.log. User asked to inspect Calculator Slot2
from root and Diagnostics without repinning, plus Slot28/29 EMPTY; visual result
pending. Earlier final-unit/full-area acceptance stays complete.

2026-11-18 App Storage cross-folder naming physical PASS:
User good confirms Calculator named in Slot2 when App Storage opened from both
root and Diagnostics, disposable Slots28/29 EMPTY, no flicker or restart.
USB reports shell minimum free7944 bytes, heap/free minimum24024, keyboard2768,
maintenance2816. Evidence build/pin-names-hardware-acceptance.log (passive25690),
installed storage23C937CF. Final-unit/full-area acceptance and cleanup complete;
name-display regression also complete. No firmware/package mutation this turn.
User remains in App Storage; do not start USB file maintenance before leaving it.
Next separate work is controlled interruption/recovery route review; do not
repeat the accepted pin/refresh/defrag/edge sequences. Preserve Calculator Slot2.
