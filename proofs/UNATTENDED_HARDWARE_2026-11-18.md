# Unattended follow-up — 2026-11-18

## Scope and preservation

User left the standard Pico 2 W PicoCalc connected and authorized independent
testing/development. Factory keyboard firmware remains installed, batteries are
out, both USB cables connected, W5500 disconnected. No printer jobs, physical
power cuts, keyboard-controller flashing or accessory admission are part of
this session. Calculator's logical Slot 2 and all user files are preserved.

Verified full 4 MiB backup:
`build/hardware-backups/2026-11-18-unattended/before-unattended.bin`.
SHA256 `0FE62D412F6334FA59AB6BA6F096EDE40508243B0105359DCCB27CCC184332FA`.
Read-only independent inspection finds journal generation 60, 16 CRC-valid
snapshots, hash-valid transient Loader Check and Calculator Slot 2 (units 1–4,
228352-byte payload); no disposable pins. Baseline controlled restart on
23C937CF reports display/keyboard/radio/storage ready, settings sequence153,
fault0 and no safe mode. Minimum free shell stack7976, heap24024, keyboard2744.
Evidence: `build/unattended-backup.log`, `build/unattended-baseline-boot.log`.

## Keyboard startup recovery

Code review found that a single failed initial probe permanently prevented
keyboard worker creation and shell input. Startup now retries probing and worker
allocation once per second, stops retrying after success, and reads the
non-consuming factory ID/state register instead of the event FIFO. Synchronous
polling remains usable if worker allocation fails. Backlight configuration and
battery refresh resume on detection. This does not establish the electrical
cause of the earlier failed startup or add runtime held-key resynchronization.

Host startup/input/catalog regression: 3/3 PASS. The dedicated startup test
checks delayed detection, failed worker allocation, cadence and no duplicate
worker. A separately built restricted image injects three rejected probes;
physical result and final restored image are recorded below.

## Interrupted flash software proof

The actual pinned store passes **414** interrupted-write cases covering pin
replacement, removal and durable defrag intent, with both fresh and rotated
journals. Each mutation fails before changing bytes, after half the modeled NOR
operation, or after completing it but losing acknowledgement. Recovery permits
only complete old/new code or a non-executable empty/pending record. Neighbor
identity is retained; retries restore hash-valid target and neighbor.

The actual Loader/PackageFile compaction path passes **102** interruption cases.
A fresh Loader resumes defrag from persisted flash, retains the app identity,
leaves resident flash unchanged, and matches independently completed relocation
and payload hash. No production store algorithm changes were needed for these
tests. This is a deterministic host NOR model, not physical brownout evidence;
the supervised physical interruption gate stays open.

Targeted startup/pin/compaction/USB protocol/storage tests: **5/5 PASS**.
Logs: `build/unattended-recovery-host-build.log`,
`build/unattended-recovery-host-tests.log`; CTest detailed output reports counts.

## USB redraw refinement

Read-only USB sessions from the catalog now change only its footer and preserve
folder/search/selection. Shared-file writes also leave the catalog unchanged.
App publication, removal, folder changes and app-target journal recovery mark
the catalog dirty before potentially visible side effects. Cancellation and
failed cleanup retain that flag until refresh. App changes still rescan; leaving
other resident pages may require complete restoration. OPEN/write/CLOSE within
one input poll cannot hide a necessary refresh. Host actual-adapter tests cover
read/staging/shared activity, rejected and validated packages, app removal,
folder changes and recovered app journals. Human visual acceptance remains open.

## Device results

Injected storage UF2 SHA256
`B0328A1C47BDFC2BA3B54591A4FF506C2CCDC63769F2B89F3122131E1C7FD2A2`
loaded with full readback verification. USB records all three rejected probes,
initial keyboard=failed, then `keyboard_startup ready=yes worker=yes` and
`caps_lock=off` without a keypress/restart. Shell free7968, heap24024,
keyboard2744, maintenance2792. This directly proves recovery on the physical
PicoCalc with factory STM32; it does not prove physical typing or a real voltage
sequencing failure. Logs: `unattended-keyboard-injected-final-build.log`,
`unattended-keyboard-injected-flash.log`, `unattended-keyboard-injected-boot.log`
in `build/`. The test image is not distributed.

