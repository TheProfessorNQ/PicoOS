# PicoCalc Hardware Bring-up Test

Status: **Stage 1 in progress, 2026-11-16.** The initial LCD static defect has
been isolated and corrected; see `LCD_DIAGNOSTIC.md`. This procedure must be run on the user's
PicoCalc before PicoOS is described as hardware-ready. The current Release UF2
exercises the shell and peripherals but deliberately refuses to enter native
application code.

Current scope: **standard Raspberry Pi Pico 2 W only**. Plus development is
deferred; current kits contain one standard-board UF2 each. Any retained Plus
measurements or future checks elsewhere are not prerequisites for this run.

This is the core PicoOS test using the factory keyboard controller. It is not
an assertion that every planned feature or the custom STM32 firmware is
implemented. See `PREHARDWARE_AUDIT.md` for the complete remaining-work inventory.
After core and recovery tests, `FEATURE_VALIDATION.md` covers the prepared
restricted storage, printing and SMB test modes.

## Stage 1: gated shell and peripheral test

### Prepare a recoverable test

**Direct Pico USB: remove the batteries first.** Firsthand reports describe
overcharging when power enters through the compute module's USB port; the exact
conditions and circuit explanation are disputed, so do not assume the board or
a `BAT` label makes it safe. Our direct-USB flashing/logging tests use no cells.
Disconnect all power before inserting/removing batteries. Test battery operation
and mainboard USB-C charging separately, with the Pico USB cable disconnected.
Use the mainboard USB-C for the Calc's intended power/charging input.
For battery-free logging, power the mainboard through USB-C first, turn the Calc
on as needed, then connect the Pico's USB data cable. Direct Pico USB alone did
not power the tested unit's screen/keyboard: the Pico logged normally while the
screen stayed black and its keyboard probe failed. Restart the Pico after the
mainboard is powered if it already booted in that state.
See the [reported measurements and discussion](https://forum.clockworkpi.com/t/new-picocalc-battery-charging/22330).
This is a test precaution, not a claim that this particular unit overcharged.

1. Boot the Calc once in its factory configuration if practical. Record the
   mainboard revision, keep the original SD card or a copy of its contents,
   and identify the PicoOS compute module as a standard Raspberry Pi Pico 2 W.
   Do not proceed if the module does not exactly match a supported target.
2. Keep a known-good, board-matched recovery UF2 available. Confirm that BOOTSEL
   exposes the `RP2350` drive before depending on PicoOS.
3. Use the prepared Stage 1 ZIP or the generated `build/sd-bundle` directory.
   To rebuild it from the project, run:

   ```powershell
   .\scripts\verify.ps1
   ```

   Retain `build/sd-bundle/SHA256SUMS` with the test notes. Do not use an older
   loose UF2 or the source `sdcard/` staging tree.
4. Use a FAT32 card or back up a spare card before formatting it. Copy the
   **contents** of the bundle's `sdcard/` directory to the card root.
   Leave `wifi.cfg.example` unchanged for
   the first boot so network behavior cannot hide a basic bring-up problem.
5. With the Calc switched off, hold BOOTSEL on the compute module while
   connecting a USB data cable to the module's own USB port. Copy its matching file
   to `RP2350`:
   - standard Pico 2 W uses `firmware/picoos-pico2w.uf2` inside the bundle.
   After the volume disappears, disconnect the cable, install or reseat the
   module with the power off, insert the card, and start the Calc normally.
   Use the module's USB connection for PicoOS's USB CDC log. The keyboard
   controller firmware and its DIP switches stay in their factory configuration.

The firmware does not format the SD card. Application data belongs under
`/data`; preserve that directory during later updates.

### First boot and display

The screen should first show the two-color **PicOS** wordmark: cobalt `Pic`,
orange `OS`, and a blue offset shadow behind the `O`. After the hardware-check
screen, the launcher should appear within about one second.

Verify and record:

- the display is upright, fills 320x320 pixels, and has correct red, green,
  blue, white, and black colors without persistent corruption;
- the launcher shows the `PicoOS` folder from the generated bundle;
- opening that folder shows the user apps and a `Diagnostics` subfolder.
  Together they contain all bundled packages with distinct embedded icons and
  readable names;
- the lower-right clock shows `--:--` until time is configured;
- USB serial prints the PicoOS version plus board ID/name, flash bytes, PSRAM
  bytes/status, display, keyboard, radio, storage, settings, cache-recovery,
  boot-fault, safe-mode, and network-time status. Standard Pico 2 W should report
  PSRAM absent.

An absent SD card, non-FAT32 card, or I/O failure must produce a useful status
instead of a reset loop.

Use the images rebuilt after the 2026-11-15 memory review. Capture at least two
30-second `resources` reports during idle and another while navigating folders
and Settings. Record shell/worker stack low-water and scheduler heap figures;
previous bare-board figures do not validate this shell. On a test card, also
exercise folders nested to the supported eight-level limit and confirm scanning
returns without a reset. Keep ordinary card insertion/removal powered off;
active-I/O removal and failed-reinitialization tests require a later supervised
storage fault test, not user data.

### Keyboard, battery, and launcher

After the catalog-paging update, test a directory containing more than twelve
apps and, separately when practical, more than twelve folders. Verify forward
and backward pages, the partial final page, search for an item beyond the first
page, grid/list toggling while keeping selection, details/launch of the selected
app, and returning from a folder to a later parent page. The header should stay
steady during page/search updates. Favorites/Recents must still resolve globally.
See LAUNCHER_CATALOG.md for explicit scan/audit bounds; never mistake an
incomplete-audit warning for successful discovery of an unlimited app tree.

Press F1 to open diagnostics. It should report display, keyboard, Pico W radio,
and SD state. Press and release every ordinary key. The on-screen raw key
code/state should change, and F1 should return to the launcher. Record any
missing, duplicated, stuck, or incorrectly mapped key.

On Windows, list USB serial ports before and after connecting the Calc, then
start capture on the discovered port before rebooting. COM10 in the examples
was the spare Pico's port. Replace it with your Calc's port.
If Windows attaches after the startup messages, opening diagnostics with
F1 repeats the core hardware status on USB.

```powershell
[IO.Ports.SerialPort]::GetPortNames()
.\scripts\capture-serial.ps1 -Port COM10 -Seconds 180
```

Use the diagnostics to capture press, hold, and release order. Hold two
directional keys and record the actual rollover limit and any stuck state.
Verify normalized app input during Stage 2 after native launch is enabled.

Battery percentage and `CHG`/`BAT` state should update in diagnostics within
five seconds; test once on battery and once with mainboard USB-C power attached,
with the Pico's USB disconnected for both tests. `BAT` does not establish
absence of unintended current through another power path.

Then exercise the shell controls in `docs/SHELL_USE.md`:

- move through a grid, enter and leave the `PicoOS` folder, and page through
  list view;
- toggle grid/list with F2, cycle All/Favorites/Recent with F3, toggle a
  favorite with F4, and inspect an app with Tab;
- enter printable search text and delete it with Backspace; confirm Backspace
  at an empty search does not leave the folder, then use Escape to leave;
- open Settings with F5, change brightness and the idle-dim interval, set a
  valid date/time and UTC offset, and inspect Update Status;
- allow the keyboard backlight to dim, confirm that the very first key restores
  the light and performs its normal action, and that holds/releases still work;
- reboot and confirm that persisted settings and favorites survive.

Selecting a valid app and pressing Enter must show `LAUNCH LOCKED UNTIL TESTED`
and print a `launch gated` line over USB. That is success for Stage 1, not a
failure. The current UF2 must not execute any `.capp` code.

### Optional radio and time test

Only after the offline checks pass, copy `picoos/wifi.cfg.example` to
`picoos/wifi.cfg`, add test-network credentials, and reboot. Confirm that a
missing or incorrect network never prevents use of the launcher. With a working
network, confirm that SNTP replaces `--:--` with local time using the configured
UTC offset. Remove the file afterward if plain-text credentials should not
remain on the card.

## Stage 1 evidence to return

Record all of the following in `PROJECT_TRACKER.md` before changing the native
launch gate:

- mainboard revision, exact compute-module marking/target, SD brand/capacity,
  and power mode;
- a photo of the wordmark, launcher, icons, and diagnostics screen;
- complete USB startup text or the F1 hardware status line, plus representative
  `keyboard_raw` press, hold, and release lines or a diagnostics video;
- every mismatch in LCD orientation/color, key mapping, battery, SD, radio,
  settings persistence, clock, dim/wake, or reset behavior;
- the exact `SHA256SUMS` hash and the Git revision if the repository has one.

Stop after Stage 1 if any driver is unreliable. Correct and repeat the gated
test before allowing native code to run.

## Stage 2: native launch and recovery gate

Use Stage 2 after the Stage 1 evidence is reviewed. Keep the successful gated
UF2 as the recovery image. The separate prepared kit is in `build/stage2-kit`.
Its standard Pico 2 W UF2 checks the exact path, package integrity digest, and placement before
executing either test package. Merge the kit's `sdcard/` contents onto the
Stage 1 card and keep the package filenames and paths. USB should report
`native_launch=stage2-validation-only`. Run or confirm the bare-board
`APP_STACK` probe on the same compute-module model using
[the FreeRTOS test plan](RTOS_PLAN.md) before native testing.

The Stage 2 acceptance sequence is:

1. open **PicoOS / Diagnostics / Display + Input** from SD, confirm the log reports SRAM placement
   without a flash write, exercise Calc ABI 0.20 calls, and return to the
   launcher with F10;
2. select **Loader Check** at the launcher root to install the XIP-only fixture
   from SD into the managed flash cache, confirm XIP
   placement in the log, and verify it returns cleanly to the launcher.
   Alternate the two fixtures several times, including with Wi-Fi running;
3. verify the application keyboard behavior below;
4. restore the gated recovery UF2 through BOOTSEL.

After the restricted kit passes, use the separate recovery validation kit below.

### Application keyboard behavior

**Display + Input** shows the latest twelve events, including DOWN, RPT, UP,
and TEXT, the numeric key and Unicode value, Shift/Control/Alt flags, and the
elapsed milliseconds since the previous event. Use the bundled Controls Demo in
the emulator or a later expanded device validation image to check text editing.

- Tap each arrow once, then hold it through the 350 ms delay and past the
  1.2-second acceleration threshold. Confirm immediate movement, steady repeat,
  acceleration, and an immediate stop on release.
- In Display + Input, hold Backspace and confirm the event log shows repeats
  while the app stays open. In the emulator's Controls Demo, confirm those
  repeats delete text and that Backspace does nothing at an empty field or
  outside the editor. Repeat the editor check on the Calc with a later validation
  image. Escape cancels or navigates back. F10 exits to the launcher.
- Confirm Enter, Escape, Tab, and F1–F9 never repeat. Confirm F10 is consumed by
  PicoOS during a foreground app.
- Tap Shift, release it, and type `aa` to get `Aa`. Repeat with Alt and check
  that only the first ordinary key carries the Alt flag. Tap a latched modifier
  a second time to cancel it.
- Hold Shift while typing several letters. Confirm all remain shifted and the
  modifier clears on release.
- Verify that a printable key reports down, text, and up, and that the
  controller's HOLD state adds no extra action before resident repeat begins.
- Compare held-key behavior during a redraw and with Wi-Fi and SD active.

Both bring-up stages are required for hardware readiness. Package and ABI contracts
remain provisional until the user declares the initial final revision.

Later, once their explicit gates allow testing, repeat pin compaction with
deeply nested package folders and alternate printer discovery with SMB activity.
Check cancellation, failed discovery allocation, repeated scans, and runtime
libc/FreeRTOS headroom. The new compile-time stack and static-RAM checks do not
prove these runtime paths. See `RTOS_PLAN.md` and the 2026-11-15 review proof.

Once ordinary app execution is authorized, record app stack high-water during
Grind Tracker document loading, Gage Worksheet calculations, deeply nested
Calculator expressions, SSH sessions, and SD/SMB file selection. Use the updated
packages from the 2026-11-15 review: their stack reservations include room for
synchronous resident ABI calls. A passing compiler-frame allowance is a build
minimum, not evidence of the peak of these complete runtime call chains.

## Recovery validation

Use the separate recovery validation ZIP after Stage 2 passes. Keep the
matching Stage 1 recovery image and prefer a spare SD card without user data.
For the bounded update/undefined-instruction/watchdog fixtures below, an existing
test card may be used after a complete file/directory backup and SHA-256
verification. Preserve its original configuration and every replaced test
package; these fixtures do not write SD files. This does not authorize
power-cut/filesystem-corruption testing on a card containing the only copy of
user data. The 2026-11-16 session uses this backed-up test-card route because
the user has no spare card.
Merge the recovery kit's `sdcard/` files into the test card, then flash its
matching UF2. Confirm `native_launch=recovery-validation-only` over USB.
The files under `optional/` are copied individually for the steps below.

Restricted test images print Wi-Fi link status before and after each native
run. `time_state` values are 0=disabled, 1=connecting, 2=awaiting network time,
3=synchronized, 4=failed. For active-network flash-write tests, confirm
`wifi=up` before installation and after return; merely loading wifi.cfg is
not evidence of a successful connection.

1. Launch **Loader Check** at the root. Confirm `placement=XIP` and
   `stage2 returned status=0 app=0`. Launch it again and expect `cache=1`
   on the launch line (reuse). If the previous Stage 2 test left a matching
   cache, the first launch can also reuse it.
2. With the Calc powered off, replace `/apps/loader-check.capp` with
   `optional/update/loader-check.capp`. Its app identity and path are the
   same, and its executable digest differs. Boot and launch it. Expect
   `cache=0` (installed), an ordinary return, then `cache=1` on the next
   launch. Restore the original from `sdcard/apps/loader-check.capp` and
   expect another installation on launch.
3. With power off, copy `optional/fault/fault-check.capp` to `/apps`. Start
   USB capture and launch **Fault Check** once. It intentionally executes
   an undefined Arm instruction. After the reboot, open F1 diagnostics to
   retrieve the retained boot record if USB attached late. Expect a usage
   fault (`boot_fault=4`), `app=yes`, `fingerprint=0x6bd51e70`, a PC in the
   fixture's XIP range, and `safe_mode=yes`. In safe mode, selecting Loader
   Check must be blocked. Power off and remove `fault-check.capp` before
   continuing.
4. Repeat with `optional/watchdog/watchdog-check.capp`. It intentionally
   stalls until the watchdog resets the module (about eight seconds). Expect
   `boot_fault=6 app=yes`, `fingerprint=0x6bd51e71`, and `safe_mode=yes`.
   Power off, remove `watchdog-check.capp`, and restore the matching Stage 1
   image through BOOTSEL. Save both recovery logs.

Interruption during real flash writes, persistent pin/unpin and defrag, and
general app execution require their own gated device tests. F6 mutation
remains locked in these kits.

## Recovery

If the gated image does not boot, disconnect power, re-enter BOOTSEL, and copy
the known-good board-matched UF2 back to the module. Preserve the failing SD image,
UF2, checksums, photo, and serial log; repeated blind reflashing destroys useful
diagnostic evidence.
