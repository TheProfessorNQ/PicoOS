# Application Placement and Flash-Wear Policy

Status: **Relocatable hybrid packages, SRAM-first loading, the unified
dynamic-extent flash allocator, and its paged F6 manager are implemented and
cross-build verified. Physical launch/flash validation remains pending, so
mutation stays visibly locked in normal firmware.**

## Placement order

PicoOS does not rewrite onboard flash merely because the user opens a small
application. Application source remains unaware of placement, and the same
`.capp` works on both boards. The loader:

1. reuses a matching user-pinned XIP image when one validates;
2. otherwise prefers the package's SRAM image;
3. otherwise reuses an identical transient XIP image; or
4. installs the XIP image into the transient extent.

## Hybrid package

Format 0.2 packages carry separately linked images compiled from the same app:

- an XIP image linked at `0x10180000`; and
- an SRAM image with up to 96 KiB code/read-only data at `0x20050000` and a
  separate 96 KiB mutable/heap/stack half at `0x20068000`.

The XIP image also carries a bounded installation relocation table. The packer
retains aligned 32-bit absolute references whose targets are in the linked XIP
image; PC-relative calls and branches need no entry. Validators check ordering,
bounds, kinds, and referenced words. The installer applies the destination
delta while streaming XIP and initialized-data words.

Most current apps fit the SRAM profile and avoid onboard-flash writes unless
explicitly pinned. Format 0.4 packages such as SSH Terminal omit the SRAM
alternative but retain the relocation table and use managed XIP. Format 0.0
XIP-only and 0.1 hybrid packages cannot be relocated to arbitrary pin positions.

## Dynamic extent allocator

Application flash is divided into one 512 KiB transient head followed by
64 KiB allocation units. The standard board has thirty-six persistent units and the
Plus has 228. Both expose twenty-nine logical pin entries; a logical entry is
not a physical address. When an app is pinned, PicoOS selects enough adjacent
free units for its actual size and records the resulting XIP address. An app
may therefore occupy one or many units.

This subdivision includes the remaining original 4 MiB rather than reserving
it solely for one transient app. The transient path can reach its 2.75 MiB
maximum when the required following units are free. Pins reduce only the contiguous
space available to an unusually large XIP-only app; they do not reduce the SRAM
path or the `.capp` package limit. A conflicting transient install is refused
instead of evicting pins.

F6 presents four logical app entries per page and shows the allocated size in
KiB. Pinning uses first-fit physical placement while preferring an existing
entry's address during refresh when it still fits. Unpinning releases the whole
extent. The SD package and app-owned data are never removed because a pin is
removed.

PicoOS never compacts flash by silently moving unrelated pins. Consequently,
fragmented free units may produce `no_space` when no single contiguous run is
large enough, even if the total free byte count is larger than the app. The F6
manager's confirmed **F3: Defrag** operation handles this explicitly. It first
finds and fully validates the exact executable source for every pin beneath
`/apps`, rejects missing, changed, or duplicate identities, and proves the
compact set fits before changing metadata. It then converts every old pin into
a durable, non-executable rebuild-pending record and rebuilds pins in
logical-slot order. Power loss or SD failure therefore retains every unfinished
pin's exact identity while never marking partially moved code valid; running
Defrag again rebuilds the complete set from the authoritative SD packages.

The 64 KiB region at `0x00120000..0x0012ffff` holds a circular, commit-last
global allocation-table journal. A snapshot binds every extent to its app ID,
executable digest, ABI, XIP address, payload size, and relocated-payload hash.
Replacing or removing an allocation commits its absence before payload mutation. Details and
exact offsets are in `PERSISTENT_APP_STORE_PLAN.md`.

## Wear policy

SRAM-first execution is the primary wear avoidance. When flash is needed,
identical payloads are reused. Metadata advances through sixteen 4 KiB snapshot
sectors and erases only a wrapped target sector. Payload erase/program operations
touch only the rounded-up bytes used by the app, not the complete allocated
extent.

Pinning is a user-selected performance/wear policy, not app installation or
data ownership. The mutation gate remains locked until physical flash and
relocated execution have passed the readiness checklist.

## Validation status

Host tests cover legacy/hybrid/relocatable validation, malformed relocations,
SRAM planning, transient interruption and reuse, standard/Plus unit counts,
first/last logical pins, multi-unit installation, independent removal, dynamic
placement, capacity refusal, transient/pin conflicts, corruption, and journal behavior. Current
packages self-validate with real linker-emitted relocations, and both firmware
targets cross-build.

On the standard PicoCalc, SRAM apps, transient XIP, and small relocated pinned
apps have now executed successfully. Pin/current-pin/unpin, confirmed defrag,
relocated execution after restart, resource/file access, Controls Demo and F10
return are recorded in `../proofs/STORAGE_HARDWARE_2026-11-16.md` and
`../proofs/STAGE2_HARDWARE_2026-11-16.md`. Larger/multi-unit/edge pin placement,
changed-package pin refresh and deliberate interrupted writes remain open.
No flash-endurance measurement or Plus-board physical acceptance is claimed.
