# Mainboard PSRAM foreground lifecycle — 2026-11-18

Software verification only, standard Pico 2 W. No device connection, flashing,
PSRAM traffic or physical F10 test. ABI 0.20 and all package contracts remain
unchanged. The public app API and physical-profile activation are still absent.

## Implemented

- `BufferedBackend` now has an optional matched open/close pair. The bank
  acquires its lease and transaction before opening a provider, and publishes
  the allocation only after initialization succeeds. Open failure always
  attempts close, including partial initialization. No handle escapes on failure.
- Read/write and lifecycle callbacks execute outside the metadata critical
  section while holding a memory transaction. Reentrant reset is refused.
  Normal release closes the provider before ending the transaction/releasing
  its lease. Close failure retains both; further data use and profile changes
  are blocked until explicit cleanup succeeds. Reset can retry unpublished
  failed allocations and is idempotent after successful cleanup.
- `app::MainboardMemory` connects the real PSRAM engine/protocol to the bank.
  Acquisition opens PIO and performs reset/ID admission; all app-buffer accesses
  pass through grant validation and the serial driver. Release invalidates
  device state and closes PIO under the owned transaction. Session begin binds
  callbacks without probing or allocating. Fresh sessions explicitly recover
  a previously closed failed provider; stale handles cannot affect later apps.
- `Services::begin_package_resources` starts the foreground memory scope.
  `Services::restore_after_application` resets it and propagates failure while
  still cleaning up other services. The normal `ApplicationSession`/Runner
  path calls this after joining the foreground task. Cooperative F10 already
  returns through that same path; no asynchronous revocation is introduced.
  Fault/watchdog resets still use reboot recovery rather than attempting this
  graceful teardown inside an exception handler.

The private provider serializes its owner; it does not promise arbitrary
concurrent calls. Transfers are synchronous and retain no app pointers after
return. A failed close therefore retains hardware ownership, not a borrowed
buffer that the launcher could free. A subsequent launch retries cleanup before
opening its scope and is refused if that fails. Public acquisition/recovery
behavior must be documented when the ABI is added.

## Host verification

Full host build and **122/122 tests pass**, 11.96 seconds:
`build/psram-lifecycle-host.log`.

- `calc_buffered_memory_lifecycle_tests` checks open-before-publish, partial
  initialization rollback, paired callback validation, no I/O on admission
  refusal, reentrant cleanup rejection, failed close retaining ownership,
  blocked profile changes/data use, retry, failure with no published handle,
  explicit recovery and stale-handle protection.
- `calc_mainboard_memory_tests` compiles the real foreground adapter, bank,
  serial protocol, PIO HAL and application-scope template against fake
  peripherals. It exercises PIO exhaustion, ID-transfer timeout, successful
  read/write call paths, grant limits, transfer failure, normal return,
  modeled cooperative F10, later launch-preparation failure and repeated
  cleanup. Every successful PIO claim is removed exactly once.
- Existing full-bank data, shared-ownership, PIO timing, HAL, foreground-exit,
  application-session, package/loader and app tests remain green.

The lifecycle test's peripheral returns a fixed sample; it does not establish
physical data retention or test an actual user pressing F10. The separate
protocol/bank simulations retain their prior integrity coverage.

## Firmware verification

Ordinary standard Release build passes stack, flash-safety and memory gates:
`build/psram-lifecycle-firmware.log`. BIN 1,035,000 bytes; libc headroom 50,064
bytes. UF2 SHA256
`7355677BB20FC092E6CB3690ACD61FB1CDCC424AFF4D209805FB82E74925391D`.
Ordinary native-app-disabled builds can garbage-collect the actual session
entry/exit paths. The combined native-app configuration also PASSED all build,
stack, flash-safety and memory-budget gates: `build/psram-lifecycle-combined.log`.
BIN 1,073,080 bytes; libc headroom 49,944 bytes; shell frame 1,296/2,048 bytes.
UF2 SHA256 `34644A129CEC5566FA25D43F12FCF5820FCCD0815213A2AD50E151A4E2CB895D`,
at `build/firmware-pico2w-validation-combined/picoos.uf2`. Symbol inspection
confirms foreground begin/restore, hardware open/close and identity initialization
are retained in this configuration. This is still not a public-service footprint
or runtime high-water measurement; acquisition/ABI wrappers remain to be added.

No artifact is published or flashed by this check. The prepared E93FA817 kit,
installed demo and saved restore remain distinct from these build-directory
images. Rehashed demo6733099A/restoreF3EC2829/prepared-kitE93FA817 unchanged.
Unknown connector profile still prevents any PSRAM initialization.

## Remaining offline work

Public buffered-memory ABI/SDK; Windows emulator provider and native conformance
app; restricted, non-persistent connector-profile admission and diagnostics.
The aligned W5500 transport is still a separate implementation task. Physical
identity/full-range/timing/retention/load and cleanup acceptance remain required.
