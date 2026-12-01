# `.capp` Application Package — Version 0 Candidate

Current layout4 builds use ABI 0.28. Rebuild resource-bearing apps for format 0.5. See
[the coordinated installation gate](FLASH_LAYOUT_UPGRADE.md).

Status: **Exact implementation candidate, not yet frozen.** The byte layout is
specific enough to implement and test, but it remains version 0 until host,
firmware, power-failure, and physical launch/return tests pass.

Security note: the v0 SHA-256 seal provides corruption/integrity detection, not
publisher authentication. See `docs/PACKAGE_SECURITY.md`; authenticated packages
require a future format version and trust-store design before public distribution.

## Goals and execution model

A `.capp` is a self-contained native application package. The launcher can read
its identity, text metadata, and 32x32 icon without installing executable code.

Version 0 is the portable PicoOS RP2350 Arm Secure application profile. Format
minor 0 is the original XIP-only package. Format minor 1 is the original hybrid
package containing separately linked SRAM and XIP images built from identical
source. Format minor 2 adds a bounded XIP relocation table to that hybrid
package so a user-pinned copy can execute from a managed flash extent. Format
minor 5 adds a bounded directory and individually checked chunks of immutable resources to the relocatable hybrid package. The provisional minor 3 is rejected. Minor 4 carries one relocatable XIP image without
an SRAM alternative for code that exceeds the SRAM code partition.
It is bounded by the standard 4 MiB Raspberry Pi Pico 2 W; Plus development
remains deferred. Layout4 uses the following addresses instead of requiring
the complete app to fit in SRAM:

- resident firmware, allocation journal, Bluetooth banks, and reserved headroom:
  `0x10000000` through `0x1017ffff` (1.5 MiB);
- application XIP image: `0x10180000` through `0x103fffff`;
- resident shell main SRAM: `0x20000000` through `0x2004ffff` (320 KB);
- application SRAM arena: `0x20050000` through `0x2007ffff` (192 KB);
- RP2350 scratch banks at `0x20080000` and above remain shell/SDK-owned.

The Pico Plus 2 W's additional flash and PSRAM do not enlarge version 0 package
segments. The unified store provides twenty-nine logical pin entries on either
board. Pins are dynamically placed into adjacent 64 KiB units: thirty-six units
are available on standard and 228 on Plus. The transient cache may borrow following
units; a conflicting large transient install is refused until the user frees
enough contiguous space. PSRAM and portable app memory
limits remain unchanged. See `PERSISTENT_APP_STORE_PLAN.md`.

The app's XIP alternative is linked for the fixed transient XIP slot and fixed
application SRAM arena. Formats 0.1, 0.2 and 0.5 also include an SRAM alternative
linked into fixed 96 KiB code and 96 KiB mutable/heap/stack halves. Its source
code sees only the Calc ABI. PicoOS uses a matching explicit pin first, otherwise
prefers the SRAM alternative, which performs no flash mutation; a legacy/XIP-only
app is installed into the managed cache. No path replaces the resident firmware.
The global allocation table drops an old extent before its payload is changed
and commits a new extent only after the installed payload hashes correctly, so
an interrupted install is never launched.

Relocation entries are installation-time only. The packer emits one
entry for each aligned 32-bit XIP address stored in the XIP image or initialized
data. PicoOS adds the slot delta while programming/copying; execution performs no
dynamic symbol lookup.

## Common rules

- Integers are unsigned little-endian unless explicitly stated.
- File offsets are from byte zero of the `.capp` file.
- The maximum package size is 16 MiB; the executable XIP segment is further
  limited by the managed cache.
- Top-level sections begin on four-byte boundaries. Padding bytes are zero.
- Reserved fields and unknown flag bits must be zero.
- A reader never casts file bytes to a C or C++ structure.
- Ranges are checked with overflow-safe subtraction before being used.
- Except for a zero-sized BSS payload, every referenced range is non-empty and
  lies entirely inside the declared file size.
- Top-level sections and segment payloads may not overlap one another. The final
  SHA-256 field is the final 32 bytes of the file.
- Strings are well-formed UTF-8 without NUL or C0 control characters. A display
  may substitute glyphs it cannot render.

## Fixed header

