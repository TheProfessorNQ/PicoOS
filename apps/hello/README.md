# Hello

The first separately compiled native PicoOS application. The same C++ source is
loaded as a DLL by the Windows simulator and cross-compiled into a real RP2350
device `.capp`. It verifies ABI negotiation, drawing, input polling, logging,
automated headless execution, and clean return to the launcher.

`scripts/apps.ps1` also compiles this source as RP2350 Arm Secure code, links it
at the provisional managed XIP/SRAM addresses, embeds `assets/icon.picon`, and
produces a strictly validated device package under `build/apps-pico2w/packages`.
