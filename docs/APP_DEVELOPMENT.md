# PicoOS Native Application Development

Publish compiled apps and versioned updates with the [App Store contributor guide](APP_STORE.md).

### Preparing an interface while an app loads

For an app whose main purpose requires a network, set `startup_network = "routed"`
under `[runtime]` in its `app.toml`. TCP and SSH Terminal use this to follow the
user's TCP route. Use `"ethernet"` for a wired-only app such as BOOTP Assign or
`"wifi"` for an app that specifically requires wireless networking. A Bluetooth
app can set `startup_bluetooth = true` independently, including alongside a
network request. Omit the keys when connectivity is optional, such as importing
a file, printing a worksheet, or selecting Bluetooth in the USB Keyboard app.

These are best-effort requests to the loader. Draw the app immediately and use
the usual service APIs, timeouts and readiness handling when the user connects.
The OS owns the request until the foreground app returns or loading fails.

2026-11-24 current ABI is0.28: the USB keyboard-output service includes relative
pointer reports on the same explicitly opened session. See APP_ABI.md and
BOOTP_AND_USB_KEYBOARD.md. Keyboard0.3.0 demonstrates mode selection without
redrawing its page on motion. Rebuild packages with the matching resident/tools.

2026-11-21 GPIO update: ABI0.27 adds app-scoped digital input/output and GP28
analog input through the accessory service. The explicit saved GPIO header
boot mode excludes W5500/PSRAM and restores leased pins to inputs on exit.
See [App GPIO](APP_GPIO.md) for the current contract, mapping and acceptance;
older statements below about no physical accessory endpoint predate this work.


Current source/candidate: ABI0.26; the preserved Monday baseline is0.25.
See [Bluetooth clients](BLUETOOTH_CLIENT_SERVICES.md) for GATT central, external
HID input and RFCOMM, and [hostname lookup](HOSTNAME_LOOKUP.md) for routed DNS.
The [Bluetooth HID API](BLUETOOTH_HID_API.md)
is the app contract for selected-host BLE/Classic keyboard/mouse/media/gamepad output; `Keyboard`
provides a concrete USB/Bluetooth example. Apps must get explicit target and
output approval from their user, retain backpressured reports, poll input during
connection, and close on exit. Public native input receives `EXIT_REQUESTED`
for an admitted controller shutdown request as well as F10; release resources
and return normally. Never perform power-cut commands from an app.

This is the handoff for writing compiled PicoOS applications before physical
hardware is available. Start from `apps/hello`; it is the executable reference,
not pseudocode.

Target the standard Raspberry Pi Pico 2 W and Windows simulator. Pimoroni Pico
Plus 2 W development is deferred until the user resumes it; existing optional
PSRAM contracts are retained, but apps must not require PSRAM. Do not add routine
Plus builds or testing to app work.