The header is exactly 128 bytes.

| Offset | Size | Field | Version 0 rule |
|---:|---:|---|---|
| 0 | 4 | magic | ASCII `CAPP` |
| 4 | 2 | format major | `0` |
| 6 | 2 | format minor | `0` XIP-only; `1` hybrid; `2` relocatable hybrid; `5` relocatable hybrid with chunk-verified resources; `4` relocatable XIP-only |
| 8 | 4 | header size | `128` |
| 12 | 4 | file size | Exact physical file size, at most 16 MiB |
| 16 | 4 | flags | Bit 0 `EXECUTABLE` required. Optional startup requests use bit 1 for routed TCP, bit 2 for Ethernet, bit 3 for Wi-Fi and bit 4 for Bluetooth. At most one of bits 1–3 may be set. Higher bits must be zero. |
| 20 | 4 | minimum ABI | Packed as `major << 16 | minor` |
| 24 | 4 | maximum ABI | Inclusive, and not less than minimum |
| 28 | 16 | application ID | UUID bytes in RFC 4122 network/display order; not all zero |
| 44 | 4 | metadata offset | Four-byte aligned |
| 48 | 4 | metadata size | Complete `META` section |
| 52 | 4 | icon offset | Four-byte aligned |
| 56 | 4 | icon size | `568` in version 0 |
| 60 | 4 | segment-table offset | Four-byte aligned |
| 64 | 2 | segment count | `3` for minor 0 or 4; `6` for minor 1, 2, or 5 |
| 66 | 2 | segment-entry size | `32` |
| 68 | 4 | relocation-table offset | Zero in minors 0/1; four-byte aligned in minors 2/4/5 |
| 72 | 4 | relocation count | Zero in minors 0/1; 1–65,535 in minors 2/4/5 |
| 76 | 2 | relocation-entry size | Zero in minors 0/1; `8` in minors 2/4/5 |
| 78 | 2 | entry segment index | Index of the executable XIP segment |
| 80 | 4 | entry offset | Even Thumb code offset within that segment |
| 84 | 4 | requested stack size | 8-byte aligned; 4 KiB through 64 KiB |
| 88 | 4 | requested heap size | 8-byte aligned; may be zero |
| 92 | 4 | hash offset | `file size - 32` |
| 96 | 2 | hash size | `32` |
| 98 | 2 | hash algorithm | `1`, SHA-256 |
| 100 | 4 | target ID | `1`, portable PicoOS RP2350 Arm Secure profile |
| 104 | 4 | execution model | `1`, XIP-only; `2`, hybrid SRAM/XIP |
| 108 | 4 | alternate entry offset | Zero in minor 0/4; even offset in the SRAM image for minor 1/2/5 |
| 112 | 4 | resource-table offset | Zero in minors 0–2 and 4; four-byte aligned in minor 5 |
| 116 | 2 | resource count | Zero in minors 0–2 and 4; 1–32 in minor 5 |
| 118 | 2 | resource-entry size | Zero in minors 0–2 and 4; `80` in minor 5 |
| 120 | 4 | resource payload offset | First payload byte in minor 5, otherwise zero |
| 124 | 4 | reserved | Zero |

In packages without resources, the trailer is SHA-256 of all preceding bytes.
For minor 5, the trailer is SHA-256 of bytes from offset zero up to the resource
payload offset (exclusive). This checks the executable images and their
initializers, all launcher and relocation data, the resource directory, and
the chunk digest index against the stored root digest.

The index ends at the payload offset. It contains one raw 32-byte SHA-256
per consecutive 1,024 payload bytes, including padding between resource files.
The final chunk ends exactly at the trailer and may be short. An empty payload
has zero index entries. All executable and directory ranges end before the
index. Resource ranges lie between the payload offset and the trailer.
Launch verifies the root in one streaming pass and derives the XIP digest in
that pass. Resource access uses the same open package and verifies each
intersecting chunk before returning bytes. Host publication and USB installation
also verify every resource chunk.

## Metadata section

The metadata section starts with this 16-byte header:

| Offset | Size | Field | Rule |
|---:|---:|---|---|
| 0 | 4 | magic | ASCII `META` |
| 4 | 2 | major | `0` |
| 6 | 2 | minor | `0` |
| 8 | 4 | section size | Equals header `metadata size` |
| 12 | 2 | entry count | 2 through 16 |
| 14 | 2 | reserved | Zero |

Each entry has an 8-byte header followed by `value size` bytes and zero padding
to the next four-byte boundary:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 2 | type |
| 2 | 2 | flags; zero in version 0 |
| 4 | 4 | value size |
| 8 | variable | UTF-8 value |

Defined entry types:

| Type | Meaning | Occurrence | UTF-8 byte limit |
|---:|---|---|---:|
| 1 | Display name | Exactly one, non-empty | 32 |
| 2 | Semantic/display version | Exactly one, non-empty | 16 |
| 3 | Author or publisher | Zero or one | 64 |
| 4 | Launcher description | Zero or one | 160 |

These four unique fields plus their headers and padding total at most 320
bytes. The streaming validator bounds its temporary metadata buffer to that
maximum; larger sections cannot satisfy the existing type/duplicate/length
rules. The outer 4 KiB section-envelope limit is not a reason to allocate 4 KiB
on every loader stack. No valid package or format version changes.

Unknown types make a version 0 package incompatible rather than being silently
interpreted. Required fields may not occur twice.

## Icon section

The version 0 icon section is exactly 568 bytes: a 24-byte descriptor, a 32-byte
palette, and 512 bytes of pixels.

| Offset | Size | Field | Rule |
|---:|---:|---|---|
| 0 | 4 | magic | ASCII `ICON` |
| 4 | 2 | format | `1`, indexed4 RGB565 |
| 6 | 2 | width | `32` |
| 8 | 2 | height | `32` |
| 10 | 2 | palette entries | `16` |
| 12 | 4 | flags | Bit 0 means palette index 0 is transparent |
| 16 | 2 | palette offset | `24` |
| 18 | 2 | pixel offset | `56` |
| 20 | 4 | section size | `568` |
| 24 | 32 | palette | 16 little-endian RGB565 values |
| 56 | 512 | pixels | Row-major, two pixels per byte |

The high nibble is the left/even pixel and the low nibble is the right/odd
pixel. Index 0 is transparent when flag bit 0 is set; the launcher otherwise
draws every palette entry as opaque.

## Segment table

Minors 0 and 4 have exactly three 32-byte entries. Minors 1, 2, and 5 append three
SRAM-alternative entries for a total of six. Every entry uses this layout:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 2 | type |
| 2 | 2 | flags |
| 4 | 4 | file offset |
| 8 | 4 | file size |
| 12 | 4 | memory address |
| 16 | 4 | memory size |
| 20 | 4 | alignment |
| 24 | 4 | reserved, zero |
| 28 | 4 | reserved, zero |

Segment types and required flags:

| Type | Name | Flags | Rules |
|---:|---|---:|---|
| 1 | XIP image | read + execute (`0x0005`) | Address `0x10180000`; file offset and size are 256-byte aligned; file size equals memory size and fits before `0x10400000`. |
| 2 | Initialized data | read + write (`0x0003`) | Address at or above `0x20050000`; file size is non-zero and not greater than memory size; 8-byte minimum alignment. |
| 3 | BSS | read + write (`0x0003`) | File offset and file size are zero; memory follows initialized data without overlap. |
| 4 | SRAM image | read + execute (`0x0005`) | Address `0x20050000`; non-empty and ends at or before `0x20068000`. |
| 5 | SRAM initialized data | read + write (`0x0003`) | Address `0x20068000`; non-empty and contained below `0x20080000`. |
| 6 | SRAM BSS | read + write (`0x0003`) | File offset and file size are zero; follows SRAM initialized data without overlap. |

For each alternative independently, initialized data, BSS, requested heap,
requested stack, and loader bookkeeping must fit below `0x20080000`. Segment
memory ranges within one alternative may not overlap. The XIP entry offset must
point inside type 1; the minor-1/2/5 alternate offset must point inside type 4.

## Relocation table

Minors 2, 4, and 5 have one sorted table of eight-byte entries. Minors 0 and 1 have none.

