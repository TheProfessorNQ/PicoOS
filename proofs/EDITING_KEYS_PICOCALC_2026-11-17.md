# Home, End, Delete and Break acceptance — 2026-11-17

Standard Pico 2 W in the user's PicoCalc, factory STM32 controller, COM11,
batteries out, mainboard USB-C power plus Pico USB data. Physical application
acceptance of the changes below is pending; raw capture is not that proof.

The user accepted Calculator bracket completion, then reported Shift+Tab/Home
opening the menu, Shift+Esc/Break acting as Escape, and Shift+Del/End doing
nothing. Requested Home/End to move to the beginning/end of the input line,
with Shift+Left/Right as aliases. Calculator and the shared text controls now
implement those caret movements; forward Delete removes a whole UTF-8 character.
TextArea targets the newline-delimited logical line, not the wrapped segment.
DataGrid dispatches these keys to its active editor. Break is separately exposed
without inventing a global app action; Escape/F10 retain their existing roles.

Evidence: `build/calculator-brackets-hardware.log`, final requested sequence
at418999–421202ms: HomeD2 down/up, EndD5 down/up, BreakD0 down/up with held Shift.
Earlier extra presses also expose EndD5 down at396241ms, Shift release398203ms,
then DeleteD4 release398247ms. The next raw End press419770ms was suppressed by
the old policy's stale active entry. Canonical physical identities now pair
Tab/Home, Del/End, Esc/Break and F1–F5/F6–F10, preserving the original emitted
identity through release and ignoring code-changing HOLD reports.

Sticky Shift applies the green labels too. The simulator maps native Windows
Home/End/Delete/Pause and uses the common input policy. Added CalcKey22–25 are
an additive provisional0.20 enum extension; no existing numeric key, service
layout, package format or dependency changes. All repository apps and host code
are rebuilt; test allowlists must bind the refreshed package seals before use.

The full host suite passed 114/114 (`build/editing-keys-host.log`). The first
Arm app build caught an unavailable `memchr` dependency from TextArea's logical
line string search. Bounded character loops remove that dependency; UI,
Calculator UI, controls rendering and DataGrid pixel-equivalence checks passed
again afterward (`build/editing-keys-bounded-search-host.log`). Device package
and combined firmware verification continues in `editing-keys-apps-retry.log`
and `editing-keys-firmware.log`. Host coverage includes sticky/held labels, changed
release identity and subsequent presses, UTF-8 deletion, logical line movement,
Calculator endpoint editing and preserved incremental drawing.

The standard-board native app rebuild and all app stack-budget checks passed.
The combined firmware build passed its stack, flash-safety and size gates:
1,068,264 resident BIN bytes (+176), with unchanged 50,192-byte static libc
headroom. These are build results, not physical acceptance or a whole-program
stack proof. The kit still restricts execution to its eight exact fixtures;
Bluetooth, accessories and flash-pin mutations remain locked.

Final host rebuild and combined ZIP verification also passed. Deployed UF2:
`63B1674425040DA28D64AA4CC8268C2786374932ADB4FA5EF7F4B242EAD51C90`.
Calculator package (245,416 bytes):
`C1A1E147F6C89C40038EBC54BCA0733ABA4CC3BA501A45A8F4E358F8818A7258`.
Controls Demo package (78,502 bytes):
`FF8BCA6D6E16EA5050EC648DDD9F35926CF07EFBCDDD0BA3C5119CC7B700F39D`.
Both old packages were downloaded and hash-verified under
`build/hardware-app-backups/editing-keys-before/` before replacement. The other
six permitted fixtures match unchanged; transfer evidence is in
`build/editing-keys-transfer.log` and `build/editing-keys-deployed-packages.json`.
RP2350 BOOTSEL identity was verified before flashing. Startup reports display,
keyboard, radio and storage ready, fault0, no safe mode and no watchdog reboot
(`build/editing-keys-hardware.log`, passive COM11 capture session37604).

Human Home/End acceptance passed: the user replied "Nicely implemented!" to:
enter23, held Shift+Tab/Home then1+ yields1+23; sticky Shift+Del/End then+4 and
Enter yields28 without opening menus. User also accepted Shift arrows and
forward Delete without flicker ("doing great!"):123, sticky Shift+Left then
Delete ->23, insert4 ->423, sticky Shift+Right then+5 and Enter ->428.
Shared TextBox passed the user's physical check: clear withEnd/Backspace,
typeabc, Home/Delete/x ->xbc, shiftedRight/z ->xbcz, without flicker. Calculator
exited viaF10; USB confirms Controls Demo launched from SRAM with resources.
DataGrid active editor sequence visually passed:123, Home/Delete/4 ->423,
End/5/Enter ->4235. User explicitly could not verify premature saving by sight.
A targeted host regression checks every draft edit/key for zero write callbacks,
unchanged model, retained editing/focus/selection, then exactly one write of4235
onEnter. It passes in `build/editing-keys-grid-commit-test.log`. USB confirms
Controls Demo returned app=0 viaF10. No new firmware was needed for this test.
TextArea logical-line movements/deletion have host coverage only; do not claim
physical Notepad acceptance. Editing-key tests do not close unrelated release
gates or the remaining Calculator Workbench redraw work.
