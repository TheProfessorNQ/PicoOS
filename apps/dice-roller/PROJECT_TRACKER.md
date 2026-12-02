# D&D Companion tracker

Last updated: 2026-12-02

## Current snapshot

- 2026-12-02 - D&D Companion 0.5.0 is in App Repo. Monster Manual opens 656 edition-specific SRD stat blocks. Next device check: open a familiar monster from the manual.

- 2026-12-02 - D&D Companion 0.4.1 adds an F1 edition filter shared by both article lists during the session. Standard package and host reader checks passed. Next device check: search for Bard Spell Slots in either edition.

- 2026-12-02 - D&D Companion 0.4.0 packages 4,202 audited 2014/2024 articles. Spell slots now use a two-page class table per edition. Next on the Calc: open the update from App Repo and browse a familiar class.

- D&D Companion 0.3.8 is built and package-validated. F1 through F6 each fill the expression and immediately roll one die. Six or more dice still share one representative animation. Next is transfer and the pending on-device timing check.

- D&D Companion 0.3.6 is the current packaged candidate. Bit sampling and large-roll checks passed on host. Next is transfer and the timed physical roll comparison.

- D&D Companion 0.3.5 supersedes the 0.3.4 candidate. Hidden dice skip color selection. Next is a USB-timed 5D20/20D20 device check; the original watchdog cause is unresolved.

- 0.3.4 built and validated, awaiting device installation. Recheck 5D20 and 20D20 together on the next connection. The 0.3.3 fault was an eight-second watchdog reset with the Companion fingerprint; the watchdog record does not capture the stalled instruction.

- 2026-11-25 D&D Companion 0.3.2 installed over /apps/dice-roller.capp. USB commit and independent device STAT matched the 3,581,156-byte release (SHA-256 b159a626b60aae09dda0d31b1e6ea7a7c3e6d9a3a104c0202a699b883cdcd86a). Feature Fit 0.1.1 on SD also matched its current package (92546248). All other existing local packages matched the November 24 beta bundle. Next: normal on-device use; the transfer did not test physical animation or article navigation.

- D&D Companion 0.3.2 adds a six-pose dice toss timed for 430 ms. Dice geometry is projected offline. During motion the app writes one indexed tile per visible die and polls input between frames. Larger pools preview six dice; all results are saved. Geometry checks, host roll/interrupt/redraw checks, package integrity and standard Pico 2 W stack checks passed. Next: morning transfer and on-device visual check.

- The 0.3.1 morning package now contains 4,298 articles. A local fixture audit found six 2014 equipment articles missing linked armor stats, the missing Races topic index, and raw class-progression markers. Corrected catalog joins and progression presentation, validated player-category index coverage and armor AC joins across both editions, decoded every page and revalidated the package. Hardware transfer remains deferred.

### 0.3.1 class articles and reader heading

Class entries now join traits, level features, equipment, available progression tables and spell lists from their own edition. The title and source stay visible while paging. Both editions of Bard have regression coverage. Built the standard package and captured the updated reader on the host. Next step is the morning install.

### 0.3.0 D&D Companion

The former Dice Roller package now opens to Dice Roller, References and
Bookmarked articles. Both reference lists search titles only. Bookmarks use
edition-specific stable IDs and a separate versioned private file. The D20
icon, UUID, installed filename and dice history format are unchanged. Two
package-scoped resources contain 4,297 articles including source notices.
Host checks exercised both sections from the app entry point, saved and
removed a bookmark across launches, searched titles, excluded body matches
and decoded every page. The standard hybrid device package passed validation
and stack checks. Next physical check: install over the old package, search
Fireball, bookmark one edition, reopen it from Bookmarked articles, and roll
a die. No device install or physical acceptance recorded for this build.

### 0.2.0 supersedes the initial candidate below

