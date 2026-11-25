# Temporary overnight app demo — 2026-11-17

User explicitly requested unlocking apps to take the PicoCalc home and show his
wife, accepting unfinished app issues, then restoring restrictions tomorrow.
This authorization is a temporary demo exception, not release acceptance.

Installed file: `outputs/PicoOS Temporary Demo - Pico 2 W.uf2`.
SHA256: `6733099A77BBC24031D2DD5803A7B286AA49C020412A4CEDEF3F32102722E6A0`.
Build log: `build/temporary-demo-2026-11-17/build.log`.
Resident BIN1,067,536 bytes; static libc headroom50,192. All standard-board
firmware stack/flash-safety/size audits pass. No Plus/STM32 build or flash.

The generated demo fixture header defines `PICOOS_TEMPORARY_DEMO_APPS` and labels
startup `temporary-demo-native-apps`. Only this branch bypasses the test-fixture
path/digest/placement restriction. The ordinary Loader still validates the
package, integrity, ABI, memory placement and native entry. Normal application
session cleanup, F10, watchdog and safe mode stay active. Wi-Fi printing and
file exchange retain their existing combined-build configuration. Bluetooth,
wired/accessories and flash-pin mutation gates stay closed. Existing SD packages
are retained; they are not all newly migrated to automatic Form painting.

User confirmed Calculator was closed. Passive log confirmed app=0 return.
RP2350 BOOTSEL identity was verified before flashing. Startup now confirms the
demo launch mode, display/keyboard/radio/storage ready, fault0, no safe mode and
no watchdog reboot. Capture44519 ownsCOM11 and writes
`build/temporary-demo-2026-11-17/hardware.log`. Optional quick check requested:
Character Map or Notepad should launch and return viaF10. User confirmed "yup!";
USB records both Character Map and Notepad launched from SRAM and each returned
status=0/app=0 without a reboot. This verifies demo launch/return, not the full
functionality of either app. Post-return shell stack low-water free6280 bytes,
scheduler heap free/minimum24024 bytes. Capture44519 was then stopped; COM11 is
free and no further device work is running for the overnight demo.

## Restore before continuing tests tomorrow

Flash `outputs/PicoOS Restore Restricted Testing - Pico 2 W.uf2`:
`F3EC2829CCCEE524A21B9B16707E82305468EEEFAFE6EADF23FB411C1E8F13D7`.
It matches the current exact Calculator/Controls/PDF test packages. The saved
combined kit image and combined ZIP also retain this restricted image.

The generic `build/firmware-pico2w-validation-combined/picoos.uf2` is now the
DEMO output; do not mistake it for the restore image. Running
`scripts/stage2-kit.ps1 -Feature combined` restores the ordinary generated
allowlist/configuration for subsequent builds. Its header does not define the
demo macro. No default production gate or release-readiness status was changed.

The user reported the settings flicker fixed before requesting this demo.
Explicit Space/Alt+Tab, graph/pan/trace/table, dropdown restoration and updated
Controls Demo physical acceptance still need follow-up. All114 host tests had
passed before the small temporary-demo launcher branch was added; the demo
branch itself received a firmware build/audit and clean-boot check, not a new
claim of full app or peripheral hardware validation.
