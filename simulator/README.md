# Desktop Simulator

The dependency-free Windows simulator implements the same provisional PicoOS
core, display, and input ABI used by device applications. Its normal mode is an
interactive PicoOS home screen: it validates the Arm `.capp` packages, uses each
package's durable application ID to locate the separately compiled x64 DLL, and
returns to the same launcher selection when the app exits.

Build the host modules and device packages, then open the home screen with:

```powershell
.\scripts\dev.ps1 simulate
```

Arrow keys map to the directional keys, Enter to Confirm, Space to printable
text, Escape to navigation/cancel, and Backspace only to text deletion. Printable desktop input produces the same text events
as the PicoCalc keyboard, Tab changes controls, and F1 maps to the PicoOS Menu
key. CI uses headless mode to execute the module and write a deterministic PPM
framebuffer capture.

The root home screen includes the resident **Settings** system tile. Select it
and press Enter, or press F5 anywhere in the launcher, to open Settings. The
emulator persists the shared settings record under
`<data-root>/_picoos-system/settings.bin`; launcher grid/list changes apply
immediately. F5 or Escape closes the screen. The tile is shell-owned and is not a
`.capp` package.

Settings includes **Printers**. It lists the durable OS-owned profiles, marks the
default, and supports default selection, supported output-language/paper
overrides, confirmed removal, and explicit damaged-catalog reset. The first row
is Scan. It sends bounded mDNS/DNS-SD queries only on active Windows Wi-Fi
interfaces, follows IPP/IPPS printer replies, queries IPP attributes, confirms
raw port 9100, and then atomically saves qualified profiles. A single result is
made default. It neither scans Ethernet nor treats an arbitrary open 9100 port
as a printer. Profiles persist at
`<data-root>/_picoos-system/printers.pprf`.

PDF Maker can create its sample PDF or print the same semantic inspection report
through the saved default profile. The print view shows connection/byte progress;
Escape cancels. The simulator still needs a real discovered/saved profile before
that interactive route can submit to port 9100.

For a console-only discovery diagnostic using the same profile store:

```powershell
.\build\host-debug\simulator\picoos-sim.exe --printer-scan `
    --data-root .\build\sim-data\launcher
```

This prints only interface/packet/evidence counts and non-secret discovered
profile facts. It does not print jobs.

The simulator uses PicoOS's device keyboard policy rather than Windows
typematic settings. Arrows, Backspace, and printable keys repeat with the same
acceleration as firmware; Shift and Alt are one-shot sticky modifiers. See
`docs/KEYBOARD.md` for UI and game-loop event handling.

The equivalent direct command is:

```powershell
.\build\host-debug\simulator\picoos-sim.exe `
    --apps .\build\apps-pico2w\packages `
    --data-root .\build\sim-data\launcher `
    --export-root .\build\sim-data\network-share
```

Device `.capp` files contain Arm code and are never executed on x64. The
launcher treats the package as the catalog and identity authority, then resolves
that ID through the generated `apps/picoos-modules.tsv` registry to the matching
Windows DLL built from the same app source. Moving or renaming a package does
not change its app identity or saved-data directory.

Each launcher app receives a private persistent directory below `--data-root`,
keyed by its 16-byte application ID. Structured shared records remain in the
private `_picoos-system/records` directory. The sibling `shared` directory is
the simulator's public SD exchange space and appears as **Shared** in the
OS-owned import/export location picker. To erase all launcher app data for a repeatable test, add
`--reset-data`; that option requires an explicit safe `--data-root`.

Direct module mode remains useful for focused app work:

```powershell
.\build\host-debug\simulator\picoos-sim.exe `
    --module .\build\host-debug\apps\hello\picoos-hello.dll
```

Both modes implement ABI 0.9 export and ABI 0.19 import. The app's private data
directory remains the only valid export source and import destination. The
first OS picker lists public **Shared** plus the persistent saved SMB profiles;
a separate host directory represents the default simulated network share:

```powershell
.\build\host-debug\simulator\picoos-sim.exe `
    --module .\build\host-debug\apps\network-export\picoos-network-export.dll `
    --data-root .\build\sim-data\network-export --reset-data `
    --export-root .\build\sim-data\network-share
```

Interactive runs show PicoOS's location and folder/file pickers. Headless tests
select the default profile (or Shared when none exists) automatically. In both
modes the app receives only a job handle, progress, and completed private local
path; it never sees provider roots or SMB credentials.

## TCP stream fixture

The simulator implements ABI 0.12's bounded TCP client stream with real
nonblocking Winsock I/O. This lets `tcp-terminal` connect to a device or local
test server using the same open/status/read/write/close contract planned for the
OS-owned W5500 backend. The service permits one foreground IPv4 client stream,
bounds each I/O call to 1,024 bytes, and closes it when the app returns.

Host coverage starts a local loopback server and verifies exact bidirectional
bytes and peer-close behavior. This is a network-contract test, not evidence for
W5500 wiring, power, SPI throughput, or physical PicoCalc operation.

## Accessory and infrared fixtures

The simulator implements ABI 0.11's virtual accessory broker and infrared
service. It exposes a public diagnostic loopback endpoint while reserving hidden
service-managed endpoints for IR transmit/capture. No host or Pico GPIO is used.

The built-in capture is deterministic. Override it with `--ir-fixture <file>`;
the whitespace-separated fixture contains carrier Hz, quality permille, flags,
then alternating mark/space durations in microseconds. Use `--ir-trace <file>`
to choose the output trace path. Every terminal path records `emitter=off`.

```powershell
.\build\host-debug\simulator\picoos-sim.exe `
    --module .\build\host-debug\apps\universal-remote\picoos-universal-remote.dll `
    --data-root .\build\sim-data\universal-remote --reset-data `
    --ir-fixture .\tests\data\ir-nec.fixture `
    --ir-trace .\build\sim-data\universal-remote-ir.txt --headless
```

## Shareable Windows bundle

Create the self-contained Windows-only showcase with:

```powershell
.\scripts\package-emulator.ps1
```

This writes `outputs/PicoOS Emulator.zip`. The bundle statically links the MSVC
runtime and contains the emulator, all x64 app DLLs, the minimum package catalog
needed for names/icons/IDs, a launch script, and instructions. It excludes UF2
firmware, source, compilers, build tools, and debug symbols. Its generated module
registry uses relative paths so the extracted folder can be moved or shared.
