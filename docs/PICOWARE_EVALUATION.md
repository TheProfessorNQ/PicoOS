# Picoware Evaluation

Evaluation date: 2026-10-29

Upstream: <https://github.com/jblanked/Picoware>

Reviewed commit: `566d2e59982091e3ae90f7a7bb5fc644ecf162c0` (`main`,
2026-10-03). A shallow audit checkout is stored in the ignored
`.downloads/picoware-audit` directory. It is not currently a PicoOS build
dependency and no Picoware source has been copied into this project.

## What Picoware already provides

Picoware is a mature multi-device firmware with PicoCalc hardware support,
display/input/storage abstractions, navigation and GUI components, networking,
an app store, simulators, and several language runtimes.

Its current MicroPython firmware can launch the following content from an SD
card:

- MicroPython `.py` and `.mpy` applications;
- JavaScript `.js` scripts through the MJS interpreter;
- MMBasic `.bas` programs through an interpreter; and
- C source files through an integrated small C compiler.

The C compiler is more capable than a simple interpreter: it emits native
Cortex-M0+ or Cortex-M33 machine code and executes that code. In the current
Picoware integration, the SD card contains C source and compilation occurs on
the device at launch. The integration reserves a 32 KiB program area and
supports a subset of C and selected SDK/library functions. It does not provide
general C++ support or consume an externally cross-compiled application
package.

The separate Pico SDK C++ version of Picoware demonstrates useful native GUI,
hardware, and application code, but those applications are selected by source
and linked into the firmware target. Adding one requires rebuilding and
reflashing the UF2.

No Java virtual machine, `.java` application path, or Java bytecode loader was
found in the reviewed tree. Picoware does include JavaScript, which is unrelated
to the Java language despite the similar name. A different fork or release may
differ and should be identified before drawing a stronger conclusion.

## Fit with the PicoOS product contract

Picoware proves that useful SD-card programs and native code generation are
practical on this hardware. However, neither reviewed execution path exactly
matches the PicoOS goal:

1. Codex cross-compiles a normal C/C++ project on the development computer.
2. The resulting package contains native code, metadata, and an icon.
3. The package is copied to the SD card without rebuilding the shell.
4. The shell installs/loads it, executes it through a stable ABI, and returns to
   the launcher without reflashing.

PicoOS's `.capp` format, ABI, validator, icon data, XIP slot, and planned
launch trampoline therefore remain relevant. Picoware does not make that work
obsolete.

## Licensing boundary

Picoware is distributed under GPL-3.0. Copying or adapting its implementation
into a distributed PicoOS firmware would make GPL compatibility and source
distribution obligations part of this project's license decision. Ideas,
observed behavior, public hardware facts, and independently implemented
interfaces can be studied without treating the source tree as a drop-in
dependency. This is a project-planning note, not legal advice.

## Recommendation

Keep the current native Pico SDK architecture and use Picoware as a pinned
comparative reference for:

- validating PicoCalc hardware behavior;
- GUI/navigation and application-lifecycle ideas;
- studying its on-device native C compiler as a possible optional tool; and
- learning from its app-store, simulator, and recovery/update experience.

Do not fork Picoware wholesale unless the product direction changes to accept a
MicroPython-based shell and GPL-3.0 derivative. Do not import Picoware code until
the repository license is chosen explicitly. The first useful comparison after
physical bring-up is to run Picoware and PicoOS on the same device and
record display, keyboard, SD, and boot behavior.
