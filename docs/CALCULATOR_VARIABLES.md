# Calculator Shared Variables — CVAR Version 3

Calculator publishes its typed named variables to the shared-files namespace
owned by application ID `7e7b4e2a-6e53-4a32-9d0c-4e06f2fa2143`. The record
name is `variables.cvar`. It is atomically replaced after every successful
evaluation and accepted list/variable edit, so another trusted application
sees either the previous complete record or the new complete record.

The shared record is stored on the SD card. PicoOS maps the namespace to private
OS state at `/picoos/records/<32 lowercase application-ID hex digits>/`, but
applications must use `CalcSharedFilesApi` and must not construct that physical
path. The public `/shared` directory is the separate user/app file-exchange
space.

All integers and IEEE-754 binary64 values are little-endian. Readers decode
bytes explicitly rather than casting file bytes to a structure. Versions 1 and 2 are
intentionally incompatible and rejected; this is a pre-final format cleanup,
not a migration promise.

## Header

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | ASCII `CVAR` |
| 4 | 2 | Format version, `3` |
| 6 | 2 | Header size, `16` |
| 8 | 4 | Total record size including the final CRC |
| 12 | 2 | Entry count, at most 49 |
| 14 | 2 | Reserved, zero |

## Entries

Each variable or `ANS` entry begins with this eight-byte header:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 1 | Kind: `0` named variable, `1` `ANS` |
| 1 | 1 | Value type: `0` number, `1` numeric list, `2` UTF-8 string, `3` complex, `4` real matrix |
| 2 | 1 | Name byte count; `1`–`24` for kind 0, zero for `ANS` |
| 3 | 1 | Matrix rows (1–5 for type 4, zero otherwise) |
| 4 | 2 | Item count for number/list or byte count for string |
| 6 | 1 | Matrix columns (1–5 for type 4, zero otherwise) |
| 7 | 1 | Reserved, zero |

The variable name immediately follows the header without a terminator. Names
begin with an ASCII letter or underscore and continue with ASCII letters,
digits, or underscores. Lookup is case-insensitive, duplicate folded names are
invalid, and the stored spelling is retained for display. `ANS`, `PI`, `EULER`, and `i` are reserved and never appear as ordinary named entries.

A number has count 1 followed by one finite binary64 value. A list has count
1–32 followed by that many finite binary64 values. A string has a byte count
of 0–96 followed by exactly that many well-formed UTF-8 bytes; no terminator is
stored and C0 control bytes are invalid. A complex value has count 2 and stores
real then imaginary binary64 components. A matrix has count rows×columns and
row-major binary64 elements. Every number must have absolute magnitude below
1e100; infinity and NaN are invalid.

The final four bytes are a standard reflected CRC-32 (polynomial
`0xEDB88320`) over every preceding byte. Readers reject unsupported versions,
unknown kinds or types, invalid/reserved names, duplicate entries, bad counts,
non-finite numbers, malformed UTF-8, nonzero reserved fields, truncated or
trailing bytes, and CRC failure. A failed read leaves the destination unchanged. Launch starts from an empty
table, preserves the unreadable record, and disables writes. Home F9 twice
explicitly saves the old bytes to `variables-recovery.cvar` before replacing
the active record with an empty v3 store. It refuses to overwrite an existing
recovery copy. Merely launching never writes over an incompatible record.

Calculator 0.9 keeps UI preferences such as angle/complex mode, numeric display, graph workspace, and named columns in its private
recoverable `calculator.pset` file. They are not mathematical variables and do
not belong in the cross-application `CVAR` record.

Calculator 0.7.1 validates CVAR in two passes: bounded entry descriptors are
checked first, then decoded directly into the destination. Malformed input
leaves the destination unchanged; launch starts with an empty table. This
preserves whole-record validation without a second State on the task stack.
The input must remain immutable and separate from the destination during decode.

Calculator 0.9 evaluates and edits into a static candidate State, atomically
replaces CVAR, then commits the candidate to live memory. A failed write cannot
advance a list/matrix cell or change the old variable/ANS. Other trusted apps
use CalcSharedFilesApi.read with the owner ID above and decode this record;
they do not need an additional Calculator-specific OS ABI. UI settings are
not shared variables. The schema remains explicitly provisional.
