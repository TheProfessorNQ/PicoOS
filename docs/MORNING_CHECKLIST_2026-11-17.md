# Morning PicoCalc checks

The Calc is now on restricted **combined** test firmware, with the
SD card installed and both USB cables connected. Keep the batteries out for this
setup. No SD-card swaps are needed; Codex can copy files and switch test images
over the Pico's USB connection.

## Three short checks to start with

**Update:** printer model/default UI passed. Initial paper output failed (error
1177, PDF command text and blank sheets). Later controlled PDF prints from both
PC and current Calc PASS without a writer/transport/firmware change. Original
failure remains unexplained; no more paper is needed for this comparison.
Future test headers should be outlined, not large blue fills, per user request.
Shared picker entry/redraw were corrected and the basic
human export/import now passes with independently matching file hashes. See
`../proofs/PRINT_FAILURE_2026-11-17.md` and `../proofs/SHARED_PICKER_2026-11-17.md`.
Printer-screen incremental redraw now passes the human check. Discovery now
supplements IPP with a bounded read-only interpreter query; the Brother reports
PostScript, which is selectable (current preference is now PDF). A complete
PostScript job captured on the PC matches its host reference. After the user
cleared the tray, ONE physical PostScript diagnostic job was sent and fully
acknowledged. User confirms the printed appearance matches the inspected
reference. The actual PDF Maker Print-button report also prints correctly via
PostScript. Its severe main/progress-page flicker is a known testing-fixture
limitation; user declined polishing this fixed-report test app. Do not schedule
more paper merely to polish it. PDF error1177 remains unexplained independently.
Next: live SMB login and picker-driven import/export using the isolated PC test
share, then persistence and failure/cancellation checks. The checks below are
historical instructions; do not repeat completed prints automatically.

1. **Printer names/default and paper.** Open F5 → Printers. Confirm the list
   shows recognizable models and the Brother remains the default (orange star).
   Look at the previously printed PicoOS test page: check colors, layout and
   symbols. Automated checks verified the saved profiles and byte delivery,
   but cannot see the paper.
2. **The actual app Print button.** Open PicoOS → PDF Maker and submit one
   print through its controls. Confirm progress, completion and return to the
   launcher; try Escape cancellation only when asked. Codex will capture USB.
   Backend printing, cancellation, receiver failures and recovery already pass.
3. **Shared file picker.** Codex will switch to the prepared file-exchange or
   combined test image over USB. Open PicoOS → Diagnostics → Network Files and
   use Shared for an export/import. Check folder navigation, selection and
   keyboard responsiveness. Actual SD copying, hashes, conflicts and partial
   cancellation cleanup have already passed automatically.

These are the next human acceptance checks, not a claim that every OS/peripheral
release gate is closed. Testing SMB additionally needs a designated disposable
share and account. The two other expected printers need identification if they
still do not advertise through supported discovery. Custom STM32 flashing,
Bluetooth pairing/profiles, accessory wiring, cold-power tests and deliberate
power-interruption testing remain separate, supervised work.

One network issue remains open: an initial TCP connection or acknowledgement
occasionally times out. It returns an error cleanly; subsequent transfers pass.
Both normal radio mode and a temporary power-saving-disabled experiment pass,
so the cause is not established. Report a timeout rather than assuming the
printer is absent or repeatedly submitting a physical print job.

## Already checked overnight

- 109 host tests and all seven standard Pico 2 W firmware build modes.
- Wi-Fi down/reconnect/fresh NTP during a native app task.
- Exact live printer/TCP bytes to a PC test endpoint, forced connection reset,
  stalled receiver timeout and successful retry; no extra paper sent.
- Native PDF generation and zero-byte printer cancellation after Wi-Fi recovery.
- SD Shared imports/exports through the worker, independent matching hashes,
  existing-file protection and partial-transfer cleanup.
- Persistent printer catalog/default and final resource/health checks recorded
  in `../proofs/NETWORK_RECOVERY_2026-11-17.md`.

Continue from `PROJECT_TRACKER.md`; `USB_FILE_TRANSFER.md` explains the named
diagnostics and file-transfer scripts. These test images still restrict native
launches to their exact allowlisted fixtures.
