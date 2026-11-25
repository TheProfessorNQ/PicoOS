# PicoOS Packaged Resource Handling

The current resource package format is 0.5. The resource API introduced in ABI 0.17 remains available in ABI 0.28. See [the wire format](docs/APP_FORMAT.md) for the launch digest and 1 KiB resource chunks.

## Purpose

PicoOS needs a supported way for a native application to keep large,
non-executable assets on the SD card while its code runs from SRAM or managed
XIP flash. A graphical game should not consume application flash for every map,
tile, dialogue record, music sequence, or other asset.

The intended model is one self-contained `.capp` file containing executable
alternatives and read-only resources. PicoOS installs or copies only the chosen
executable and mutable segments. Resource payloads remain in the source `.capp`
on the SD card and are read through a narrow application ABI service.

This fills in the currently unspecified mechanism behind the statement in
`docs/ARCHITECTURE.md` that assets not requiring CPU instruction fetch remain
on the SD card.

## Existing contracts that must remain true

- The SD card is not executable memory.
- PicoOS continues to run one trusted foreground native application at a time.
- Applications do not receive FatFs objects, physical paths, or unrestricted
  access to `/apps`.
- Existing `.capp` formats 0.0, 0.1, and 0.2 remain valid.
- The portable package profile remains bounded by the standard Pico 2 W: the
  first-4-MiB XIP layout and 192 KiB internal-SRAM application arena do not
  change.
- PSRAM remains an optional Plus-board data optimization and may not be assumed
  by a portable application.
- SRAM-first placement, transient XIP, pinned XIP, relocation, power-failure
  rules, and the unified 508/512 KiB flash allocator remain hidden from
  application source.
- Package resources are immutable. Writable settings and saves remain in the
  application-ID-owned private data directory.
- The resident shell retains ownership of the SD card and cleans up every
  resource handle when an application returns or faults.

## Required package-format extension

Format minor 5 extends the relocatable hybrid package with one bounded read-only
resource directory and one or more resource payloads. Header bytes 112–119 hold
the table offset, count, and 80-byte entry size; bytes 120–123 hold the resource payload offset, and bytes 124–127 are reserved.
The directory contains at most 32 entries and each name contains 1–64 UTF-8
bytes. Exact byte layout is normative in `docs/APP_FORMAT.md`.

Each directory entry needs at least:

- a validated relative UTF-8 resource name or a stable resource identifier;
- a file offset;
- a stored byte size; and
- flags reserved for explicitly defined future encodings or behavior.

Entries are deterministically ASCII-casefold sorted and carry zero flags, an
aligned payload offset, exact size, and zero-padded name field.

Validation must reject:

- malformed UTF-8, absolute paths, empty components, `.` or `..`, backslashes,
  controls, and overlong names;
- duplicate names or identifiers, including any case-folding ambiguity the
  package contract chooses to forbid;
- invalid alignment, offsets, sizes, arithmetic overflow, truncation, overlap,
  and ranges outside the declared package;
- overlap with metadata, icon, segment, relocation, directory, hash, or another
  resource payload; and
- unknown required flags or encodings.

Launch checks the resource directory and the chunk digest index together with
the executable and initialized data. A read checks the chunks intersecting its
requested byte range. USB installation and the host package validator check every
chunk. All three operations use bounded memory.

Resources are stored once and are shared by the package's SRAM and XIP
alternatives. They do not count toward:

- XIP image size;
- persistent or transient flash-block consumption;
- initialized data or BSS;
- requested heap or stack; or
- the 192 KiB internal-SRAM arena.

The existing 16 MiB maximum package size should remain until a measured
application demonstrates that it is insufficient.

PicoOS should initially expose stored resource bytes without interpreting game
formats or providing a general decompressor. Tile, map, dialogue, audio, and
application-specific compression formats belong to the application. A future
encoding must be versioned explicitly rather than inferred.

## Required application ABI service

ABI 0.17 appends optional `CalcResourcesApi` under capability bit 14 using the
existing minor-version, `struct_size`, service-pointer, and capability rules.
It permits four simultaneous handles and at most 4,096 bytes per read.

The minimum useful operations are:

1. Open a named resource in the currently launched package and return an opaque
   application-scoped handle.
2. Query the exact stored size.
3. Read a bounded byte range at an explicit offset and report the exact byte
   count read.
4. Close the handle.

The accepted API is open/size/read-at/close. Reads at end return zero, reads that
cross the end are short, and offsets past the end are invalid.

The service must:

- bind every lookup to the exact validated `.capp` instance selected by the
  launcher, not merely to an application ID or filename;
- behave identically when code runs from SRAM, transient XIP, or pinned XIP;
- remain read-only and prevent traversal into other packages or SD locations;
- validate all offsets and lengths with overflow-safe arithmetic;
- use bounded handles and bounded individual transfers;
- never return an SD pointer or imply that resource bytes are memory-mapped;
- retain the original validated file handle in an OS-owned context while
  the application is running;
- invalidate and reclaim all handles on normal return, F10 exit, fault, or
  package/media failure; and
- return stable ABI errors for not found, invalid argument, I/O failure,
  unavailable media, exhausted handles, and incompatible service versions.

An application may copy a complete small resource or stream windows of a large
resource into its own buffers. PicoOS does not promise that a buffer remains
valid after a read returns, and it does not retain caller pointers after a
synchronous read.

