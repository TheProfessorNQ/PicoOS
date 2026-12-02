# D&D Companion

Version 0.5.0 for the standard Pico 2 W. Install `dice-roller.capp` over the
old file at the same SD location. The launcher displays D&D Companion with
the original D20 icon. Its application ID, dice history and color preference
carry over.

The home menu opens Dice Roller, References, Bookmarked articles or Monster Manual. In each
article list, type any part of a title and press Enter. Search ignores case.
F1 cycles through both editions, 2014, and 2024. The selection applies to
all three article lists until you exit the app.
Use Up/Down and Enter to open a result, F2/F3 to page through matches, and Tab
to edit the query. An empty query shows the entire list. Inside an article,
the arrows turn pages and F4 adds or removes its bookmark. Escape returns to
the previous view. Up to 256 bookmarks persist in private app storage.

Monster Manual contains the 325 creature stat blocks from the 2014 SRD fixtures
and 331 from the 2024 fixtures. Search by creature name and use F1 to pick an
edition. Each entry opens with combat statistics and groups its traits, actions,
reactions and legendary options where applicable. Creature bookmarks also appear
in Bookmarked articles.

Class articles include available traits, features by level, spellcasting and subclass information for their edition. Search for **Bard Spell Slots**, for example, to see its full slot progression with character-class levels down the left and spell levels across the top. Bookmarks for individual spell-level columns open the combined table for the same class and edition. Other progressions have searchable names such as **Wild Shape Uses by Druid Level**. Article titles remain visible while paging.

The two immutable resources hold the title index and individually compressed
pages. This release uses the archived Open5e SRD 5.1 and 5.2 fixtures for the
2014 and 2024 rules respectively. Search for **Attribution and sources** or
**Creative Commons Attribution 4.0** to read the credits and license offline.
The acquisition folder also contains third-party books for future editions
of the library. To regenerate the two resources, run
`python apps/dice-roller/tools/build_articles.py` from the repository with
`outputs/5e-reference-sources` present.

## Dice Roller

Up to five dice animate together. For six or more, one large die represents the most common die type across the whole expression. A D20 wins a tie for first. Other ties are resolved randomly with equal odds for each leading type. Every face is saved and available in Details. Arithmetic-only expressions display immediately.
 Type in the
focused field at the bottom and press Enter. Enter rolls the expression again;
editing and invalid input preserve the field for correction.

| Control | Action |
|---|---|
| F1 / F2 / F3 | Roll 1D20 / 1D6 / 1D8 |
| F4 / F5 / F6 | Roll 1D10 / 1D12 / 1D4 |
| F7 | Browse the last 20 unique commands |
| F8 | Full details of the current roll |
| F9 or ? | Examples, syntax and controls; ? is intercepted before editing |
| COLOR button | Preview and save the preferred scheme; Alt+Tab reaches it from the field |
| Tab, Enter | Select and activate visible buttons |
| Escape | Return from details/history/help; return from dice entry to the Companion menu |
| Backspace | Edit text only, including a no-op when empty |
| F10 | Resident global exit |

F6-F9 use the keyboard's green function-key labels (sticky Shift supported).
Each die shortcut or matching button rolls once and leaves its expression in
the focused field. Edit it or press Enter to roll again. D100 and other dice can
be entered directly. The red launcher icon is a D20 with 20 on its front face.

Examples: `1D6+3D4`, `3D20`, `(2D4+3D8)/2`, `MAX(2D20)`, `MIN(3D6)`,
`AVG(3D8)`, `ADV`, `DIS`, `ADV+5`. All commands are case insensitive.
`PCT` rolls percentile dice and also works in expressions such as `PCT+5`.

- Standard arithmetic precedence for `+ - * /`, parentheses, unary signs and
  decimal literals. Division produces a fractional result without integer
  truncation. Display rounds to six decimal places; calculations retain doubles.
- `D20` means `1D20`. Dice counts are integers 1-64; sides are integers 2-1000.
  A complete expression can roll at most 64 dice, contain 127 characters, and
  nest at most 12 parser levels. Literal magnitude is at most one billion;
  arithmetic results are limited to one trillion in magnitude.
