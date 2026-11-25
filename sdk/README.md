# Application SDK

Public C ABI declarations and CMake integration for separately compiled PicoOS
applications. `include/calc/api.h` is valid C11, uses fixed-width public fields,
and is the only boundary shared by the shell and C++ applications. See
`docs/APP_ABI.md` for lifecycle, compatibility, and ownership rules.

The C++ convenience layer remains allocation-free and app-linked:

- `calc/cpp.hpp` provides Canvas, capability checks, fixed text editing,
  network/export helpers, and ABI 0.13's streamed `Document` wrapper;
- `calc/font5x7.hpp` and `calc/font_symbols.hpp` provide ABI 0.10 UTF-8
  decoding, resident bitmaps, and the named extended-character catalog;
- `calc/files.hpp` and `calc/versioned_settings.hpp` provide scoped persistent
  storage helpers;
- `calc/ui.hpp` provides common control properties, basic controls, and bounded
  keyboard focus management.
- `calc/pdf.hpp`, `calc/postscript.hpp`, `calc/pcl5.hpp`,
  `calc/plain_text.hpp`, `calc/printer.hpp`, `calc/network_discovery.hpp`, and
  `calc/print_job.hpp` implement the four bounded renderers and printing
  foundation documented in `docs/PRINTING.md`.

See `docs/UI_CONTROLS.md` and `apps/controls` for the controls API and complete
simulator/device example.
