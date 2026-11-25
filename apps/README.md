# Applications

First-party and example Calc applications live here. Each source directory
contains its manifest, icon source, C/C++ source, and host build definition.
CMake discovers these directories automatically; the device build expects the
conventional `src/main.cpp`, `assets/icon.picon`, and `app.toml` paths.

Create a new application with `..\scripts\new-app.ps1`. `hello/` is the minimal
ABI example; the other current directories are focused conformance apps.
`controls/` is the interactive reference for the app-linked UI toolkit.
`notepad/` is the first end-user application and demonstrates multiline editing
plus atomic SD-backed document persistence.
`calculator/` adds arithmetic, scalar variables, lists, and the first documented
ABI 0.7 shared-data publisher.
`dice-roller/` adds polyhedral dice, arithmetic and aggregate expressions,
advantage/disadvantage, individual outcomes and a persistent 20-command journal.
`thermal-adjust/` is a production-style dimensional-metrology worksheet with
sticky settings, per-entry unit suffixes, explicit UUT/instrument CTEs, and
simulator-reviewed 20 °C correction output.
`grinding-tracker/` stores dimensioned or drawn fixture blocks, measured profile
points, best-fit-plane theoretical points, grinder dial readings, and the
resulting averaged grind target.
`gage-worksheet/` uses one focus-first feature form to turn ID/OD round or
width/length slot features into a STAB/GO-NO-GO nominal worksheet, accepts
spreadsheet-style split actuals with pass/fail indicators, and exports a retained
local CSV through the optional OS-owned network service.
`network-export/` is the ABI 0.9 conformance app for exporting a completed
private file through the OS-owned destination picker and asynchronous job API.
`tcp-terminal/` is a raw TCP troubleshooting client using the ABI 0.12 stream
and ABI 0.16 input. F1 configures a
persisted peer and CRLF/CR/LF framing without connecting, F2 explicitly
connects or disconnects, and its direction-marked transcript makes line-ending
bytes visible.
`pdf-maker/` is the ABI 0.13 document-service reference. Its focus-first button
creates a streamed inspection-style PDF containing PicoOS lowercase, GD&T,
metrology, Greek, and mathematical glyphs without a page-sized RAM buffer.
`character-map/` is the ABI 0.10 on-device browser for the resident UTF-8
character collection. Its inventory is shared with `docs/CHARACTER_SET.md` and
`calc/font_symbols.hpp`.