ABI0.24 provides the optional app-defined BLE peripheral described in
[APP_ABI.md](APP_ABI.md#ble-data-peripheral-024) and
[APP_DEFINED_BLUETOOTH.md](APP_DEFINED_BLUETOOTH.md). Apps supply their own
services/characteristics; MODUS is only the example fixture. Poll connection/RX/subscription events
in the foreground loop; preserve pending message chunks when sends return busy.
The OS copies buffers and services the radio independently of drawing. The
simulator has an explicit virtual peer (`--ble-fixture` / `--ble-trace`), never
the PC's real radio. The physical service remains a separate admission candidate.
ABI0.22 added optional foreground Ethernet UDP and wired keyboard output.
Use the availability helpers; see [service contracts and app examples](BOOTP_AND_USB_KEYBOARD.md).
UDP requires an explicit Ethernet route, and cannot consume OS DHCP port68.
Keyboard output requires explicit user activation; close it on every exit path.
The simulator is a keyboard-report capture sink and never types into Windows.

The PicoCalc mainboard also has serial PSRAM, separate from the Plus module's
pointer-accessible memory. Provisional ABI 0.21 provides the optional
`calc::sdk::BufferedMemory` service: query, acquire, bounded offset reads/writes,
and release. The Windows simulator provides an 8 MiB logical bank. Physical
access remains restricted to isolated/shared PSRAM test images and explicit
physical-profile admission; ordinary firmware does not advertise it yet. Apps must handle absent,
busy and failed memory and remain usable without it. Never put ordinary pointers
into that bank or enlarge app heap/stack budgets based on its capacity. See
[APP_ABI.md](APP_ABI.md) and [MAINBOARD_PSRAM_PLAN.md](MAINBOARD_PSRAM_PLAN.md).

Use simulator option `--no-buffered-memory` to exercise the unavailable-provider
path. The service table still exists but query reports unavailable and acquire
returns unsupported; also handle firmware that omits the capability entirely.

## Starting an app in a separate Codex chat

Open the PicoCalc project in the new chat and describe the app you want to
build. Start with [AGENTS.md](../AGENTS.md), this guide, and
[APP_ABI.md](APP_ABI.md). These files carry the app contract and point to
the current capabilities, workflows, and examples.
For UI work, see [UX_GUIDELINES.md](UX_GUIDELINES.md) and
[UI_CONTROLS.md](UI_CONTROLS.md). For custom input or games, see
[KEYBOARD.md](KEYBOARD.md).

For a keyboard-adjustable numeric value, use `calc::ui::Slider` from
`<calc/slider.hpp>` instead of a custom redraw loop. It supports an integer
range/step, evenly spaced tick marks and a Left/Right/None value display.
Register it with Form and call `draw_updates()`; the control owns thumb, fill
and numeric-suffix damage. See the Slider section of `UI_CONTROLS.md` and the
Slider page in Controls Demo for a working example.

## Required redraw behavior

Long-running jobs must keep polling input (including Escape/F10) while polling
job status. On hardware, input polling/presentation are foreground watchdog
yield points; status queries and `sleep_milliseconds` alone are not. A quiet
progress screen still needs input polling, without repainting unchanged content.
The Network Files fixture exposed this in a multi-megabyte SMB import: its former
status/sleep-only loop could trigger the watchdog after about eight seconds.

**Prefer partial redraws whenever practical.** Ordinary typing, focus/selection
changes, status updates and progress animation must repaint only the affected
controls, cells or screen regions. Do not clear and redraw the whole screen on
each input event or polling iteration. If nothing visible changed, do not draw.
For shared controls, call `form.draw_updates(canvas, background_color)` after a
batch of input/model changes. Controls and Form own invalidation, focus repaint,
overlap restoration and DataGrid cell damage; do not duplicate that bookkeeping
in each app. Use a full clear/draw only on page entry or an actual layout change.
Apply this within controls too: toggling a checkbox must not repaint its label,
moving a caret must not erase its whole text box, and changing a list selection
must not repaint unchanged rows. The shared toolkit records those subregions;
custom controls should use `Control::invalidate(Rect)` for equivalent behavior.
Scrolling may change every visible row, but the built-in row painters visit the
newly exposed edge first without reversing pixel transfers or adding a framebuffer.

For progress displays, keep the title and other fixed content in place; update
only changed status text, numbers and the changed part of the bar. Limit visual
update frequency when useful without delaying input, cancellation or OS service
polling. Clear the full old text area when a replacement is shorter.

Full redraws are appropriate on initial entry, a real page/layout change,
restoring an obscured screen, or when most of the scene actually changed.
Restore old bounds and overlapping content when controls move, hide or close.
The goal is a stable, readable screen without visible erase/repaint flashes.
`present()` is not a framebuffer swap on the Calc; a smooth emulator view does
not prove the physical LCD is flicker-free. See
[UI_CONTROLS.md](UI_CONTROLS.md#incremental-drawing-on-the-lcd) for implementation
patterns and [UX_GUIDELINES.md](UX_GUIDELINES.md#review-requirement) for review.
Some diagnostic fixtures retain crude redraw loops; do not copy those loops
as production app UI examples.

## Build and run

```powershell
.\scripts\dev.ps1 all
.\scripts\dev.ps1 simulate
.\scripts\apps.ps1
.\scripts\verify.ps1
```

The first command builds and tests host tools. `simulate` builds the x64 app
DLLs and Arm packages, opens the PicoOS home screen, and lets you launch every
matching app; Escape returns to the launcher. `apps.ps1`
cross-compiles the same sources for Cortex-M33 and creates the strictly
validated packages under `build/apps-pico2w/packages/`.

The DLL and `.capp` are deliberately different binaries. Windows cannot execute
RP2350 instructions, and the Pico cannot execute x64 instructions. Source code,
the C ABI, behavior, metadata, and icon identity are shared.

Budget the app's stack for its own code **and OS service calls**. Device builds
emit Arm `.su` files and reject a manifest whose entry frame plus largest other
project frame leaves less than 8 KiB for deeper SDK/OS calls. Start small apps
at 16 KiB, then measure; large local models, parsing, recursion or crypto may
need more. This floor does not prove a full call chain fits. Inspect nested
frames and validate runtime stack low-water on each compute module. Windows
tests use a much larger host stack and cannot prove the device budget.

## Application shape

An application exports one entry point from a `.cpp` file:

```cpp
#include <calc/api.h>

extern "C" CALC_APP_EXPORT CalcResult calc_main(
    const CalcApi* api,
    const CalcLaunchInfo* launch_info) {
    // Validate struct_size, ABI version, and required service pointers first.
    // Draw, present, poll nonblocking input, and return CALC_OK on Escape.
}
```

Read `docs/APP_ABI.md` before relying on a service. ABI 0.21 currently offers
logging, monotonic and wall time, cooperative sleep, drawing/text, key events,
application-scoped recoverable files, explicitly published shared records, and
simple tone audio. On the Plus profile it also offers an optional managed PSRAM
data region; standard-board-compatible apps must continue to work without it.
The Windows simulator also offers provisional OS-owned file export and import
services. Their first picker level contains the public SD `Shared` directory
and the saved SMB profiles; an app supplies or receives only a path inside its
own private directory. Both firmware targets include the provider code and
keep the service capabilities gated pending hardware validation. ABI 0.21 also offers
optional fail-closed secure random bytes; cryptographic applications must check
both its capability and table and must propagate errors without a weak fallback.
The simulator additionally exposes provisional accessory-I/O and infrared
services. Their pointers and capability bits are optional; normal applications
must provide an unavailable path. Device firmware leaves both absent until a
board/profile/accessory combination passes physical validation.
The simulator also exposes ABI 0.12's real host TCP client-stream service.
Applications must treat it as optional, poll connection and I/O cooperatively,
bound every transfer, and close the opaque handle. Firmware can provide the
stream over configured Wi-Fi. The W5500 backend has a separate hardware gate.
`apps/tcp-terminal` is the reference workflow and
`docs/TCP_TERMINAL.md` defines the boundary.
SSH Terminal is a separate app from raw TCP Terminal and uses the same
OS-owned stream. Do not implement Ethernet/Wi-Fi retry loops in apps: everyday
PicoOS now owns initial-connection fallback, controlled by Settings → TCP ROUTE.
Keep polling CONNECTING under the same handle; successful connections remain
fixed to one interface. Only an explicit new connection retries routing. No
automatic retry of sent commands or authentication failures is permitted.
See `docs/NETWORK_ADDRESSING.md#tcp-route-selection` and
`docs/SSH_TERMINAL.md` for the workflow, platform
requirements, security boundary, and validation.
There is no Python, Arduino core, or device-side interpreter.

ABI 0.13's document service is available in both the simulator and firmware.
Use `calc::sdk::Document` to stream a PDF into the app's private data directory;
the writer supports multiple pages, rectangles, lines, and every resident UTF-8
glyph without keeping a page-sized bitmap in RAM. `apps/pdf-maker` is the
working example. ABI 0.14 adds optional `calc::sdk::Printer`. The Windows
simulator exposes the resident semantic print-job service when its system
profile store initializes; an app draws pages, submits once, polls progress,
and releases the terminal job. Device firmware intentionally leaves printing
unavailable until the Wi-Fi-only discovery/profile/port-9100 backend passes its
separate gates in `docs/PRINTING.md`.

ABI 0.10 and later display text is UTF-8 and the OS owns a resident 5×7 extended font.
Before using metrology, mathematics, Greek, or technical symbols, read
`docs/CHARACTER_SET.md`. Use the intended symbol rather than an ASCII lookalike;
the font cost is paid once by the OS, not once per application.

The device build is freestanding. Avoid direct Win32, Pico SDK, or hardware calls
in shared app source. Dynamic allocation, the full C++ standard library,
exceptions, RTTI, threads, and operating-system facilities are not yet part of
the supported runtime. Small value types and compile-time utilities such as
`std::array` and `std::string_view` are appropriate.

## Foreground loop and OS jobs

Write one foreground loop in `calc_main` and call the Calc ABI from that
loop. PicoOS manages FreeRTOS tasks, core assignments, input sampling, display
transfers, and background services. The same app code works in the simulator
through the Calc ABI. FreeRTOS calls, app-created threads, and core affinity
are outside the app contract. See [RTOS_PLAN.md](RTOS_PLAN.md) for firmware
ownership and hardware validation.

Keep work per iteration bounded. Poll input and handle
`CALC_ERROR_WOULD_BLOCK` as an empty input queue. Present when the display
changes and use `api->core->sleep_milliseconds` when waiting. When input or
presentation returns `CALC_ERROR_EXIT_REQUESTED`, return from `calc_main`
so PicoOS can reclaim outstanding resources.

For file exchange and printing, check the service capability and table before
offering the action. Submit or request once, keep the returned handle, and
query status periodically while continuing to handle input. A status call can
return `CALC_OK` even when the job failed. Read the terminal state and
`status.result` for the outcome. To cancel an accepted job, send one cancel
request, keep showing progress or a cancelling message, and release the
handle after the state becomes terminal. A cancel request can race with
completion, so query status for the final outcome.

Device file exchange and printing share one worker. If a request or print
submission returns `CALC_ERROR_RESOURCE_BUSY`, let the existing job finish
and release it before trying again. A busy print submission leaves the
prepared document available to submit again or cancel. The file exchange
request opens a PicoOS picker before returning a handle. The current picker
can return `CALC_ERROR_EXIT_REQUESTED` for either Escape cancellation or
F10, so follow the foreground exit path in either case.

## SDK helpers

`<calc/cpp.hpp>` is an optional, allocation-free convenience layer. It provides
`calc::sdk::compatible` for capability checks, `calc::sdk::Canvas` for the
display table, and a fixed-capacity `calc::sdk::TextBuffer<N>` for text-event
editing. ABI 0.9 adds `calc::sdk::NetworkExport` for request/status/cancel/release;
ABI 0.11 adds `calc::sdk::AccessoryIo` and `calc::sdk::Infrared` wrappers without
exposing transport details. ABI 0.12 adds `calc::sdk::TcpStream`. `open`
initiates a nonblocking connection; poll `status`, handle
`CALC_ERROR_WOULD_BLOCK` from `read`/`write`, and preserve unsent bytes when a
write is partial. Setup and connection are separate user actions: changing an
endpoint must not silently connect or replace a live session.
ABI 0.13 adds `calc::sdk::Document`; `begin_pdf`, page drawing, `end_page`, and
`finish` produce a complete file, while `cancel` removes the partial output.
ABI 0.14 adds `calc::sdk::Printer`; it mirrors the format-neutral page calls,
then exposes submit/status/cancel/release without exposing a printer language or
network endpoint.
ABI 0.17 adds allocation-free `calc::sdk::Resources`. Apps open a known name,
query its exact size, read windows of at most 4,096 bytes at explicit offsets,
and close the handle. See `apps/resource-check` for the complete C++ pattern.
`Canvas::indexed4` draws compact 16-color sprites directly from packed
application assets. It does not hide the ABI or require a C++ runtime; C applications can
continue to use `<calc/api.h>` directly. `apps/display-input` and `apps/audio`
show the C++ helpers.

Pass the app manifest's required ABI minor as the third argument to
`calc::sdk::compatible`, for example `compatible(api, capabilities, 6U)` for an
app declaring `abi_minimum = "0.6"`. This checks only the top-level fields and
service pointers that minor/capability combination requires. Do not compare
against `sizeof(CalcApi)` unless the app truly requires the newest complete
table; append-only optional services must not invalidate older apps.

`<calc/files.hpp>` wraps the application-scoped file table without allocation,
including bounded whole-file reads and recoverable replacement. For ordinary
preferences, `<calc/versioned_settings.hpp>` adds a compact `PSET` envelope with
an explicit application schema, payload length, and CRC-32. Its
`VersionedSettings<N>` loader distinguishes missing, corrupt, oversized, and
service-error states; saving always uses the OS's interrupted-write-recoverable
`replace` operation. Payload fields still belong to the application and should
be explicitly decoded rather than cast to a C++ struct. `apps/settings` is the
working schema-1 to schema-2 migration example for both simulator and RP2350.

`<calc/shared_files.hpp>` wraps the ABI 0.7 shared-record table. Use it only for
data intentionally published across applications, identify the publisher by its
durable 16-byte application ID, and document a versioned byte format. Shared
records live on SD and are recoverably replaced. Calculator's `CVAR` record is
the first concrete example; ordinary settings and documents should remain in
the private file service.

For export, first finish and close the local file through `CalcFilesApi`, then
check `CALC_CAPABILITY_NETWORK` and `api->network`. C uses the
`CalcNetworkExportApi` table directly; C++ may use `calc::sdk::NetworkExport`.
The app supplies only its local relative path and proposed filename. It must
poll status cooperatively, display progress as appropriate, release every
terminal handle, and keep a useful local-file workflow when export is absent.
`apps/network-export` is the compiled conformance example.

For import, check `CALC_CAPABILITY_NETWORK_IMPORT` and
`api->network_import`. C uses `CalcNetworkImportApi`; C++ may use
`calc::sdk::NetworkImport`. Supply only an existing private local directory.
PicoOS lets the user choose the remote file, and status returns the final local
relative path and byte progress. Release every terminal handle. Never assume
the imported filename before a successful request, and do not treat a local
file as available until the job reaches `COMPLETED`.

`<calc/ui.hpp>` provides the allocation-free application UI toolkit: common
position, size, color, visibility, enabled, focus, and style properties plus
Panel, Label, Button, CheckBox, TextBox, TextArea, ListBox, ComboBox,
ProgressBar, packaged Image, and bounded Form focus management. It links into
the app and therefore does not enlarge or freeze the
firmware ABI. See `docs/UI_CONTROLS.md` and the interactive `apps/controls`
reference.

Use `<calc/data_grid.hpp>` for inspection sheets, record lists, and other tables.
The app supplies the rows, column widths, and validation rules for edits.

New interactive applications and major revisions must follow
`docs/UX_GUIDELINES.md`. In particular, use persistent focusable controls rather
than nested modal prompts: the focused single-line text box accepts typing
immediately, and Enter commits it and moves to the next useful control. Review
the common human workflow in the integrated simulator before considering the UI
complete.

The input service exposes arrows, Confirm, Escape/navigation (`CALC_KEY_BACK`),
editing-only Backspace (`CALC_KEY_BACKSPACE`), Tab, modifiers, printable text,
and F1-F9 from the PicoCalc function row. `F1` is the historical
`CALC_KEY_MENU` value; F2-F9 use their numbered enum values. F10 is reserved by
PicoOS as the global foreground-app exit shortcut. It is consumed before the app
sees it; `poll_event` or `present` returns `CALC_ERROR_EXIT_REQUESTED` instead.
Every interactive loop and modal view must propagate that result and return from
`calc_main` so PicoOS can run normal resource cleanup. Function keys should
accelerate a workflow, not be its only route, so simulator and hardware users
can complete the same action with arrows and Confirm.

Read `docs/KEYBOARD.md` before writing custom input or game loops. UI code may
act on repeated KEY_DOWN/TEXT events. Games should instead keep a held-key table
from KEY_DOWN/KEY_UP and update movement once per rendered frame; duplicate
KEY_DOWN events for an already-held key are harmless typematic repeats.
Printable keys carry their character in `codepoint` on both down and up and also
produce TEXT for editors. Shift and Alt are one-shot sticky modifiers by
default, while physically holding either remains conventional.

Backspace and Escape are never interchangeable. Backspace deletes from an
editable value and does nothing when empty; it must not cancel, navigate, close
a screen, or exit the app. Escape performs back/cancel navigation. F10 remains
the OS-owned exit action. Test every custom input loop with repeated Backspace
on an empty field before calling the app complete. Any app that handles user
input must declare ABI 0.16 or later in both its manifest and runtime
compatibility check before relying on this distinction.

## Icons

`.picon` is the dependency-free editable source used today:

```text
PICOOS_ICON_V0
transparent 0
palette
RRGGBB
...15 more six-digit palette lines...
pixels
0123...exactly 32 hexadecimal indexes...
...31 more pixel rows...
```

Use `opaque` instead of `transparent 0` when palette index 0 should draw. The
packager converts RGB888 palette values to RGB565 and embeds the exact 568-byte
icon section. See `apps/hello/assets/icon.picon` for a complete example. PNG
import may be added later, but no image library is required to build PicoOS.

## Package contract and current limitation

`capp-pack pack-manifest <xip.elf> <sram.elf> <app.toml> <output.capp>` reads the
strict manifest and both ARM ELF program-header tables; it does not scrape map
files or trust user-supplied segment addresses. The XIP ELF supplies the fixed
managed-cache image, mutable segments, and linker-emitted relocation records.
The packer retains only supported aligned XIP-address references and rejects an
unsupported relocation in a loadable segment. The SRAM ELF supplies a separately
linked 96 KiB code and 96 KiB mutable/heap/stack alternative. The packager
extracts BSS from `p_memsz - p_filesz`, embeds metadata and icon data, seals
SHA-256, then parses the finished relocatable hybrid package again with the
strict production-format validator. Application source is compiled twice but
contains no placement-specific code.

To embed immutable files, add the application-local directory and manifest
section below. Every regular file beneath that directory is packaged under its
relative `/` path; symbolic links, invalid paths, case-folding collisions, more
than 32 files, or names over 64 UTF-8 bytes fail the build.

```toml
[resources]
directory = "resources"
```

The files are sealed into format 0.3 once, after the executable and mutable
segments. They remain on SD, do not enlarge the executable flash allocation or
192 KiB application arena, and are read only through ABI 0.17. Writable settings
and saves still use the identity-owned file service.

The host simulator can browse and launch every project package:

```powershell
.\build\host-debug\simulator\picoos-sim.exe --apps .\build\apps-pico2w\packages
```

The `.capp` remains the launcher catalog entry and application identity. Its Arm
instructions are not executed on Windows; the simulator resolves the package's
application ID through its generated host-module registry and runs the matching
x64 DLL. App exits unload that DLL and return to the previous launcher selection.
Launcher save data is isolated below `sim-data/<application-id>` so package
renames and folder moves do not change ownership.

The simulator defaults to the standard Pico 2 W resource profile. Use
`--board pico-plus2w` when testing the optional 8 MiB external-memory service.
Apps must still check both the capability bit and service pointer at runtime.

For deterministic save-data testing, either launcher or module mode accepts an
explicit data root:

```powershell
.\build\host-debug\simulator\picoos-sim.exe --module <app.dll> `
    --data-root .\build\sim-data\my-app --reset-data `
    --export-root .\build\sim-data\network-share
```

`--reset-data` is accepted only with an explicit `--data-root` and refuses a
filesystem root or the current directory. Without an override, each module uses
its own directory under `sim-data/<module-name>` instead of sharing Hello's data.

The simulator's public `shared` directory and saved simulated-SMB roots stand in
for the selectable providers. The OS owns navigation; app code sees no host
path. Headless requests select the default SMB profile (or Shared when no
profile exists), and import then selects the first regular file in a bounded
deterministic traversal. Interactive runs show the keyboard-driven location and
folder/file pickers before transfer begins.

The resident firmware now validates packages, installs the managed cache,
prepares SRAM, and cross-builds its runtime trampoline, but the physical call is
still gated. Device packages and ABI 0.10 therefore remain provisional until the
user's PicoCalc passes native launch/return and recovery tests.

## Adding another app today

Generate a registered-by-convention app with a fresh UUID:

```powershell
.\scripts\new-app.ps1 -Slug my-app -Name "My App" -Author "Your Name"
.\scripts\apps.ps1 all -Configuration Release -Slug my-app
```

The second command builds the Windows simulator, the app's Windows module and
its Arm package, then checks its stack and package budgets. Find the package
in `build/apps-pico2w/packages/my-app.capp`.

Edit `apps/my-app/src/main.cpp`, `app.toml`, and `assets/icon.picon`. CMake
discovers app directories automatically for both host and device builds. The
manifest is the only packaging metadata source: unknown or malformed fields fail
the build instead of being silently ignored.

`scripts/verify.ps1` is the handoff command: it checks pinned dependencies,
builds and tests Release host code, cross-builds and validates every app, builds
standard Pico 2 W firmware, and assembles `build/sd-bundle`. The bundle contains
one explicitly named standard-board UF2, the FAT32 copy tree,
`bundle.json`, and sorted SHA-256 checksums.

## Launching resource-bearing apps

Package immutable assets with the current packer (format 0.5). PicoOS checks the executable and resource index when launching. Open and read only the resources the current screen needs. Check read errors before using the returned bytes. The packer and USB installer validate every resource chunk on publication. Updating from the former 0.3 resource format requires the matching Pico firmware and rebuilt resource packages. App UUIDs and private data paths stay the same.
