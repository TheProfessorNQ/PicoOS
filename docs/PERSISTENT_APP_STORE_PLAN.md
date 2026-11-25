# Unified Application Flash Store

Status: **Implemented and host power-failure tested; both firmware targets
cross-build. Physical flash mutation and relocated-XIP execution remain locked
until validation on the user's PicoCalc.**

## Outcome

PicoOS divides application-owned onboard flash into a fixed transient head and
adjacent 64 KiB allocation units. The standard 4 MiB board and the 16 MiB Plus
use the same allocator and metadata format; only the compile-time unit count
changes.

| Property | Standard Pico 2 W | Pico Plus 2 W |
|---|---:|---:|
| Total allocation units including head | 37 | 229 |
| Unit 0 | 512 KiB transient head | 512 KiB transient head |
| Following units | 36 x 64 KiB | 228 x 64 KiB |
| Logical pin entries | 29 | 29 |
| Physical persistent capacity | 2.25 MiB | 14.25 MiB |
| Maximum portable transient extent | 2.75 MiB | 2.75 MiB |

Unit 0 is always the replaceable transient-cache head. The twenty-nine logical
pin entries are records, not physical positions. A first-fit allocator assigns
each pin enough adjacent 64 KiB units for its relocated XIP image, preferring
the pin's existing address during refresh when the new image still fits. F6
shows logical apps and their allocated KiB rather than physical continuation
rows.

This deliberately makes the initial 4 MiB useful for persistent apps too. A
large XIP-only app can still use the 2.75 MiB transient extent when
the adjacent units it needs are free. If a pin occupies one of those units,
PicoOS refuses the transient installation and asks the user to unpin enough
adjacent space; it never overwrites a pin. Current hybrid apps normally run from
SRAM and do not require either flash path.

## Flash geometry

All offsets are relative to onboard flash:

```text
0x00000000..0x0010ffff  resident firmware engineering budget (1,088 KiB)
0x00110000..0x0011ffff  reserved firmware headroom (64 KiB)
0x00120000..0x0012ffff  allocation-table journal (64 KiB)
0x00130000..0x00131fff  Bluetooth bond-store banks (8 KiB)
0x00132000..0x0013ffff  protected future headroom (56 KiB)
0x00140000..0x001bffff  unit 0, 512 KiB, transient head
0x001c0000..0x001cffff  unit 1, 64 KiB
0x001d0000..0x001dffff  unit 2, 64 KiB
...
0x003f0000..0x003fffff  unit 36, standard-board final unit
0x00400000..0x0040ffff  unit 37, Plus-only
...
0x00ff0000..0x00ffffff  unit 228, Plus-board final unit
```

For unit `n >= 1`:

```text
flash offset = 0x001c0000 + (n - 1) * 0x00010000
XIP address  = 0x10000000 + flash offset
```

The pre-final promotion of FreeRTOS/libsmb2 moved the application XIP base to
`0x10140000`. The firmware build hard-stops at 1,152 KiB so an image cannot
overlap the allocation journal; the current 1,136 KiB engineering budget retains 16 KiB
of headroom before it. Older packages and journal geometry are rejected and
rebuilt from their authoritative SD sources.

The user-approved **1.25 MiB is the whole protected OS region**, not all executable
firmware: 1,152 KiB firmware maximum, 64 KiB allocation journal, 8 KiB Bluetooth
banks and 56 KiB remaining reserve. Exceeding the 1,136 KiB engineering check
does not mean exceeding 1.25 MiB. Do not move metadata or app offsets merely
to change that discretionary growth reserve.

On 2026-11-20 the user explicitly authorized further OS-region expansion if
needed. The immediate change uses 16 KiB of the prior 32 KiB executable growth
reserve; no persistent addresses or app capacities move. Any later hard-boundary
expansion requires a coordinated, backed-up metadata/pin layout migration.

## Global allocation journal

