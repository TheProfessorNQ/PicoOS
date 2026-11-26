# Calculator 0.9.0

A TI-84 Plus CE-inspired scientific calculator for PicoOS, with unrestricted
variable names, a typing-first home screen, six Cartesian graph functions,
tables, trace, graph analysis, numeric solving, editable lists and matrices,
complex arithmetic, descriptive statistics, distributions, and vectors.
This is a substantial feature candidate, not a claim of complete TI parity or
PicoCalc hardware validation. The pre-final compatibility rule remains active.

## Everyday operation

`RAND()` returns a random real number with `0 <= result < 1`.
`RANDINT(min,max)` returns a uniformly selected integer including both bounds;
for example, `RANDINT(1,6)` rolls a die and `RANDINT(-10,10)` includes negative
numbers. Bounds must be whole, real numbers between -9007199254740991 and
9007199254740991, with min <= max. Equal bounds return that number. Invalid
bounds report RANGE ERROR; lists, strings and complex bounds report TYPE ERROR.
Both functions are available in Math, Prob and CATALOG. Math K inserts RAND();
Math L inserts RANDINT(. Prob shortcuts8/9 select them. Existing shortcuts stay
unchanged. Each evaluation draws again, including recall/Enter and graph/table
evaluation; ANS and assigned variables retain the already evaluated value.
The app uses the resident random service, returning RANDOM SOURCE UNAVAILABLE
if it fails rather than substituting a fixed sequence. Integer sampling rejects
biased residues; it does not simply scale/round a floating-point draw.

Type an expression and press Enter. Left/Right edits; Up/Down recalls the eight
most recent expressions. Errors keep the entry available for correction.
Home (Shift+Tab) and End (Shift+Del) move to the start/end of the input line;
Ctrl+Left/Right do the same. Shift+Left/Right selects text character by character.
Type to replace a selection, or use Delete or Backspace to remove it. Plain Delete
removes the next character, while Backspace removes the previous character.
Home never opens a menu or changes page. Break (Shift+Esc) is distinct from
Escape and currently has no Calculator action; Escape remains back/cancel.
At evaluation, unmatched opening `(`, `[` and `{` may close at the end of the
expression, from the innermost group outward. For example, `MEAN({6,2,5`
evaluates as `MEAN({6,2,5})` (13/3); both braces and square brackets support lists.
This also applies to list cells, graph functions and expression-valued fields.
History retains what was typed. Explicit mismatches, missing operands/trailing
commas and unterminated strings still fail; no missing syntax is inserted in
the middle of an expression. Existing nesting limits still apply.
Enter on an empty home line opens **Answer Details**, a scrollable DataGrid
showing the complete last answer, including long lists and matrices. Numeric
details show up to 14 significant digits; a complex answer has real then
imaginary components in successive rows. Long UTF-8 strings wrap into rows.

| Home shortcut | Action |
|---|---|
| F1 / Tab | Math and command menus |
| F2 | Trigonometry menu |
| F3 | Statistics menu |
| F4 | Named variable browser |
| F5 | Y= graph workspace |
| F6 | Mode and display settings |
| F7 | List editor |
| F8 | Insert ANS |
| F9 | Clear entry; on an empty entry, clear history |
| F10 | Resident global exit |

Menus have Math, Trig, Stat, Vars, List, Matr, Cplx, and Prob categories.
Left/Right or Tab changes category; Up/Down selects; Enter inserts or opens;
Each category assigns fixed shortcuts in order `1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ`.
The label stays with its function while scrolling, and its key works even when
that function is offscreen. Letters accept either case. For example, Math `0`
inserts LN and Math `A` inserts EXP. Math > CATALOG lists commands alphabetically;
typing a letter jumps to that section. Labels show argument order.
Math also exposes the matrix editor and numeric solver.

Forms use native TextBox, CheckBox, ComboBox, Button, and Form controls. Focused
fields accept typing immediately. Enter advances fields, Tab moves focus,
and Enter activates a focused button. F1–F6 also activate the six visible
buttons in reading order. F9 clears the focused text field (except Graph/Trace,
where F9 fits Y). Escape cancels the current form or goes back. Physical
Backspace only edits; an empty field never turns it into navigation.
Alt+Tab moves to the previous control; Alt may be tapped first. Space toggles
a focused checkbox. Ordinary forms use shared automatic partial painting;
graph pans/traces repaint their plot area without clearing the page.

## Variables and lists

`radius=12`, `loads=[3,5,7]`, `note="inspection"`, `z=3+4i`, and
`M=[[1,2],[3,4]]` create ordinary named variables. Up to 48 names are available,
with 1–24 ASCII letters, digits, or underscores; the first character is a
letter or underscore. Names are case-insensitive. `ANS`, `PI`, `EULER`, and `i`
are reserved. Both bracket and brace list literals work. A list has 1–32 real
elements; a string has at most 96 UTF-8 bytes; a matrix is at most 5×5 real
elements. Lists cannot contain nested values except the explicit matrix syntax.

In F4, Enter pastes the selected variable's name. Two consecutive F9 presses
delete that variable. To examine its full value, evaluate the pasted name and
press Enter again for Answer Details.

The list editor is the shared SDK **DataGrid**. F8 opens six named-column
fields; choose arbitrary names such as `lengths` and `loads`. Apply returns
to the list editor. New names start empty. Typing replaces a cell, Enter saves
and advances, arrows move, Tab moves to the next list, F1–F6 jumps to a column,
and F9 removes a cell and shifts following values up. Append at the first
empty row; holes are rejected. Cells accept expressions such as `1/8` or
`radius+2`. Escape first cancels an active draft, then returns home. A scalar,
string, complex value, or matrix cannot accidentally be overwritten by selecting
its name as a list column.

List arithmetic broadcasts scalars (`loads*2`) and pairs equal-length vectors
elementwise. `loads(2)` or `GET(loads,2)` reads a one-based element.
`SEQ(start,step,count)`, `APPEND(list,value/list)`, `CUMSUM(list)`, `DIFF(list)`,
`PRODUCT(list)`, `SORTA`, `SORTD`, `SUM`, `SUMSQ`, `MIN`, `MAX`, `MEAN`,
`MEDIAN`, `STDDEV`, `PSTDDEV`, and `LENGTH` provide list operations.

`CROSS({1,0,0},{0,1,0})` returns `[0,0,1]`. `DOT(a,b)` is the dot product,
`NORM(a)` is Euclidean magnitude (the requested combined SQRT/SUMSQ operation),
and `UNIT(a)` normalizes a nonzero vector. NORM and UNIT scale components first
to avoid unnecessary intermediate overflow/underflow.

## Graphing and solving

F5 opens six focused Y= fields with enable checkboxes and matching curve colors.
Enter advances to the next expression; the Graph button draws enabled curves.
Functions use local `X`; plotting, tracing, tables, and analysis never change a
saved variable named X or ANS. Real trigonometry uses the active angle mode.

Graph provides visible Y=, Window, Zoom +, Zoom −, Trace, and Table buttons.
Arrows pan; F7 opens graph calculations and F9 fits the Y range. Window has
X/Y minima/maxima, table start/step, and Standard, Trig, Square, and Fit Y
presets. Entries accept expressions, including `-2PI`. Invalid bounds retain
the form for correction. Graph styles include axes, grid, connected points,
and scatter. Curves, enable flags, window, table setup, and styles persist.

Trace accepts a typed X coordinate with Enter. Left/Right moves by one plot
sample; Up/Down selects a function. It displays the function number, X, Y,
and an on-plot crosshair. Table uses a horizontally/vertically scrolling
DataGrid with X and Y1–Y6, 1,000 rows from the chosen start and nonzero step.
Disabled or empty functions show a dash; domain errors appear in their cells.

Graph Calculations provides value, bracketed zero, minimum, maximum,
intersection, derivative, and definite integral. Choose a function and
operation, enter X/lower and upper bounds, and choose Calculate. Intersection
also takes the other Y function number. Zero and intersection require a
sign-changing bracket; minima/maxima require a bracket isolating one turning
point. The result is a numerical estimate. To Ans explicitly publishes it.

The numeric solver takes `0 = f(X)` plus lower/upper bounds. For an equation
`left=right`, enter `left-(right)`. For example `X^2-2` with bounds 0 and 2
finds sqrt(2). It uses the same bounded bracket solver. This is not symbolic
algebra. Zero/intersection/extremum results report X, which also becomes the
trace position; value/derivative/integral results report the calculated value.

See [graphing implementation and limits](../../docs/CALCULATOR_GRAPHING.md).

## Statistics and probability

Future regression types and acceptance work are tracked in the
[Calculator project tracker](PROJECT_TRACKER.md#regression-functions).

Statistics accepts arbitrary X and Y list names. 1-Var shows n, sum, mean,
sample/population standard deviations, minimum, quartiles, median, and maximum.
LinReg displays `y=aX+b`, a, b, r, r², and n. Scatter displays the selected
paired lists, including constant-valued data. Fit → Y1 stores the linear fit
as Y1, enables it, disables other curves without deleting them, adds scatter,
and fits the view. The selected lists also become the first two editor columns.
`LINREG(x,y)` returns `[slope,intercept,r-squared]` in an expression.

The Prob menu supplies `NORMALPDF(x[,mean,sd])`, `NORMALCDF(x[,mean,sd])`,
`INVNORM(p[,mean,sd])`, `BINOMPDF(n,p,k)`, `BINOMCDF(n,p,k)`,
`POISSONPDF(mean,k)`, and `POISSONCDF(mean,k)`. **NORMALCDF is a left-tail CDF**,
not TI's lower/upper-bound signature. An interval probability is
`NORMALCDF(upper)-NORMALCDF(lower)` for a standard normal distribution.
Normal defaults are mean 0, standard deviation 1. Discrete CDFs include k.
Binomial n is an integer 0–1,000; Poisson mean is 0–1,000 and k at most 10,000.
INVNORM requires 0<p<1. Invalid domains report errors rather than infinities.

## Matrices, complex numbers, and other math

Matrix Editor opens an existing named matrix or creates a zero matrix from
rows/columns. Identity creates a new square identity matrix. It never silently
replaces an existing variable. Cells use the same inline DataGrid workflow and
atomic save policy as lists. Matrix arithmetic includes +, −, multiplication,
scalar multiplication/division, and integer powers from −32 through 32.
Negative powers require an invertible square matrix.

Use `DET(M)`, `INV(M)`, `RREF(M)`, `TRANSPOSE(M)`, `ROWS(M)`, `COLS(M)`,
`IDENTITY(n)`, `MAT(rows,cols,list)`, and `M(row,column)`/`GET(M,row,column)`.
Matrices use row-major storage. RREF accepts an augmented rectangular matrix;
`RREF([[1,2,5],[3,4,11]])` solves the two-equation example.

Explicit `i` is available in either result mode: `(1+2i)*(3-4i)` gives `11+2i`.
Mode's complex-results checkbox permits results such as `SQRT(-9)` and
fractional powers of negative real numbers. Operations include +, −, ×, ÷,
principal powers, SQRT, LN, LOG, EXP, SIN, COS, ABS/NORM, RE, IM, CONJ, ARG,
COMPLEX(real,imag), and POLAR(radius,angle). Analytic complex SIN/COS use
radians; ARG and POLAR use the real angle mode. Other complex functions are
not implied by the real-function catalog and return type errors.

Real math includes ordinary and implicit multiplication (`2PI`, `2(3+4)`),
powers, postfix factorial/percent, ROOT, SQRT, ABS, LOG, LN, EXP, FLOOR, CEIL,
TRUNC, ROUND(value[,places]), SIGN, MOD, GCD, LCM, NCR, NPR, SIN/COS/TAN,
ASIN/ACOS/ATAN, ATAN2(y,x), SINH/COSH/TANH, RAD, and DEG.
Strings support + concatenation, LENGTH, INSTRING(text,find[,start]), and
SUB(text,start,length), with character-based one-based positions.

Mode > Display selects Normal, Scientific, or Engineering notation and 1–14
significant digits (12 by default). Home uses this policy; the table also uses
it. Inputs, stored values, and calculations retain binary64 precision. Answer
Details intentionally shows up to 14 digits independently of the chosen policy.

## Persistence, recovery, and development

Every accepted evaluation/list/matrix edit and variable deletion writes the
complete shared record atomically **before** committing live values. Failed
writes leave the previous values intact and preserve editable drafts. Data is
on SD through the shared-files ABI, not in unmanaged app flash. Another app can
read the typed [CVAR v3 record](../../docs/CALCULATOR_VARIABLES.md). Angle,
complex mode, display policy, graph state, and list-column choices are private
PSET schema 3 preferences. A preference-save failure is reported as session-only.

Older CVAR v1/v2 files are deliberately incompatible. A failed launch read
preserves the original file and disables shared writes. Home F9, then F9 again,
backs it up as `variables-recovery.cvar` before starting a new empty store.
An existing recovery copy is never overwritten; move it out first if a second
recovery is needed. Old PSET data is ignored, not reinterpreted.

The app uses format-0.4 XIP-only packaging, a 24 KiB stack, and no PSRAM.
Device transcendental math comes from newlib libm in the already pinned Arm
toolchain; there is no new download, Python runtime, or OS ABI change. Parser
depth and temporary storage are bounded to 16. Ordinary finite values have
absolute magnitude below 1e100; all arithmetic is approximate binary64.
Singular/ill-conditioned matrices, invalid domains, and exhausted limits fail
explicitly. Graph sampling and numerical calculus cannot guarantee finding
every narrow feature, pole, multiple root, or oscillation.

Source organization: `calculator_engine.hpp` owns types, parser, operations,
formatting, and CVAR; `graph_model.hpp` owns numerical algorithms;
`workspace_model.hpp` owns settings encoding; `workbench.hpp` owns focused forms
and graph/statistics/matrix screens; `main.cpp` owns home/history/catalog/list
integration. Add an operation to the engine, its menu/catalog entry, and its
independent numerical tests. No OS ABI change is needed for ordinary functions.

Deliberate omissions include TI-BASIC, symbolic CAS, exact fractions/surds,
parametric/polar/sequence graphs and inferential hypothesis tests. Additional
regression types are currently absent but planned in the app tracker.
TI familiarity guides organization rather than implying every TI
command or signature. Physical timing, stack high-water, keyboard feel, and
SD-failure behavior still need integrated PicoCalc testing on each module.

Reference: Texas Instruments' official [TI-84 Plus CE guidebooks](https://education.ti.com/en/guidebook/details/en/3BBF042421644CE2AF713484B03A8B11/ti-84-plus-ce)
and [eGuide](https://education.ti.com/html/webhelp/EG_TI84PlusCE/UK/content/home_84plusce_v5.7.HTML).
Verification and screenshots: [overhaul proof](../../proofs/CALCULATOR_OVERHAUL_2026-11-14.md).
