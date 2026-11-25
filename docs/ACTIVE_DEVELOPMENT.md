# Active development beyond the coordinated candidate

Authorized 2026-11-21: work on the remaining overall development, not an
artificial Monday-only scope. RS-232 is explicitly deferred. Universal Remote,
Gage appearance and Pimoroni Plus remain deferred by earlier user instructions.
The completed candidate in outputs/PicoOS Monday Candidate - 2026-11-21 is
preserved as a coherent baseline; later work must be built and packaged together.

## Implementation queue

- [x] App-requested RP2350 GPIO and GP28 ADC; explicit header ownership mode,
  simulator, cleanup, documentation and coordinated ABI0.27 package verified.
  See ../proofs/APP_GPIO_2026-11-21.md. Physical GPIO acceptance remains pending.

- [x] Hostname lookup through the selected network, preserving Ethernet-first
  fallback, bounded cancellation, and no replay of established connections.
  Include app entry/profile handling and simulator; DNS settings alone are not
  an implementation. No implicit public DNS override on isolated networks.
- [x] Extend public HID output with gamepad reports and neutral-state cleanup.
- [x] BLE client service for discovery/read/write/subscription of app-selected
  peripherals; copied data, bounded queues and explicit ownership.
- [x] External Bluetooth keyboard/controller input using HID host support.
- [x] Bluetooth RFCOMM serial and Classic HID roles, with measured footprint,
  explicit targets, cleanup and counterpart-independent transport tests.
- [x] Review actual STM32 board nets for optional GPIO. Implement only verified
  available channels; an unclassified pad must remain unavailable. Record an
  exact blocker if the board offers none or physical routing is uncertain.
- [ ] Corrected J702 follow-up: review exposed PA9/PA10/PA11/PA12 ownership,
  UART/USB switch isolation and recovery conflicts for optional GPIO channels.
- [x] Investigate printer discovery restart using current code/fault evidence.
  Record what can and cannot be proven without the user's printer/Calc.
- [x] Reconcile current work queues, separating old evidence from current tasks.

Checked implementation items have focused host proof and standard-board cross-
build evidence, not physical acceptance. Final192/192 host tests,27 native builds/
stack checks, combined firmware and ABI0.26 package verification pass; see
../proofs/EXTENDED_OS_2026-11-21.md. Contracts: HOSTNAME_LOOKUP.md,
BLUETOOTH_CLIENT_SERVICES.md, BLUETOOTH_HID_API.md. External HID input exposes raw
reports/descriptors to its app; it does not inject global keyboard events.

STM32_GPIO_INVENTORY.md corrects the earlier mistaken routing conclusion: J702
exposes four controller pins sharing UART/USB paths. Their GPIO ownership review
is reopened; the allowlist remains empty pending admission. Printer review found existing bounded
discovery scratch/stack and prior recovery fixes, but no current fault trace
establishing the home restart's cause. Do not claim that incident fixed.

## Hardware-dependent work carried forward

Combined controller recovery/input/RTC/power acceptance, Bluetooth counterpart
interoperability/runtime memory, simultaneous PSRAM/W5500 admission, and observed
printer/physical link failures require their specific hardware. They are not
closed by host tests. Do not add repeated whole-project test matrices.

Windows screenshot application is already built and offline-checked; only live
capture acceptance remains. Existing screenshot/transfer services are implemented.
