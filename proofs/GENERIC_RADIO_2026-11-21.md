# App-defined Bluetooth, demand radios and flash layout4

2026-11-21. Standard Pico 2 W only. Software/cross-build evidence; no device
access, physical radio measurement or published artifact replacement.

## Decisions and implementation

- The MODUS requirements are an example an app must be able to express. They
  are not a justification for an OS-hardcoded application profile. ABI0.24
  accepts bounded copied GATT definitions (four services, eight characteristics,
  eight static descriptors) and app advertising data. The OS builds ATT records,
  generates CCCDs and owns connections, queues, subscription events and cleanup.
- Dynamic per-characteristic Read/Write/Write Without Response/Notify operations
  use indices, not application callbacks. RX/TX retain20-byte chunks and explicit
  backpressure/faults; initial/readable/static descriptor values allow128 bytes.
  Generic app schemas use derived unbonded static-random identities to separate
  central-side GATT caches. This is not a cryptographic identity guarantee.
- MODUS/Nordic UART UUIDs are in the app/test example header, absent from the
  resident generic service. Actual ATT parser tests also supply unrelated
  services/characteristics and a read-only descriptor; they check copied values,
  characteristic-indexed subscriptions/notifications and a changed identity.
- Wi-Fi owns bounded boot/six-hour time synchronization and service leases for
  TCP, printing, discovery and SMB. New requests wake the station; overlapping
  owners retain it. Last demand allows15 seconds before station shutdown.
  TCP/print wait asynchronously; worker services wait with cancellation/timeouts.
- Bluetooth initializes asleep, wakes for profiles/scans/pairing, and powers off
  after15 idle seconds. Wake during power-off is queued until OFF completes.
  Neither radio deinitializes the shared CYW43 chip underneath the other.
- User-authorized resident reservation1.5MiB: code1408KiB hard/1392KiB engineering,
  journal64KiB, bonds8KiB, reserved56KiB. App region2.5MiB includes512KiB transient
  and32 persistent64KiB units. Logical pin count remains29. PAS4/PAC4 rejects old
  journals; all27 app manifests/packages requireABI0.24 and newXIP0x10180000.

## Verification

- Full host run:184/186 initially passed. Two launcher/resource fixture packages
  were stale because the explicit `calc_tests` generation target had not run.
  Built that target; both failed tests then passed. All186 checks are passing,
  with no suppression or weakened limits. Logs:
  `build/generic-radio-all-tests.log`, `build/generic-radio-test-fixtures.log`,
  `build/generic-radio-test-rerun.log`. Full run121.13 seconds; rerun0.31 seconds.
- Focused16-test pass before final whole-suite verification includes actual
  device Bluetooth/ATT handling, demand manager, clock/station lifecycle,
  Wi-Fi TCP/print cancellation/association and flash allocation/compaction.
  New tests check independent leases, idle cutoff, bounded startup retry,
  scan wake, periodic time wake, active Bluetooth ownership and shutdown races.
- All27 native apps rebuilt and stack/package checks passed. BLE Data Check:
  12,192-byte package; entry3072+helper24+8192 reserve <=16384-byte stack.
  `build/generic-radio-apps.log`; packages in `build/apps-pico2w/packages`.
- Combined candidate command: `scripts/firmware.ps1 all -Configuration Release
  -Target pico2w -Stage2FixtureHeader firmware/profiles/everyday.hpp
  -ValidationFeatures storage -ScreenCapture -BluetoothData -ControllerUpdate`.
  BIN1,188,212 bytes; resident libc headroom49,204 bytes (minimum49,152 unchanged).
  Firmware stack, flash-worker and allocator checks pass. Dynamic GATT/profile
  storage is about5.5KiB while owned; static reserve is not runtime acceptance.
  UF2 SHA256 `192DC7F49570953CDFC9E2CB0548EB0A7219F480B94286481BE4D52719246782`.
  Log `build/generic-radio-firmware.log`.
- Ordinary everyday standard-board build (same command without BluetoothData/
  ControllerUpdate): BIN1,161,396 bytes, libc50,968 bytes; all firmware limits
  pass. UF2 SHA256
  `960062C4D7C784A539C43692CFEA0AF76C01DF0BA6AD1047A506E8FC0C4ABA3A`.
  Log `build/generic-radio-ordinary.log`.
- Separate radio lab cross-build passed: BIN593,344 bytes. UF2 SHA256
  `756B505B98D47DC1A66C603FEA5E1A4185E4E49566D691CC5B0F7E06A06D730E`.
  Command `scripts/bluetooth-lab.ps1 all -Configuration Release -Target pico2w`;
  log `build/generic-radio-lab.log`. No lab image was flashed.

## Installation and remaining work

User clarification after this build: development test data and pins are
disposable. Full-flash/SD backup, pin inventory and migration are not required.
Use the clean initialization and coordinated firmware/app replacement in
`docs/FLASH_LAYOUT_UPGRADE.md`; pins may start empty and test bonds may be reset.
No installation was performed by this documentation correction.

Published everyday UF2 SHA256 remains
`CFC4F738BAB4F079371758F79183891C2CCA33F25FD45FB85378B8D137467632`;
published controller candidate SHA256 remains
`66AFD3356A60B6DE63579A4321FCBDF5976080AC2B235688792FA54F6`.

This supplies a generic unpaired BLE peripheral server, not every Bluetooth
profile. Public app HID output/target bindings, ordinary Bluetooth Settings/
admission and general shutdown UI remain implementation work. Controller
firmware is unchanged in this session. Grouped physical tests must cover Windows
enumeration/cache changes, transfers/pacing/reconnect/exit, radio demand wake,
idle/current/coexistence and runtime heap/stack margins. Existing controller
recovery/RTC/power acceptance remains separate. No broad repeated app test suite
is requested from the user by this change.
