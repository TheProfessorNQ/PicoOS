# PicoOS Package Security Decision

Status: pre-1.0 decision for the private/development application model.

## Decision

The version 0 `.capp` candidate provides **integrity checking, not publisher
authentication**. Its SHA-256 seal detects accidental damage and ensures the
bytes installed into the managed flash cache are the bytes that were validated,
but anyone who can replace a package can create a new valid hash.

PicoOS 0.x therefore treats installed native applications as trusted local
software. It does not show a “verified developer” claim, and application IDs are
data-ownership identifiers rather than security identities. This is appropriate
for development, personal apps, and deliberate sharing with the user's brother.
It is not an acceptable trust model for an unattended public app store.

Before PicoOS enables remote package retrieval, unattended catalog updates, or
installation from unknown publishers, authenticated packages must be designed
as a new package-format version with a firmware trust store and explicit user
policy. Version 0 will not silently reinterpret reserved fields as a signature.

## Threats and current coverage

| Threat | Current response |
|---|---|
| Truncated, corrupted, or partially copied package | Strict bounds/format validation and SHA-256 rejection. |
| Power loss while installing executable pages | Erase-first, verify, and commit-last managed cache record. |
| Package changed after metadata was displayed | Installation checks the complete package. Launch checks executable content, metadata and the resource digest index. The OS verifies resource chunks as it serves them. |
| Two packages claim one data owner | Whole-tree duplicate-ID audit blocks both packages. |
| App fault or stale/corrupt cache | Fault attribution, safe mode, and cache-record recovery. |
| Malicious package deliberately rebuilt with a valid hash | **Not prevented.** Only install apps from a trusted source. |
| Malicious trusted native app exploiting firmware or direct CPU access | Not isolated by version 0; the RP2350 has no desktop-style process boundary here. |
| Rollback to an older but valid vulnerable app | Not prevented; version display and release records are informational. |
| Compromised future publisher key | Requires revocation/key-rotation design before signing ships. |

## Requirements for a future authenticated format

The signing design must cover the complete immutable package, bind the package
format and application ID, identify a trusted signing key, define key rotation
and revocation without requiring a working network, and present understandable
unsigned/unknown/revoked states. It must also define rollback policy and a
recoverable way to update the firmware trust store.

A signature would establish who authorized the bytes; it would not make native
code memory-safe or grant process isolation. Parser hardening, scoped services,
fault recovery, and an explicit user trust decision remain necessary.

## Distribution rule for 0.x

- Build packages from reviewed source with the pinned toolchain.
- Transfer packages through a deliberate local channel and retain checksums.
- Do not label packages as signed, verified, authenticated, or sandboxed.
- Keep automatic download and automatic resident-firmware flashing disabled.
- Revisit this decision before any public catalog or third-party package feed.