Restored non-injected storage UF2 SHA256
`134DA325DC22F9DA1651B9BBF9507FC00E1F6503E6BB199C71B2C1AD5ACB6C13`,
BIN1072784, libc headroom50984. Ordinary standard BIN1042168/headroom51052;
both stack/flash safety gates pass. Both BINs grew1688 bytes from the prior
name-fix build. Storage boot: display/keyboard/radio/SD ready, settings153,
fault0/no safe mode, keyboard worker running. No injected failures appear.

Host full suite132/132 PASS (`build/unattended-full-host-tests.log`). A later
change admits only FILES/RESOURCES/LOADER under storage validation's USB test
mask; both affected USB suites pass afterward. Unknown paths, printer/network/
PSRAM commands remain denied. Fixed paths and exact fixture seals are still
enforced by the loader; ordinary firmware's test mask remains zero.

One hardware pass of each named fixture plus ten alternating rounds gives33
successful native launches/returns: Files Check and Resource Check in SRAM,
Loader Check reusing transient XIP. All status0/app0. Heap24024 remains steady;
minimum free shell stack4792, keyboard2736, maintenance2776. Logs:
`build/unattended-native-FILES.log`, `unattended-native-RESOURCES.log`,
`unattended-native-LOADER.log`, `unattended-native-soak-device.log`.

USB70,001-byte pattern upload/download matches SHA256
`C85A1BE3F6188BCF75D99A76B840EB7C8A3FDE0C9593A40CEF6612E69E6B8E22`;
temporary remote file removed with matching hash. Five cases against a separate
randomly named disposable19-byte file preserve its original bytes: CANCEL,
bad checksum, replayed sequence then CLOSE,22-second idle timeout, and client
disconnect. Each reopens and downloads independently; final hash-matched removal
succeeds. No card power was interrupted. Evidence:
`build/unattended-usb-recovery-results.log`,
`build/unattended-usb-recovery/` and its local test script
`build/unattended-usb-recovery.ps1`.

## Final handoff

Final full4MiB backup/readback PASS:
`build/hardware-backups/2026-11-18-unattended/after-unattended.bin`, SHA256
`50A9E001B89135F27E9F5CE519D1F98C238C454A22CC69C24A608DFE7A0695DE`.
Every byte from0x120000 through0x3fffff matches the pre-session backup (region
SHA256 `282FE57EB485E29A18EB70610142DE854EB3A038E7FC2EDA89D871A620B972A8`).
Independent inspection again finds journal generation60, Calculator Slot2
units1–4 and transient Loader Check, both payload hashes valid. No flash pin,
allocation or cached code changed during this session. Evidence:
`build/unattended-final-backup.log`, `build/unattended-flash-preservation.log`.

Final controlled restart is clean with all devices ready, settings153, fault0,
no safe mode, Caps Lock state readable and worker stack nonzero. Idle shell
minimum free7968, heap24024. Evidence: `build/unattended-handoff-boot.log`.
Device remains at the launcher, with non-injected storage134DA325 installed.
Both ordinary/storage CMake caches explicitly record probe failures=0.

Updated `outputs/PicoOS Controls Test - Pico 2 W.uf2` matches the installed image.
`outputs/PicoOS Controls Test.zip` SHA256
`F59F7D41FF467BC1D81C5FB27FFAC4ABADBB91CF5EA24756C3E1AA6003F5CE7E`;
all27 manifest members verified from inside the ZIP. Kit docs were refreshed.
No injected firmware, live credentials or hardware backups are packaged.

Human checks still needed: keyboard input on restored
firmware and USB footer-only transitions while watching the LCD. Do not repeat
the already passed normal pinning/defrag/edge suites. Deliberate physical flash
power-loss acceptance, accessory wiring/sharing, Bluetooth target interaction
and custom STM32 flashing remain separate supervised work.