- [x] Replaced hand-sketched outlines/facets with projections of actual solids.
  Generator verifies face count, planarity, congruence, shared edges, Euler
  topology and a complete supporting face. Cube has three coherent visible
  square faces; D10 is a compact pentagonal trapezohedron resting on a kite face.
  D4/D8/D12/D20 were audited too; red D20/20 icon uses the same geometry.
- [x] F1 D20, F2 D6, F3 D8, F4 D10, F5 D12, F6 D4. D20 is unshifted.
- [x] COLOR preference: Ruby/Sapphire/Emerald/Amethyst/Amber/Slate with preview.
  First of each type uses the preference; subsequent dice of that side count
  independently choose from the other five. Schemes persist with each roll.
- [x] PCT returns1-100 from tens00-90 and units0-9; only double zero means100.
  User explicitly confirmed this interpretation. Both component dice are D10s
  for coloring, labeled TENS/UNITS for display. PCT works inside arithmetic.
- [x] `?` intercepted before Form/TextBox input, opens help and returns to the
  previous view without inserting a question mark or losing the roll draft.
- [x] Six scoped tests pass: app engine/actual UI, generated geometry/icon,
  headless simulator, shared controls, versioned settings and manifests.
  All100 percentile combinations, every selected/backup scheme, nonconsecutive
  repeated types, persistence and help interception are covered.
- [x] Actual-app rendered previews reviewed for all six shapes, PCT, color
  selection and the user's D20+D6+D6 example. Native package157404B validates.
- [x] 2026-11-24 installation: user requested transfer; launcher confirmed by
  screenshot. Package0.2.0 validated, uploaded to /apps/dice-roller.capp and
  hash-verified at157404B/CD74E3EBCD26FBD14DC7DE0EB8C5E5F42351CDE631E343477F3E327690DDECA9.
  Evidence: build/dice-roller-install-20261124.log. No firmware/controller flash.
- [ ] Interactive emulator capture review and physical acceptance
  remain pending. The previous
  capture timeout remains an unresolved test-tool limitation.

Current artifact: `outputs/Dice Roller 0.2.0 - 2026-11-24/dice-roller.capp`.
SHA256 `CD74E3EBCD26FBD14DC7DE0EB8C5E5F42351CDE631E343477F3E327690DDECA9`.
SRAM code76716/98304B, mutable+stack64904/98304B, no heap. Stack32768B;
entry13704 + largest helper1480 +8192 OS floor passes. Bounded parser recursion
review adds up to12*(expression248+atom184), plus pool136, staying below32KiB
with that OS allowance. No physical low-water observation claimed.

Intentional provisional data break: history schema2 adds preferred-color and
per-die color bytes. Schema1 is rejected with session-only status and preserved
untouched. No compatibility shim, silent reinterpretation or automatic deletion.
No dependency/ABI/firmware/controller/Plus change; generation uses the already
pinned build Python standard library and runtime uses only fixed vertex tables.

Immediate next: collect the grouped app check after installed0.2.0; combine the
original arithmetic/history checklist below with one visual check of the new
shapes, unshifted F1 D20, `?` preserving a draft, COLOR selection followed by
D20+D6+D6, and PCT's TENS/UNITS interpretation. Stop at the launcher and collect
one combined report. Do not install the historical0.1.0 artifact below.

### Historical 0.1.0 candidate (geometry subsequently rejected)

Dice Roller 0.1.0 is implemented and cross-built for standard Pico 2 W.
Native package: 143184 bytes, SHA256
`3C9F32CF1178C1586252F6144770C415F590463C8BCB089BAC87766AD22AFB26`.
Prepared artifact: `outputs/Dice Roller - 2026-11-24/dice-roller.capp`.
PicoCalc USB is absent (only COM1/6/7 enumerated); no installation or physical
validation occurred. No firmware/controller update is needed. Plus is deferred.

- [x] Case-insensitive dice and arithmetic parser, parentheses, unary signs,
  decimals, MAX/MIN/AVG pools and comma-separated arguments, standalone ADV/DIS.