If the SD card is removed, changed, or becomes unreadable, resource operations
must fail cleanly. PicoOS must not crash, return unverified bytes, or let an
application escape its package scope. The application decides whether to show
an error, retry after media restoration, save what it can, or return to the
launcher.

Enumeration is not required for the first contract. Applications know the
resource names they were built to consume. It can be added later only if a
concrete use case requires it.

## Package identity and installed-code reuse

The active resource service must always correspond to the package whose code
was selected. PicoOS must never pair executable bytes from one package revision
with resources from a different catalog entry merely because the two entries
claim the same application ID.

Resource-only updates should not cause unnecessary XIP erase/program cycles.
After fully validating the selected package, the loader should be able to reuse
an installed executable when all execution-relevant identity is unchanged,
including:

- application ID;
- ABI and execution model;
- entry point and installed address;
- payload size; and
- the relocated executable payload digest.

The complete package digest will change when a resource changes. That change
must not by itself require rewriting byte-identical executable flash. The
allocation record and launch checks may need to distinguish complete-package
identity from executable-payload identity while still proving that the
installed code matches the currently selected, fully validated package.

This is a flash-wear requirement, not permission to weaken validation. The
precise power-failure-safe metadata transition belongs in the cache/store
design.

## Build and developer tooling

The application manifest and `capp-pack` need deterministic resource input.
The tooling now:

- accept explicitly declared files or a deliberately bounded resource tree;
- normalize package resource names and reject collisions;
- sort entries deterministically;
- copy payloads once without placing them in either ELF image;
- seal and then re-parse the finished package with the production validator;
- report total package bytes, resource bytes, XIP bytes, SRAM-arena use, and
  flash-block use as separate values; and
- avoid introducing a runtime or build dependency when a small standard-library
  implementation is sufficient.

The SDK should provide a thin allocation-free C++ wrapper without hiding the C
ABI. Documentation should show bounded reads, exact error handling, and a
portable cache strategy that works without PSRAM.

## Simulator behavior

The simulator must use the same `.capp` resource directory and payloads as the
device path. It must not silently read loose assets from an application's source
tree, because that would allow malformed packages and packaging omissions to
pass host testing.

The simulator may implement the opaque handle with host files internally, but
it must preserve device-visible scoping, bounds, lifetime, error, and
media-failure semantics. Direct-DLL development mode may use an explicit test
resource provider, but integrated launcher and release verification must use
the built `.capp`.

## Existing services sufficient for a tile-based game

No game-specific OS subsystem is required. The current platform already
provides the necessary foundations:

- indexed4 sprite/bitmap drawing with palettes, transparency, and clipping;
- explicit frame presentation;
- nonblocking key down/up events and the resident F10 exit path;
- identity-owned private files with read, write, seek, flush, and recoverable
  whole-file replacement; and
- optional external data memory on the Plus board.

The indexed drawing path must be measured with representative tile scenes on
physical hardware. A bulk or tilemap display service should be proposed only if
measurement shows that the existing synchronous indexed operation cannot meet
the game's needs.

The current single square-wave tone service cannot provide general music and
sound effects. PCM streaming is a separate platform proposal already identified
in `EmulatorUpdates.md`; it is not part of packaged resource access. A silent or
simple-tone game does not need to wait for PCM.

## Save-data separation

PicoOS does not need to understand game worlds, inventories, quests, or
checkpoints. The game uses the existing private file service for those records.

- Packaged resources are immutable base content.
- Save files record player state and changes to that content.
- Saves remain keyed by durable application ID and survive package renames,
  folder moves, and application updates.
- Updates must not overwrite or silently delete saves.
- Critical save records use recoverable replacement and explicitly decoded,
  versioned formats.
- Resource format changes that require save migration are handled by the app,
  not by PicoOS.

## Verification requirements

Host tests must cover at least:

- legacy format 0.0, 0.1, and 0.2 acceptance unchanged;
- a new package larger than 512 KiB whose executable remains below one XIP
  block;
- proof that resource bytes do not increase flash allocation;
- access from SRAM, transient-XIP, and pinned-XIP execution paths;
- deterministic packing and inspection reports;
- first-byte, last-byte, empty-range, end-of-resource, and out-of-range reads;
- malformed names, duplicates, overlap, overflow, truncation, and bad hashes;
- bounded handle exhaustion and reuse;
- short reads, injected I/O failures, SD removal, and application cleanup;
- resource-only package updates with reuse of byte-identical installed code;
- no cross-package or raw-path access; and
- simulator/device contract parity.

Physical verification on each applicable compute-module target must record:

- native package validation, installation, launch, resource reads, and return;
- SD latency and sustained throughput for representative small random reads and
  larger sequential reads;
- resource reads while indexed display and save writes are active;
- media-removal and I/O-failure behavior;
- transient and pinned executable reuse after resource-only updates; and
- absence of unexpected flash writes.

Host tests and firmware cross-builds must not be reported as physical
validation.

## Explicit non-goals

This resource facility does not put any of the following into PicoOS:

- tilemap engines or game rendering policy;
- world, dungeon, quest, dialogue, or story systems;
- turn scheduling, enemy AI, pathfinding, or safe-zone rules;
- save schemas or application migration logic;
- image, map, music, or general archive decoding;
- arbitrary application browsing of `/apps` or the SD card; or
- execution of code from resource payloads.

The core addition is deliberately narrow: a validated native package may carry
read-only non-executable bytes that remain on the SD card, and the running app
may read only those bytes through an OS-owned, package-scoped service.
