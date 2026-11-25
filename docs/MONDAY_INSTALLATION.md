# Coordinated Monday candidate — 2026-11-21

Stage: software candidate for the standard Pico 2 W and stock-derived STM32.
This is one installation set, not a claim of physical acceptance. The original
everyday UF2 and earlier controller candidates remain untouched.

## Contents and order

1. `PicoOS - CLEAN INSTALL - Pico 2 W.uf2` contains the entire 4 MiB Pico flash.
   It intentionally clears old pins, caches, journals and Bluetooth bonds and
   installs layout4/ABI0.25. Use BOOTSEL on the **Pico**, never the controller
   programmer. Keep power connected until copying and reboot complete.
2. `sdcard/apps` contains all 27 matching native apps. Personal apps are at the
   root; PDF Maker and other diagnostics are in `Diagnostics`. Replace the old
   `apps` directory as a set, so old ABI packages and duplicate icons cannot
   remain. Preserve `data`, `shared`, and network/printer/share configuration.
   Do not format the card. General preferences intentionally reset to version4;
   Bluetooth defaults off. There is no test-data or old-pin migration gate.
3. With factory keyboard firmware, first check the launcher and ordinary input.
   The same PicoOS handles factory input while awaiting the controller change.
4. Follow `STM32_RECOVERY.md` for the exact-unit factory reads, verification and
   restore gate. Then install `controller/initial-NOT-ACCEPTED.bin` **once** using
   the mainboard's ROM-loader procedure. This combines the resident updater,
   stock-derived application build `0x53540106`, and validity metadata. Never
   flash the application-only BIN or PCU as the initial installation.
5. `controller/application-NOT-ACCEPTED.pcu` is for subsequent updates through
   PicoOS, after the resident updater passes acceptance. It is deliberately not
   placed at `shared/controller-update.pcu`: merely copying this package must
   not trigger a controller rewrite. See `CONTROLLER_UPDATE.md`.

Verify `SHA256SUMS` before installation. No script in this package automatically
flashes hardware, changes a Windows network adapter, or opens a serial port.
The clean UF2 is for a standard **4 MiB Pico 2 W** only, not an RP2040 or Plus.

## Three grouped acceptance passes

Keep the usual batteries-out, mainboard USB-C plus Pico USB arrangement for
connected logging. Do not ask for manual actions during updates.

**A — ordinary use and shutdown preparation:** one combined keyboard pass covers
letters, symbols, sticky modifiers, held arrows, release, F10, and the two
brightness controls. Verify time read/set and the controller identity. Admit RTC
and soft-off only through the existing guarded candidate commands, after their
physical prerequisites pass. Try Settings → Shut down → Escape, then a short
power-button request from a small app and cancel the resulting confirmation.
Confirm files can still be used after cancellation. Finish with one actual
shutdown/wake, SD remount and time-retention check. STOP remains a separate
explicit admission after ordinary soft-off works; no scheduled wake is included.

**B — Bluetooth:** in F5 → Bluetooth use F6 to enable, F1 to pair a computer,
confirm the matching code, and give the host an alias. In Keyboard choose
Bluetooth, explicitly choose that alias, enable, type, pause with Break, and
exit with F10. Check reconnect and release, then a second saved host if one is
available. No input should reach an unselected host. The existing USB option
remains available. Bluetooth currently has no host LED feedback: turn host Caps
Lock off for the Keyboard app's displayed letter case to match.
Then run the app-defined BLE example with the intended PC central: ordered
20-byte chunks, subscription changes, disconnect/reopen, and Wi-Fi coexistence.
Capture runtime memory high-water while these roles are active. Switching roles
is supported; simultaneous HID and app-defined GATT ownership is not.

**C — recovery/update:** after A passes, stage the matching PCU and verify the
resident path recognizes the already-installed build without unnecessary erase.
Use one supervised recovery exercise only if the board/power results support it.
Do not repeat the completed app pinning/defrag, every-control, or printer suites
unless a changed path or a new failure calls for them.

If a group fails, record it and address that specific failure. Do not restart
the entire acceptance suite. Defer unproven power/STOP behavior rather than
enabling it for the Wednesday demonstration.