- [x] Unbiased resident random source, bounded limits and visible failures;
  complete syntax validation before consuming entropy.
- [x] Bottom focused entry, six single-die fill hotkeys and visible buttons,
  partial updates, empty Backspace no-op, Escape navigation, F10 exit handling.
- [x] Red D20/20 icon; shaded D4/D6/D8/D10/D12/D20 graphics for up to six dice.
  Larger rolls show numbered values (36 fit at once); full detail preserves all
  64 values, die types, command and calculated result.
- [x] Twenty unique commands, latest outcome for each, MRU eviction, full saved
  detail on Enter, no reroll on inspection, main result/draft preserved.
- [x] Recoverable persistent journal with explicit LE encoding, integrity,
  schema and replay validation; corrupt history preserved and save errors shown.
- [x] Five focused host/headless suites pass, standard native hybrid package
  strictly validates and stack/memory checks pass.
- [x] Actual-app ABI screenshot harness reviewed for six shapes, mixed dice,
  20D20, history and scrolled full details; no clipping observed. Captures use
  deterministic fixture values and the shared resident font.
- [ ] Interactive Windows home-screen emulator review: launch succeeded, but
  Computer Use capture failed with FrameArrived/window capture timeout on the
  initial attempt and recovery retry. Session process closed. Headless tests and
  rendered ABI workflows do not substitute for this uncompleted human-like review.
- [ ] Install and complete the grouped physical check below.

## Verification

Tests: `calc_dice_roller_tests`, `picoos_sim_dice_roller`, `calc_ui_tests`,
`calc_versioned_settings_tests`, `calc_manifest_tests`: 5/5 pass.
Engine tests cover fractional arithmetic, mixed dice, twenty individual D20s,
aggregate semantics, ADV/DIS, invalid grammar/counts/sides/depth, division by
zero, numeric bounds, entropy errors/rejection, unique eviction and persistence
truncation/range checks. Actual entry-point tests cover keyboard shortcuts,
history reload/scroll without entropy, saved-roll inspection preserving the
current result, partial repaint, unchanged polls and storage failure reporting.

Package budgets: XIP code 69888 bytes; SRAM code 69664/98304 bytes;
mutable/stack 60784/98304 bytes (28016 static, zero heap, 32768 stack).
Stack report: entry 11880 + largest helper 1200 + OS allowance 8192 <= 32768.
Also reviewed bounded recursion beyond that floor: 12 levels at expression216 +
atom152 plus pool128/number64 frames, decode1200 and entry remain within budget
with the 8 KiB OS allowance. Hardware stack low-water is not yet measured.
No dependencies, ABI, firmware or board profile changed.

## Decisions

- User confirmed history means twenty distinct commands, ignoring case and
  spaces; each command retains its latest complete rolled outcome.
- A dice pool sums in arithmetic, but retains individual statistics for direct
  MAX/MIN/AVG aggregation. Parentheses alone preserve the pool; arithmetic and
  function results produce scalars. AVG is the actual rolled average.
- Keep the complete result in bounded app memory and private SD history. Use
  vector-style app drawing and the existing text/font/controls API; no bitmap
  assets or new runtime are needed beyond the embedded launcher icon.

## Immediate next task / one physical acceptance batch

When connected at the launcher, upload and hash-verify this app, then stop device
automation before asking the user to perform the following together:

1. Open Dice Roller; verify the red D20/20 launcher icon, bottom input focus,
   and F1-F6 filling the labeled die. Enter should show an appropriate shape,
   one face value and the same total. Verify the D12/D20 faces are readable.
2. Enter `1D6+3D4`, `(2D4+3D8)/2`, `ADV`, `DIS`, then `20D20`.
   Mixed totals must match shown faces; ADV/DIS choose max/min of two D20s;
   20D20 shows twenty values and a sum. F8 shows every die and the expression.
