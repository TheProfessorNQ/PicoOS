# SD Card Staging Tree

Build and packaging tasks will assemble a ready-to-copy SD card image here.
Applications are staged under `apps/`, application-owned persistent data lives
under `data/`, shell configuration belongs under `picoos/`, and `shared/` is the
public exchange folder shown as **Shared** in PicoOS file pickers.

`apps/loader-check.capp` is a deterministic, host-validated conformance fixture
kept for focused package-reader tests. It is not a user application. Normal
hardware bring-up uses the complete, checksummed `build/sd-bundle/sdcard/` tree
created by `scripts/verify.ps1`; follow `docs/HARDWARE_TEST.md` rather than
copying this source staging tree.

Optional network time is configured by copying `picoos/wifi.cfg.example` to
`picoos/wifi.cfg` and editing it. The password is stored as plain text on the SD
card; leave the example filename unchanged to keep Wi-Fi disabled.

`picoos/wired.cfg.example` documents the provisional static WIZ850io interface
settings. Renaming it does not enable Ethernet in current firmware: the wired
capability remains deliberately gated until physical validation.

## Organizing applications

The launcher treats ordinary directories inside `apps/` as folders. Put a
package directly in `apps/` to show it on the home screen, or organize packages
in directories such as:

```text
apps/
|-- Games/
|   |-- chess.capp
|   `-- solitaire.capp
|-- Tools/
|   `-- calculator.capp
`-- notes.capp
```

PicoOS supplies the folder icon and uses the directory name as its label. Apps
continue to supply their own icons inside their `.capp` packages. Symbolic links
are ignored. Keep folder names short enough to fit on the 320x320 launcher.