The 64 KiB allocation-journal region contains sixteen circular 4 KiB
snapshots. Each `PAS3` snapshot is explicitly little-endian, CRC-protected, and
ends with a `PAC3` commit footer. It contains the flash geometry, a monotonically
increasing generation, and up to thirty extent records. Each extent binds:

- kind (`transient` or `pinned`), start unit, and unit count;
- payload size, entry offset, ABI version, and actual XIP address;
- durable application ID;
- executable digest from the `.capp` package; and
- SHA-256 of the relocated installed payload.

PicoOS scans all snapshots and selects the newest complete valid generation.
It writes the next snapshot in a different 4 KiB sector and verifies it before
using it. A torn or malformed newer snapshot is ignored, leaving the prior
complete state authoritative. When the journal wraps, only the target snapshot
sector is erased.

A global table avoids per-app metadata loss, lets one record describe a
multi-unit extent, and makes overlap checks unambiguous. Entry zero is reserved
for the transient cache; entries 1-29 are the user-visible logical pins. The
allocator and recoverable-defragment changes intentionally reject older
`PAS1`/`PAS2` snapshots. Mutation was still hardware-locked when `PAS3` was
introduced, so there is no deployed pin
state requiring migration; authoritative packages remain on SD in all cases.

## Explicit defragmentation

Defragmentation is a confirmed F6-manager operation, never an automatic side
effect of launch or pinning. Before the first flash mutation PicoOS recursively
preflights the bounded `/apps` tree and requires one exact, fully validated
relocatable source for every pin. Application ID, executable digest, entry
offset, ABI, and XIP payload size must match; missing, changed, or duplicate
sources abort without altering the allocation table. The complete compacted set
must also fit.

After preflight, PicoOS commits one table generation that removes the transient
extent and converts every pin to a non-executable `rebuild_pending` record.
Those records retain the logical slot and exact source identity but reserve no
physical units. PicoOS then reinstalls pins in logical-slot order from unit 1
upward. Each reinstall retains its pending intent through erase, program,
readback, and hashing, replacing it with an executable pin only in the final
commit. An interruption therefore leaves every unfinished app durably pending;
no stale or partially programmed extent is launchable. Old unreferenced payload
bytes are not erased merely for tidiness; a future allocation erases the exact
sectors it will use. Re-running Defrag safely rebuilds the complete set.

## Installation and interruption rules

1. Validate the package, relocation table, destination range, and all required
   adjacent units before changing flash.
2. Hash the relocated source image.
3. If replacing an existing extent or borrowing units from the transient
   cache, commit a table generation that removes the old extent first.
4. Erase only the rounded-up sectors used by the new payload.
5. Program and immediately read back each 256-byte page.
6. Hash the complete installed payload and compare it with the source digest.
7. Commit a new allocation-table generation as the final mutation, then verify
   both the record and payload.

Power loss can therefore leave the old complete allocation, no allocation, or
the new complete allocation. It cannot make partially programmed code
launchable. The authoritative `.capp` remains on the SD card and can always be
installed again.

Pinning over units borrowed by a transient app first invalidates that transient
record. Installing a large transient app never evicts a persistent pin; it
returns `no_space`. Removing a logical pin releases its complete extent.

## Address placement

Format 0.2 already carries bounded installation-time relocations. PicoOS adds
the selected destination delta while streaming a pin and hashes the relocated
bytes. PC-relative instructions need no change. Application source and the Calc
ABI never see unit numbers or physical addresses.

RP2350 QMI runtime remapping is not used. Its 4 MiB translation windows would
add mapping changes, XIP-cache flushing, restoration, and fault recovery without
creating more physical capacity. No Pico SDK modification is required.

## Verification status

The first physical gap-compaction attempt on 2026-11-16 caused a shell watchdog
reset, with no app fault and Slot 2 still listed. The synchronous source scan
had no maintenance heartbeat. Compaction now accepts a resident `WorkProgress`
callback, reported after successful package reads, directory entries and flash
operations, including preflight hashing and relocated readback. The launcher
feeds the unchanged eight-second watchdog only at those completed-work points
and updates a small working indicator at most four times per second. It does
not feed from another task, disable the watchdog or extend its timeout; blocked
I/O still expires it. The callback never enters filesystem/flash code itself.
Ordinary app resource reads do not inherit this maintenance callback.