3. F7, arrows, Enter: inspect a saved complete result without rerolling. Escape
   returns through history to the original draft/result. Exit and reopen; history
   should persist. Empty-field Backspace must stay in the app; F10 should exit.

Stop at the launcher and report the group once. No other app, storage/network,
keyboard-controller, firmware-update or Plus acceptance is part of this batch.

## Session log

### 2026-11-24 — User-requested device installation

Confirmed launcher, validated the prepared0.2.0 package and uploaded it as a
personal root app. USB SHA256 verification matched the recorded candidate.
No existing Dice Roller package was present; no saved data or other app changed.
Physical app acceptance remains unreported. Standby checks remain separate.

### 2026-11-24 — Geometry, colors, PCT and help revision

User identified invalid cube/facet geometry and the D10's non-resting pose in
the initial preview. Superseded those drawings with validated convex-solid
projections, audited every standard type and regenerated the icon. Added the
requested unshifted D20 shortcut, persisted per-type color policy, standard PCT
(confirmed by user), and pre-editor question-mark help. Six focused tests,
standard native build/strict package/stack gates pass. Rendered previews are
included with0.2.0. No installation or physical acceptance claimed.

### 2026-11-24 — Initial implementation

Implemented the requested app and all associated build discovery, tests, icon,
documentation and prepared native package. Five scoped suites pass; package
integrity, SRAM/XIP and stack gates pass. Reviewed rendered actual-entry-point
screens and refined larger-roll values and D6/D12 faces. Interactive emulator
capture failed twice; no interactive/physical success claimed. USB absent;
app awaits installation. No firmware/controller or unrelated data changes.

### 2026-11-24 D&D Companion 0.3.1

Expanded edition-specific class articles and replaced the generic reader title. Host checks cover 2014 and 2024 Bard and all article pages. The next device transfer is deferred until morning.

### 2026-11-24 Companion player catalog audit

The 0.3.1 morning package now contains 4,298 articles. A local fixture audit found six 2014 equipment articles missing linked armor stats, the missing Races topic index, and raw class-progression markers. Corrected catalog joins and progression presentation, validated player-category index coverage and armor AC joins across both editions, decoded every page and revalidated the package. Hardware transfer remains deferred.

### 2026-11-24 Dice toss

D&D Companion 0.3.2 adds a six-pose dice toss timed for 430 ms. Dice geometry is projected offline. During motion the app writes one indexed tile per visible die and polls input between frames. Larger pools preview six dice; all results are saved. Geometry checks, host roll/interrupt/redraw checks, package integrity and standard Pico 2 W stack checks passed. Next: morning transfer and on-device visual check.

### 2026-11-25 Morning application transfer

D&D Companion 0.3.2 installed over /apps/dice-roller.capp. USB commit and independent device STAT matched the 3,581,156-byte release (SHA-256 b159a626b60aae09dda0d31b1e6ea7a7c3e6d9a3a104c0202a699b883cdcd86a). Feature Fit 0.1.1 on SD also matched its current package (92546248). All other existing local packages matched the November 24 beta bundle. Next: normal on-device use; the transfer did not test physical animation or article navigation.

### 2026-11-25 — D&D Companion large-roll watchdog

FAULT 6 APP P0 PC 00000000 STATUS 00000000 APP ID 839AE9B6 identifies the foreground watchdog and Companion. Source inspection found up to 39 separate hardware waits on an ordinary 20D20 roll before the main loop resumed, plus individual pixel writes for the edges of resting dice. Version 0.3.4 requests one hardware block per refill, samples faces and colors without modulo bias, honors F10 between blocks and reuses a single 3,200-byte tile for settled geometry. The deterministic test stream uses one block for 5D20 and two for 20D20. The real app entry path also passes 64D20, 64D1000, full history and interrupted-roll tests. Before/after 20D20 result, details and two toss poses match pixel-for-pixel. Standard SRAM/XIP package, integrity and stack checks passed. No Pico USB data port present; installation, hardware timing and confirmation of the field fix remain open.

