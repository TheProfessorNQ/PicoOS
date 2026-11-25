# SSH and TCP terminal redraw update — 2026-11-18

Later deployment: both packages were uploaded and admitted by restricted
storageC581FFDF. See `SLIDER_TERMINALS_2026-11-18.md` for verified flashing and
remaining device acceptance; the not-installed status below describes the
earlier redraw checkpoint.

Scope: SSH Terminal 0.3.1 and TCP Terminal 0.2.1, standard Pico 2 W native
packages and Windows modules. No firmware, public ABI, connection-security,
or dependency change. No Plus build. Connected Calc remains on its existing
restricted storage validation firmware; neither new terminal is installed or
newly admitted there. Calculator Slot 2 and device data are untouched.

## Implemented

- Forms use current control-owned damage, partial checkbox changes, focus-first
  text editing, Alt+Tab reverse focus, and popup restoration. SSH profile labels
  belong to the form so a closing dropdown restores them too.
- Shared app-private owned status labels compare text, preserve UTF-8 boundaries
  and invalidate changed suffixes only. Equal status polls draw nothing.
- SSH terminal uses 256 bytes of cell damage, bounded styled runs and explicit
  background restoration. Cursor movement restores old/new cells; erasing,
  insertion/deletion, scroll regions, history and alternate buffers invalidate
  the affected cells. Bottom-first scrolling keeps chrome steady. Home/End/Delete
  emit remote terminal sequences. Existing remote modified-arrow behavior stays.
- Password rendering keeps no plaintext snapshot. Only changed mask/caret and
  checkbox damage repaint. Space toggles the focused save checkbox. Its local
  focus cannot be owned by a one-control Form, which would steal password focus.
- TCP compares 18 visible transcript rows and repaints differing text suffixes.
  Retained rows/transcript use app static storage, reset each launch; clear no
  longer creates a full transcript temporary on the stack.

## Verification

- Host Release build passes. The full host suite passed 131/132 with an
  intentionally too-short 60-second runner timeout on the unrelated full-bank
  memory-retention test. That test passed separately in 120.22 seconds with its
  proper allowance: all 132 test cases passed across these runs. Final affected
  SSH/TCP suites pass again after final rendering/fixture corrections.
- Incremental SSH framebuffer equals a fresh rendering after cursor, attributes,
  UTF-8 fragments, erasing/inserting/deleting, scroll margins, alternate screens,
  100 history advances and history navigation. Idle draws zero calls; one ASCII
  character paints at most two cells plus cursor. Failed drawing retains damage.
- Shared status test verifies a final-digit change paints exactly 48 background
  pixels, equal text does not repaint, and shortening/UTF-8 changes erase cleanly.
- Actual TCP app regression covers setup/save failure, editing, retries, partial
  writes, peer-close draining during Setup, cleanup and eight page-entry clears
  only. Normal editing and wire updates do not clear the screen.
- Actual SSH app loopback passes host-key checking, authentication, remote PTY,
  rekey, encrypted vault/migration/tamper rejection, automatic login, replacement,
  manual sign-in and password removal. Save-password checkbox is tested with
  Tab, Space and Alt+Tab as well as F3.
- User-authorized live Windows TCP app test against Keyence DL-EN1 / GT-2
  emulator `192.168.2.55:64000`: one `M0\r\n` per invocation, twelve signed reply
  fields, one stream open/close, no error. Two screen clears are page entries;
  sending and receiving do not clear. Repeated after correcting the test-only
  screenshot font decoder (rows had been mistaken for columns). The corrected
  image is readable. This is not a PicoCalc radio/accessory test.
- Normal simulator previews inspected for both apps. Corrected test raster uses
  the same 5x7 row/bit convention as the normal simulator and ClippedCanvas.
- Standard native packages validate; all app stack gates pass. SSH entry11472 +
  helper2712 +8192 headroom <=24576 stack; TCP6592 +208 +8192 <=16384.

## Artifacts

| App | Package bytes | XIP bytes | Total declared app RAM | SHA-256 |
| --- | ---: | ---: | ---: | --- |
| SSH 0.3.1 | 309288 | 290304 | 185712 | EDF764ADF06763B90AC2DC3EEF9DFDE622BB7A8CC167A1BCE29863F00EE28653 |
| TCP 0.2.1 | 130972 | 61184 | 20248 | 1FFCD42AE5E925F4437E463F2233915C72ACA4106ECCE032915315CD708DD44F |

Native packages are copied to `outputs/PicoOS Terminal Updates/`. Existing
`outputs/PicoOS Emulator/resources/` and its ZIP have only the two matching
DLLs/catalog packages replaced, with SHA-256 verification. Saved emulator data
are preserved. Backups are in `build/terminal-redraw-preview/emulator-backup/`.
The portable DLLs were rebuilt with the existing portable build configuration.

Evidence: `build/terminal-redraw-{native-build,portable-build,tests,memory-test,
targeted-tests,ssh-loopback,tcp-keyence}.log`; simulator/corrected live screenshots
in `build/terminal-redraw-preview/`.

## Next physical acceptance

Prepare explicit restricted terminal admission with matching package seals
before replacing the current validation image. Then verify profile/forms and
password focus, partial terminal scrolling/cursor cleanup, real SSH connection
and memory margins, and TCP M0 over Calc Wi-Fi. Do not claim LCD flicker
acceptance from host screenshots. W5500/shared-bus acceptance remains separate.