Host tests now compile the actual Loader/PackageFile compaction path against
fake FAT/NOR devices. A long virtual-time source scan exceeds eight seconds
overall while completed-work gaps remain below the watchdog interval; the
second logical pin moves from unit 2 to unit 1 with verified relocated payload.
Already-compact, missing/duplicate-source preflight and failed-I/O heartbeat
suppression are covered. On the standard Pico 2 W, corrected physical Defrag
moved the small Slot 2 fixture from 0x101d0000 to 0x101c0000 without restart.
Two relocated PINNED-XIP launches returned successfully, and repeated Defrag
reported ALREADY COMPACT without restarting. After a controlled restart without
reflashing, Slot 2 remained listed and another PINNED-XIP launch returned
successfully; see `../proofs/STORAGE_HARDWARE_2026-11-16.md`.
Pin installation and current-pin verification now use the same completed-work
callback (2026-11-18). The launcher displays PIN WORKING with bounded dot updates
and logs begin/result/duration. Maintenance erases are split into at most 64 KiB
chunks, reporting only after each successful driver return outside flash
lockout. Failed operations do not report success or continue erasing later
chunks. No watchdog timeout or integrity/publication rule is relaxed.
Host regression uses a 228352-byte, four-unit XIP image with thousands of
relocations: install and reuse both exceed eight seconds of emulated I/O yet
keep completed-work gaps bounded; reuse performs no writes. Partial erase
failure and validation failure are checked separately.
This follows a physical Calculator pin reboot whose original cause was not
captured; post-failure metadata retains an empty Slot 1 and a hash-valid transient
payload. Keyboard input was unavailable after that reset and recovered after a
USB-controlled restart. Large-package physical retesting now passes: Calculator
four-unit install, reuse, execution, restart persistence, removal and overlapping
defrag with relocated execution. Changed-package stale-pin avoidance and explicit
one-to-two-unit refresh also pass, preserving the neighboring Calculator pin.
See `../proofs/CONTROLS_HARDWARE_2026-11-18.md` for logs and exact firmware.

Transient installation and its final independent journal/payload verification
now run in separate non-inline frames instead of reserving both large frames
simultaneously. Stack gates enforce the wrapper and helper budgets. A fresh
Loader Check install on corrected storage D93FA1A3 returns successfully with
4536 bytes minimum free shell stack and unchanged heap; the earlier changed-
package fixture exposed1304 bytes spare. These are different fixtures exercising
the same corrected install path, not an identical-workload benchmark.

Host NOR-flash tests cover standard and Plus geometry, first and last logical
pins, exact-match reuse, replacement, independent removal, first-fit dynamic
placement, multi-unit extents, transient/pin conflicts, journal rotation,
corruption, and interruption at every transient replacement mutation boundary.
The 2026-11-18 unattended extension adds414 pinned replacement/removal/rebuild-
intent cases before, halfway through and after mutation (including journal
rotation), plus102 actual Loader defrag-interruption/resume cases. All pass with
non-executable partial state, preserved identities and successful retry to
hash-valid payloads. See `../proofs/UNATTENDED_HARDWARE_2026-11-18.md`.
These deterministic NOR models do not replace physical power-loss acceptance.

On the active standard target, physical last-unit placement is verified: the
edge fixture executed from 0x103ffff1 and read the final flash word correctly;
full-area refusal and subsequent neighboring Calculator execution also passed.
See `../proofs/CONTROLS_HARDWARE_2026-11-18.md`. Controlled
interruption/corruption recovery remains a separate gate. Large multi-unit
execution, repeated launch/return, replacement, unpin and relocation/readback
have the physical evidence above. Plus-only physical acceptance is deferred.
Until the remaining standard-target gates pass,
`persistent_flash_mutation_enabled` remains false in normal firmware.
