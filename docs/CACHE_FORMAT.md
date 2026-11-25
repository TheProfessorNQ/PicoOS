# Managed Application Cache and Allocation Table, Version 2

Status: **Implemented and host power-failure tested; RP2350 flash adapter
cross-built but not yet physically exercised.**

PicoOS keeps authoritative `.capp` packages on the SD card. Small hybrid apps
normally run from SRAM. When XIP is required, PicoOS installs the executable in
the unified application flash store described in
`PERSISTENT_APP_STORE_PLAN.md`.

## Transient extent

The replaceable cache always starts at flash offset `0x00140000`, XIP address
`0x10140000`. Its head is 512 KiB and it may borrow the following 64 KiB
allocation units, retaining a portable maximum of `0x002c0000`
bytes. A pin in a required adjacent unit causes a safe `no_space`
result; the user must unpin it. PicoOS never silently evicts a persistent app.

Validity is represented by the global `PAS3` allocation-table snapshots in
flash offsets `0x00120000..0x0012ffff`. The pre-final map change deliberately
rejects packages linked for the former `0x10101000` address; all in-repository
packages are rebuilt for `0x10140000`.

## Transient record

The transient entry is table entry zero. It contains payload size, unit
count, even entry offset, ABI version, XIP address, application ID, package
SHA-256, and installed-payload SHA-256. Every structural field, extent bound,
identity field, table CRC, commit footer, and optional payload hash must validate
before execution.

The snapshot byte format and power-loss rules are specified in
`PERSISTENT_APP_STORE_PLAN.md`. All integers are explicitly decoded as
little-endian; untrusted flash bytes are never cast to a C or C++ structure.

## Replacement sequence

1. Validate and hash the source package and executable payload.
2. Reuse only when identity, package digest, geometry, and payload digest match,
   and re-hashing installed flash confirms the payload.
3. Verify that every required adjacent unit is free of pins.
4. Commit a snapshot without the prior transient entry before payload erasure.
5. Erase, program, read back, and SHA-256 verify the new payload.
6. Commit the new transient entry as the final flash mutation.

If power fails before step 4, the previous complete app may remain usable. At
or after step 4, incomplete bytes have no valid table entry and are ignored.

## Verification status

`calc_cache_tests` emulates NOR erase and one-way page programming, verifies
cache reuse, snapshot rotation, corruption handling, and interruption at every
replacement mutation boundary, including a torn page. `calc_pinned_store_tests`
verifies that transient borrowing and persistent extents cannot overlap. These
tests do not substitute for physical flash testing on either board.
