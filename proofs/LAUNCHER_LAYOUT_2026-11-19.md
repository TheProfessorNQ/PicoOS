# Optional launcher folders — 2026-11-19

User requested everyday apps at the main screen, retaining diagnostic folders.
Existing catalog and ID-owned private data support this without core changes.

Eight packages moved byte-for-byte from `/apps/PicoOS` to `/apps`: Calculator,
Character Map, Gage Worksheet, Grind Tracker, Notepad, SSH Terminal, TCP Terminal
and Thermal Adjust. Each source was downloaded/hashed, destination uploaded and
independently hashed, then source removed with its expected hash. Original
packages and operation journal are in `build/launcher-layout-20261119`.

PDF Maker is only a sample-report test app; PDF/printing are OS services. Its
old ABI16..20 copy was correctly refused on upload. The already-built ABI21
package (38448 B, SHA256
A7BF57A00C207819A14512887C5CB445E35027BD13D9FD0F6384E428EABD4A95)
was verified at `/apps/PicoOS/Diagnostics/pdf-maker.capp`, then the backed-up old
copy removed. It remains launch-locked on this storage route; no printing occurred.
Universal Remote's similarly obsolete package was refused and left untouched
at `/apps/PicoOS/universal-remote.capp`; its development is explicitly deferred.
The failed attempts published no destination and removed no source.

Restricted firmware checks paths as well as seals. `stage2-kit.ps1` now adds
root-path aliases for the same everyday fixtures/placements, keeping original
folder entries and duplicate-ID rejection. 35 entries become55; no new app or
service permission. Generator output matches every compiled entry (a first raw
hash comparison differed only because of line endings). PDF Maker is staged in
Diagnostics by future printing/combined kits. Preserved older kits need their
own matching paths. New guidance says to preserve user-selected install paths.

Build results: standard board only, two jobs, BelowNormal priority. Both images
pass normal stack, libc, resident-flash and SRAM-worker gates:

| Image | UF2 SHA256 | Resident bytes | libc headroom |
|---|---|---:|---:|
| Installed storage remote | 4503143DFC5CDDAD382496B38FCCCF5D7836F1CFDBAFCB931D425F9F8957F829 | 1075816 | 49372 |
| Storage nonremote | F95ED650964B5FD7CF875F969059A31A1C5E78661C52BD6E29573E439D83CF23 | 1072512 | 50964 |

Ordinary production firmware unchanged. No ABI/dependency/runtime-logic change.
Before/after full flash readback preserved app area0x120000..0x400000 SHA256
69C65BB081B0E0678C6B1BABFF00AC69948993CDE39D41CAF72E1E1567C87E29.
Startup display/keyboard/radio/SD ready, fault0/safe_mode=no.

Actual LCD confirms root icons, Calculator's favorite star and Calculator in
App Storage Slot2. Root Calculator and Character Map both open and F10-return
normally; serial return status0/app0. Calculator this time used transient XIP,
not PINNED-XIP; no claim that this move refreshed the older pin's package seal.
No calculations, saves, connections, accessory activation or paper jobs issued.
Private data was not transferred or modified by the relocation operation.

`bundle.ps1 -SkipBuild` passes package/identity validation with PDF Maker in
Diagnostics; removed its obsolete twelve-app guard because the existing paged
catalog already supports more entries. This is a packaging correction, not a
new launcher implementation. Windows emulator layout was not changed.

Evidence: `build/launcher-layout-20261119/` contains all backups, moves.log,
root/folder/diagnostics CSV listings, generator proof, build/publish logs,
firmware full readbacks, serial logs, before/root/app/slot/final screenshots.
Device left at root launcher with no serial client. Remaining production gates
and intermittent TCP latency are unchanged. No new human check required just
to establish the verified paths and successful launches.

Published matching storage aliases: 40 archive entries/17 packages verified; SHA256 A3B4094569D0C517406AD2586EDAD219767051CB5F858B3E18E382008C1D4992. Remote and nonremote standalone UF2 outputs refreshed with the hashes above; original artifacts retained in the evidence folder.
