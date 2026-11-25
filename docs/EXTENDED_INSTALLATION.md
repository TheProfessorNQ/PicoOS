# Extended OS candidate — 2026-11-21

Software candidate for standard Pico 2 W, ABI0.26 / flash layout4. This set adds
route-specific hostname lookup, BLE GATT client, BLE/Classic external HID input,
Classic RFCOMM, and BLE/Classic keyboard/mouse/media/gamepad output. It also
includes the existing combined STM32 build53540106/protocol1.3, unchanged.
RS-232, Universal Remote development and Pimoroni Plus remain deferred.

No hardware was flashed to prepare this package. Host tests and cross-builds do
not establish physical acceptance. The earlier Monday candidate remains intact
as a separate, coherent ABI0.25 baseline.

## Installation

Use `PicoOS - CLEAN INSTALL - Pico 2 W.uf2` for a clean development installation:
it writes all 4 MiB and clears pinned apps, caches, journals and Bluetooth bonds.
The user has authorized discarding development data/pins. Use the ordinary
same-layout UF2 only when the installed board already uses layout4; it does not
convert an older flash layout. Neither image is for an RP2040 or Pimoroni Plus.

Replace SD `apps` with this set of 27 matching packages. Keep `shared`, app data
and useful network/printer/share configuration. Do not mix ABI0.25 and ABI0.26
packages or leave duplicate old app folders. TCP profiles now support hostnames;
SSH's provisional vault format changed, so old saved SSH profiles may need to be
entered again. Existing raw IPv4 endpoints remain supported.

The controller procedure and its three grouped acceptance passes are in
`docs/MONDAY_INSTALLATION.md`. That preserved document describes the ABI0.25
baseline; use **this package's ABI0.26 firmware and apps together**. Its controller
build, factory-recovery requirement and physical admission rules are unchanged.
Do not flash an application-only controller image as the initial installation.
The PCU is intentionally outside `sdcard/shared`; packaging must not trigger an
automatic update. Initial controller installation still needs the normal
ROM-loader procedure and verified exact-unit factory recovery image.

## Acceptance still needed

Group new Bluetooth checks by available counterpart: explicit pairing/alias,
connect, representative ordered input/output, close/reopen and memory high-water.
Classic HID is outgoing/report-mode only; legacy PIN-only Classic devices are
not admitted. External input reports are app-owned, not global key injection.
Use the API documents for exact bounds and limitations. No new physical accessory
or STM32 GPIO pin has been enabled by this package.

Check hostname resolution on configured Wi-Fi and Ethernet DNS, including an
Ethernet failure followed by Wi-Fi success. The user's original printer-scan
restart remains unconfirmed without its fault record; no speculative fix is
claimed. Do not repeat unrelated pinning/control/printer suites merely because
there is a new package.

Verify `SHA256SUMS` before installation. Runtime Bluetooth coexistence and the
controller's electrical recovery/RTC/power gates remain pending.
