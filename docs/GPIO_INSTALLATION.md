# GPIO candidate — 2026-11-21

Standard Pico 2 W, ABI0.27, flash layout4, 1.5 MiB OS reservation. This set
includes the extended Bluetooth/network work from the previous ABI0.26 set
and adds app-requested GPIO/ADC. STM32 build53540106/protocol1.3 is unchanged.
No device was flashed while preparing this set.

Use this package's firmware and all27 matching `.capp` files together. Preserve
the older Extended/Monday packages as coherent fallback sets. For installation
onto an older flash layout, use the CLEAN INSTALL UF2; it clears disposable
app pins/cache/bonds. SAME LAYOUT UPDATE ONLY requires layout4 already installed.
Personal apps belong at SD `apps/`; diagnostics remain in `apps/Diagnostics/`.

General settings now use version5. Older general preferences intentionally
reset; Wi-Fi, Ethernet, printer and share profiles remain separate. If existing
general preferences are incompatible, the header stays inactive on that boot.
Open F5, change HEADER ON RESTART to the intended mode (toggle away/back if
needed), then Escape to save. Fully power off and restart to apply it.

- ETHERNET keeps the existing W5500 behavior.
- GPIO exposes six app-leasable digital signals, including GP28 ADC. It does
  not initialize the W5500 or admit mainboard PSRAM.
- Fully power off before replacing the attached accessory; the setting is not
  permission to hot-plug.

See `docs/APP_GPIO.md` for pin mapping, API example, 3.3 V limits and cleanup.
Physical GPIO acceptance remains pending: one grouped input/output/ADC and exit
check with a known accessory. The simulator and host checks are not measurements
of the user's board. Existing controller/Bluetooth physical gates remain;
see the retained EXTENDED_INSTALLATION and MONDAY_INSTALLATION documents for
those procedures, using this set's ABI0.27 Pico firmware/apps rather than their
older referenced packages. Do not stage the controller PCU automatically.

The new driver does not require changing the keyboard firmware. Lower-header
STM32 GPIO remains a separate ownership/recovery review.

Verify `SHA256SUMS` before installation. No physical-readiness claim follows
from a successful cross-build or package check.