| Offset | Size | Field | Rule |
|---:|---:|---|---|
| 0 | 2 | location segment type | `1` (XIP image) or `2` (initialized data) |
| 2 | 2 | relocation kind | `1`, add installed-XIP minus linked-XIP address to one little-endian 32-bit word |
| 4 | 4 | offset | Four-byte aligned; complete word lies inside the named segment payload |

Entries are strictly ordered by location segment type and then offset, with no
duplicates. Before accepting a package, PicoOS reads every referenced word and
requires its Thumb-bit-masked value to point inside or exactly at the end of
the linked XIP image. This admits end-marker symbols while preventing the table
from rewriting arbitrary RAM or hardware addresses. The pinned installer applies
the delta while streaming 256-byte pages and then hashes the relocated flash
payload before committing its slot record. Initialized-data relocations receive
the same delta when copied to SRAM.

## Resource directory

Minor 5 has one sorted table of 80-byte entries. Other minors have no resource
table or payloads. Each resource remains in the validated source `.capp` on SD;
it is not copied into an executable flash extent or the application SRAM arena.

| Offset | Size | Field | Rule |
|---:|---:|---|---|
| 0 | 2 | name size | 1–64 UTF-8 bytes |
| 2 | 2 | flags | Zero |
| 4 | 4 | file offset | Four-byte aligned payload offset |
| 8 | 4 | file size | Exact stored byte count; zero is permitted |
| 12 | 4 | reserved | Zero |
| 16 | 64 | name | `name size` bytes followed by zero padding |

Names are relative `/`-separated paths. They may not begin or end with `/`,
contain an empty, `.` or `..` component, a backslash, NUL, C0 control, or invalid
UTF-8. Entries are strictly sorted by ASCII case-folded name; two names equal
under that fold are rejected. Payloads may not overlap any package section or
one another. The launch digest covers the directory and chunk index. Each chunk digest covers its payload bytes.
Version 0 does not define resource compression, enumeration, or executable
resource content.

## Installation and launch

The exact version 0 validity-record bytes and interruption behavior are defined
in `docs/CACHE_FORMAT.md`.

1. Validate the SD header, metadata, icon, section layout and ABI.
2. For a matching pin, authenticate the published package digest, code ranges,
   and startup bytes outside the code images against the launch tag saved at
   pin installation. Verify the relocated code in flash and launch it. This
   skips all SD code reads, including relocation target reads in XIP. Resource
   payloads remain checked on demand. On a miss, perform normal SD validation.
   Pins from earlier builds acquire a tag after one full validation and a
   comparison of relocated SD code against the installed pin.
3. For minor 1/2/5 without a matching pin, select the SRAM alternative, clear the
   app arena, copy its code and initialized data, zero BSS, and perform no flash
   mutation.
4. For XIP-only execution, compare the installed-cache identity and digest.
   Reuse it when identical.
5. Otherwise journal an invalidation, erase the required XIP payload sectors,
   and program 256-byte pages using the Pico SDK's flash-safe mechanism.
6. Hash the installed XIP bytes and compare them with the package segment.
7. Append a cache record containing application ID, executable digest, payload
   size, and record CRC as the final installation operation. The executable
   digest is SHA-256 of the unrelocated XIP segment; changing only resources
   changes the complete package digest but does not rewrite byte-identical code.
8. Copy initialized data to its SRAM address, zero BSS, allocate heap/stack inside
   the app arena, and construct `CalcLaunchInfo`.
9. Enter the application runtime trampoline, which runs C/C++ initializers,
   calls `calc_main`, runs destructors, and returns a `CalcResult`.
10. Restore shell display/input/resource state and return to the launcher.

On boot, the shell treats the cache as executable only when the record validates
and the installed payload matches its recorded digest. An interrupted or corrupt
cache is ignored and can be rebuilt from SD.

## Required rejection behavior

Readers reject unsupported versions, target/execution IDs, unknown flags or
metadata types, invalid UTF-8, duplicate required metadata, non-zero reserved
bytes, bad alignment, arithmetic overflow, overlap, ABI mismatch, segment layout
violations, malformed/unsorted/out-of-range relocations or resources, unreasonable memory
requests, or a SHA-256 mismatch. A rejected package is not displayed as
launchable and is never partially installed.