- `MAX`, `MIN`, `AVG` operate on individual faces of direct dice pools, including
  parenthesized pools. Comma-separated arguments can mix pools and numbers.
  Arithmetic reduces a pool to its sum first: `MAX(2D6+3,8)` compares the modified
  total against 8. `AVG` is the average of actual rolls, not theoretical odds.
- Standalone `ADV` and `DIS` roll two D20s, taking the highest or lowest value.
  Both raw faces remain visible. These tokens can also be used in arithmetic.
- `PCT` rolls two physical D10s, labeled TENS (00-90) and UNITS (0-9).
  Zero tens stays zero; only 00 + 0 becomes 100. This gives 1-100, as confirmed
  by the user and specified in the [official D&D rules](https://www.dndbeyond.com/sources/dnd/basic-rules-2014/introduction).
- COLOR offers Ruby, Sapphire, Emerald, Amethyst, Amber and Slate. The first die
  of each side count uses the chosen scheme; each later die of that type draws
  uniformly from the other five among the individual dice drawn on screen.
  The large representative die uses the chosen scheme. Thus D20+D6+D6 uses the chosen color twice,
  then a backup color. Both percentile dice are physically D10s, so their colors
  differ. Random color assignment occurs after numeric evaluation and is stored
  with the result; painting and history inspection consume no randomness.
- Up to six dice use shaded polyhedral drawings. Larger rolls display numbered
  individual values (up to 36 on the main screen, so all twenty for `20D20`).
  F8 provides a scrollable complete expression, total and every die with its
  side count and term position. All 64 dice remain available without truncation.
- History lists command and total, newest first. Equality ignores letter case
  and whitespace. Repeating a command replaces its previous result and moves it
  to the front. Selecting a record and pressing Enter displays its original
  dice without consuming entropy, rerolling, or changing the main-screen draft.

Geometry is generated from actual convex tetrahedron, cube, octahedron,
pentagonal trapezohedron, dodecahedron and icosahedron vertices. The generator
checks planar/congruent faces, topology, edge sharing and a whole supporting
face. Result faces are horizontal, except the base-supported tetrahedron's
tip-reading mark. Only real face boundaries are outlined; polygon triangulation
does not introduce fake facets. The D10 uses compact congruent kite faces and
rests on one face rather than an apex. Nonstandard dice get neutral numeric
tokens, not a misleading D20 drawing. The launcher icon is generated from the
same D20 geometry in red with 20 on the upper face.

Run `.deps/python-build/python.exe apps/dice-roller/tools/generate_geometry.py`
to regenerate the app-linked projected vertices and icon, or add `--check` to
verify them without writing. This uses only the existing build interpreter and
its standard library, adding no runtime or build dependency.

History persists in the app-private `history.pset` using the existing recoverable
file replacement and PSET integrity envelope. Schema 2 explicitly encodes the
preferred scheme and count bytes, then each command length/ASCII bytes, dice
count and little-endian 16-bit faces plus a color byte per die. Reload replays
the expression using those recorded faces, checking
the grammar, quantity, face ranges, duplicates and exact input length before
accepting the journal. Totals, side counts and term positions are reconstructed;
percentile roles are reconstructed too. Native structs or floating-point
representations are never stored. Schema 1 is intentionally incompatible under
the repository's pre-final policy and is rejected without overwriting it. Invalid or
incompatible history is preserved untouched and the UI explains session-only
operation. Failed writes retain rolls in the current session and report failure.

Faces and colors share 24-byte blocks from the resident secure-random service.
Each refill gives PicoOS a chance to handle F10. An interrupted roll leaves the
previous result and history intact. D4 takes exactly two bits. A D20 starts with five bits, and a choice among five colors starts with three. Out-of-range samples retain their remaining possibilities and draw more bits until an unbiased result is available, subject to the retry limit. Unused bits carry over between rolls while Dice Roller stays open. Syntax validation precedes entropy consumption. The app uses no heap,
PSRAM, new dependency, ABI change or firmware modification. Its 32 KiB stack
includes an explicit allowance for bounded parser recursion and OS calls.

Validation and the one grouped physical checklist are in
[PROJECT_TRACKER.md](PROJECT_TRACKER.md). Screen captures generated from the
actual entry point use deterministic test entropy, not a claim about live rolls.
