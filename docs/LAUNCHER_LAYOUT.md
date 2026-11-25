# Launcher organization

Folders are optional. A package directly in `/apps` appears on the main All
screen; a package in a subfolder appears in that folder. Settings remains a
built-in main-screen tile. More apps than fit on one screen use launcher pages.

User choice, 2026-11-19: put everyday applications on the main screen. Keep
diagnostic/test packages in their existing folders. PDF Maker is a sample-report
fixture, not the PDF/printing service, and belongs in `/apps/PicoOS/Diagnostics`.
Other apps can create PDFs and print through the OS without PDF Maker installed.

The installed device layout places Calculator, Character Map, Gage Worksheet,
Grind Tracker, Notepad, SSH Terminal, TCP Terminal and Thermal Adjust directly
in `/apps`. Universal Remote's obsolete ABI16..20 package remains in `PicoOS`:
USB correctly refused to republish it under the current ABI21 firmware. Its
development/admission remains deferred; do not update it just for this move.
Loader Check and Hardware Test
retain their existing test locations.

Moving a package does not change its application ID, private saved data,
favorites, recent-use identity or flash pin. Keep exactly one copy on the card:
duplicate IDs are rejected. Immutable resources remain inside the moved package.
Updates must replace the package at its existing user-selected location, rather
than recreating a second copy at the kit's default path.

There is no on-device Move command yet. Use a card reader with the Calc powered
off, or the existing USB maintenance tool while at the launcher. USB has no
rename command: back up and verify the source, upload and verify the destination,
then remove the source using its expected SHA-256. Do not launch apps while both
copies temporarily exist. Do not touch app-private data to reorganize icons.

Restricted validation firmware additionally checks fixture paths. Its generated
allowlist now permits the same exact everyday packages/placements at either
their supplied `PicoOS` folder path or `/apps`. This is a test configuration
detail, not an architectural requirement for folders. Diagnostic fixtures keep
their prescribed paths. Arbitrary nested moves on a restricted build still need
matching test configuration; no package-integrity or service gate is relaxed.
