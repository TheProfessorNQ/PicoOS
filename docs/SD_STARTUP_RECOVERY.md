# SD startup recovery

Implemented 2026-11-19 after a Settings-only startup following battery-only use
and USB reconnection, mainboard USB-C first. The failed boot log was unavailable;
electrical timing versus the exact failed card command is not established.

## Ownership and behavior

- Try the SD mount three times during startup, 500 ms between failed attempts.
  Each attempt resets the SPI/card initialization state, checks the filesystem,
  opens and reads the root and app directory, and closes the test directories.
  A missing `/apps` directory is allowed; corrupt/unsupported media is never
  formatted. Failed mounts are unregistered rather than left available to
  implicit FatFs initialization through a catalog scan.
- If still unavailable, show resident Settings and `SD UNAVAILABLE - AUTO RETRY`.
  The catalog performs no SD I/O and no SD app can launch in this state.
- Retry at five-second intervals after the previous attempt completes, only
  while the catalog is visible, diagnostics/Settings are closed, the worker is
  idle and no USB transfer or remote-input session is active.
- On the first successful mount, restore OS settings, printer/share catalogs,
  clock configuration, configured Wi-Fi/TCP, gated printer/file-exchange
  backends, package resources, document/file APIs, USB maintenance and launcher.
  Preserve the current safe-mode decision. No reboot or flash mutation needed.
  Loading saved settings replaces any unsaved no-SD Settings preview.
- Once a volume has been admitted, this recovery policy stops. It does not
  remount under open application/worker handles or implement card hot-swap.
  Later I/O errors remain ordinary service failures with their existing cleanup.
- An incomplete first launcher scan gets up to three idle rescans, without
  remounting, and an explicit catalog warning if still incomplete. This does
  not override identity-audit or package-validation failures.

Logs identify `sd_startup` attempt/phase/FatFs result, `sd_recovery`, restored
service state and `sd_catalog` retry completion. No credentials are logged.

## Verification route

`calc_storage_startup_tests` exercises the real mount helper's failures and
closure/unregistration behavior plus the recovery scheduling/idle/success latch.
`calc_saved_catalog_tests` verifies that unavailable storage exposes Settings
without making FatFs calls, and normal catalog operation resumes when admitted.

The standard-board restricted storage build supports
`scripts/firmware.ps1 -StorageProbeFailures 5` with its exact fixture header and
`-ValidationFeatures storage`. The first three startup and two idle attempts
fail deliberately; the next attempt uses the real card. This is a separate
`-sd-retry5` build directory, optionally with `-RemoteUiTest`. Nonzero injection
is rejected for ordinary firmware; ordinary images omit the injection code.
Restore the non-injected image after the proof. Injected failures demonstrate
the software recovery path, not the original electrical cause.

Device results, hashes and remaining physical checks belong in
`../proofs/SD_STARTUP_RECOVERY_2026-11-19.md`.