### 2026-11-25 — Visible dice colors and watchdog evidence

Companion 0.3.5 limits color selection to dice with graphical output. An animated 20D20 needs twenty faces and five random colors. Its text-only path needs zero colors. Tests cover 5D20, 20D20 and 64D20, hidden dice, history and USB log timing fields. The standard native package and stack/strict integrity checks pass. The original reset is confirmed as a watchdog, but no measured duration identifies the cause. The 0.3.5 USB log separates time in hardware RNG fills, history processing and SD save, elapsed toss time, and settled drawing/presentation. No device attached for measurements.

### 2026-11-25 — D&D Companion bit sampling

Version 0.3.6 consumes packed hardware bits for all die sizes and visible colors. The roller preserves unused bits through rerolls within one session and recycles out-of-range values without modulo bias. All 65,536 sixteen-bit inputs were checked for each of eight representative choice counts. The UI regression confirms 96 separate D4 rolls need exactly one 192-bit block, with a second refill on roll 97. The animated 20D20 fixture used one refill and 64D20 used two. Standard host app tests, hybrid package validation and stack check passed. The Calc was disconnected; field timing and the original watchdog diagnosis remain open.

### 2026-11-25 — Representative animation for large dice pools

D&D Companion 0.3.7 animates individual dice through five. For six or more it counts physical dice across terms, selects the most numerous side count, and draws one centered 64-pixel die in the preferred color. Tied leaders give D20 priority when present, otherwise a single uniform selection applies throughout the toss. The app still saves every face and draws its original result view. Host tests passed for all agreed examples, repeated terms, percentile dice, a custom D7 and the exact enlarged D8 pixels across all six poses. The standard hybrid SRAM/XIP app built, passed its stack gate and passed strict package validation. The Calc's USB data port was absent. Next is transfer and hardware timing.

### 2026-11-25 — One-press die shortcuts

The six die keys and their matching buttons now roll once and leave the expression focused for editing or rerolling. Host UI tests passed for all six mappings, activation from Help, a focused die button, Enter reroll and editing after a shortcut. The standard Pico 2 W package passed validation and its stack check. The Pico USB port was absent, so installation remains pending.

### 2026-12-02 - D&D Companion reference review

Combined 110 spell-slot column records into 14 class tables and redirected existing bookmarks. Corrected third-level slot counts in five SRD 5.1 class progressions, mislabeled class and rules articles, fraction rendering, flattened tables, weapon properties, and the missing 2024 Greater Invisibility effect. Catalog-wide checks cover duplicate labels, numeric-only titles and fixture placeholders. The host reader decoded every page and rendered a Bard table. Standard Pico 2 W package and stack checks passed. Signed update published to App Repo at 2b6e664. Physical acceptance remains pending.

### 2026-12-02 - D&D Companion edition filtering and rule corrections

F1 cycles Both / 2014 / 2024 with the current title query. Corrected misleading generated creature attacks, legendary action costs, spell targets and material-consumption labels. Restored the 2014 Grappler pin rule from SRD 5.1. Host checks decoded all pages, exercised switching editions with a typed query and opening filtered bookmarks, and verified Cat, Augury and Grappler regressions. Standard Pico 2 W build and stack checks passed. Full independent editorial verification of every rule remains open.

### 2026-12-02 - Monster Manual

The home menu now opens a creature-only view of the existing catalog, sharing edition selection, article identities and bookmarks. Reformatted combat statistics and grouped traits and actions. Verified all 1,933 action descriptions and 858 trait descriptions against the archived fixture text. Host navigation, search, edition filtering, bookmark and page decoding checks passed. Inspected the rendered 2024 Aboleth and built the standard Pico 2 W package. Published signed app 0.5.0 to App Repo (020e71a). Physical device use pending.
