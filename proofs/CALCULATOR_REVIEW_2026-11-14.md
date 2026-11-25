# Calculator 0.7.1 review

This review prioritized correctness and portable-device reliability before more
TI-style features. It does not establish TI-84 Plus CE parity or hardware readiness.

## Fixed behavior

- Square roots normalize by powers of four before Newton iteration. Independent
  binary64 reference comparisons cover 1e-98 through 1e98 at 1e-13 relative error.
- Inverse tangent applies both reciprocal and quarter-pi reduction. Reference
  comparisons cover both sides of 1, negative values, and larger arguments.
- NORM and UNIT scale components before squaring; large magnitudes and tiny
  vectors no longer fail because of avoidable intermediate range problems.
- Home keeps an erroneous expression editable. Parentheses preserve the actual
  evaluation error instead of converting it to SYNTAX ERROR.
- Graphs display their bounds, report no visible samples, and reject pan/zoom
  steps that collapse the window or exceed its numeric limits. A formula with
  a domain outside the default window can still open. Sampling remains a
  heuristic; it does not find every narrow feature or discontinuity.
- The automated app path edits L3 through DataGrid TEXT/Enter events, checks
  expression evaluation and row advancement, renders the grid, then plots Y1.

## Device stack review

The pinned Arm GNU 15.2.rel1 compiler was run on `main.cpp` with the device
Release flags plus `-fstack-usage`. The initial review build reported a
25,024-byte `calc_main` frame, already exceeding the reserved 24,576-byte stack.
`deserialize` also used a 20,408-byte frame. A Windows host test would not
expose that device-stack mismatch.

The implementation now resets State in place, reloads test data without a
second State, validates CVAR using entry descriptors before committing, and
keeps recursive parser Values in a bounded workspace. Evaluation entry points
are noinline so their workspace does not inflate the long-lived UI frame.

Final measured Release frames:

| Function | Bytes |
|---|---:|
| calc_main | 5,400 |
| evaluate | 6,016 |
| evaluate_expression | 5,992 |
| evaluate_expression_with_variable | 6,360 |
| deserialize | 904 |
| Parser::expression | 128 |
| Parser::unary | 80 |
| Parser::primary | 176 |
| Parser::combine | 832 |
| Parser::function | 568 |

The parser permits 16 active expression levels and 16 simultaneous temporary
Values. Nesting and workspace exhaustion return EXPRESSION TOO COMPLEX.
The main frame, largest evaluation frame, and 16 recursive parser levels sum
to 17,904 bytes before leaf/helper frames. These compiler measurements inform
the stack budget; they are not a device stack high-water measurement. Repeat
this audit when adding parser locals, changing optimization, or changing the
variable representation. Integrated runtime validation remains pending on both
standard Pico 2 W and Pico Plus 2 W.

To reproduce the measurements from the repository root:

```powershell
$CalculatorCompiler = '.\.deps\arm-gnu-toolchain-15.2.rel1-mingw-w64-x86_64-arm-none-eabi\bin\arm-none-eabi-g++.exe'
$CalculatorFlags = @(
    '-O3', '-DNDEBUG', '-std=c++20', '-mcpu=cortex-m33', '-mthumb',
    '-march=armv8-m.main+fp+dsp', '-mcmse', '-mfloat-abi=softfp',
    '-ffreestanding', '-ffunction-sections', '-fdata-sections',
    '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics',
    '-fno-use-cxa-atexit', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables',
    '-Wall', '-Wextra', '-Wpedantic', '-Werror', '-fstack-usage'
)
& $CalculatorCompiler @CalculatorFlags -I sdk/include -c apps/calculator/src/main.cpp -o build/apps-pico2w/calculator-stack-review.o
Get-Content build/apps-pico2w/calculator-stack-review.su
```

## Verification and remaining work

- All 95 Release host/simulator tests passed. New tests cover reference math,
  parser nesting and workspace limits, graph window/type/domain behavior,
  full variable tables, and late malformed CVAR entries without partial state
  replacement. The simulator app test covers persistence, DataGrid, and plotting.
- All 22 portable packages validated. Calculator is 221,208 bytes, with 88,040
  SRAM code bytes and 88,936 bytes of mutable SRAM/heap/stack, each below its
  98,304-byte SRAM profile limit. It includes the alternate XIP image.
- SD bundle and portable Windows emulator were refreshed. The graph screenshot
  is `outputs/screenshots/calculator-0.7.1-graph.png`.
- No OS/ABI or firmware source changed. Existing firmware artifacts were reused
  in the SD bundle; neither compute-module firmware was rebuilt in this review.

Next, complete Window, Trace, and Table so one graph is useful for numeric work;
then add multiple functions. Named-list selection in the editor and statistics
screens should follow, since arbitrary named lists already exist in the engine.
Continue numerical auditing (especially statistics, cancellation, and extreme
trigonometric inputs) and transactional SD-failure behavior before a community
release. Complex numbers, matrices, distributions, equation solvers, graph
analysis, and statistical plots remain future scope.
