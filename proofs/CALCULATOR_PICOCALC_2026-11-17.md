# Calculator physical acceptance — 2026-11-17

Status: **Launch/arithmetic/exit/reopen and home/menu partial redraw pass.** Standard Pico 2 W in the
user's PicoCalc, stock keyboard controller, batteries out, mainboard USB-C power
and Pico USB data on COM11. Other compute modules are not part of this test.

All22 Arm packages were refreshed and passed validation/stack-budget checks in
`build/hardware-app-refresh.log`. Calculator0.9.0 is format0.4, relocatable
XIP-only: package242,344 bytes, executable192,000 bytes, RAM114,728 bytes
(static89,128 + heap1,024 + requested stack24,576). Pin size would be three
64KiB units; no pin is installed by this preparation.

Package SHA256:
`13E54496197CA2B7FD0906B84A0F5F589308D944568B9276B08438B3AE126579`.
The older SD package239,528 bytes was downloaded and independently verified at
`build/hardware-app-backups/calculator-before-20261117.capp`, hash
`869B8EA22AEA653E32FC790777531AD23B123C1C31008BE1B85B6871AE7CF363`.
Only `/apps/PicoOS/calculator.capp` was replaced through hash-checked USB upload;
app private data was not edited. The other six existing feature-test packages
match their refreshed build outputs exactly.

Storage and combined kit generation now allow this exact package at its existing
path, with transient XIP placement; storage additionally allows pinned XIP for
later multi-unit checks. Other apps/production gates remain locked. This is a
controlled expansion of physical validation, not a general-release claim.

Final combined firmware regression passed (SMB, Shared, files, resources, loader,
PDF generation and clock), UF2 SHA256
`86AE5CA3EEDD85A3FE8774AED19FC5C767CD633E3C400FAB9A6F911B4CFC9F64`.
The user has been asked to open Calculator, evaluate `2+3*4` and `1/8`,
exit with F10 and reopen. Passive trace `build/calculator-first-hardware.log`
confirms `stage2 launch=Calculator placement=XIP cache=1`; human outcome pending.
An earlier USB STAT had a Windows semaphore timeout; subsequent capture receives
events normally. No competing USB file operations during visual testing.
Capture first installation versus
cache reuse, app return status, Wi-Fi state and stack/heap margins. Only then
proceed to variable persistence, error correction, forms/graphing and pinning.
User confirmed loading and operation after the requested arithmetic/exit/reopen
sequence, but reported excessive flicker. Trace confirms normal app return and
cached XIP relaunch. The app was clearing the entire screen after ordinary
handled input. Home now retains unchanged history, updates only the input band
and changed status/history rows; menus update affected rows and lists/variables
use DataGrid incremental drawing. External list deletion explicitly invalidates
the shifted model. Full paints remain for actual page entry. Workbench forms
and graph pages still require their separate redraw review; this change does
not claim to fix those views.

Host workflow tests pass, including new no-full-clear assertions for ordinary
arithmetic/editing, menu scrolling/category changes, and list edit/commit/cancel/
deletion. Host home/list captures were inspected. Arm packages and matching
combined firmware compile and pass stack/flash audits. Candidate (NOT DEPLOYED):
package245,672 bytes SHA256
`75D044C984770B105C270AF0541223A25243DE68C7BAEE40EF51723462C718A4`;
UF2 `0CDC836A7876CCC1151B468BE395DD4BC425BB731A6C96E5C64C3FB42BF3FC4D`.
Logs: calculator-redraw-ui-test.log, calculator-redraw-app-build.log,
calculator-redraw-firmware-build.log.

Deployment: user clarified flicker on typing, Enter and menu navigation, then
confirmed exit. Trace records normal return. Uploaded245,672-byte package and
verified its full SHA256. Verified G:/INFO_UF2.TXT is RP2350, then copied the
matching0CDC836A firmware. Clean startup with all devices ready, fault0,
safe_mode=no, watchdog_reboot=no. Passive capture42762 owns COM11 in
`build/calculator-redraw-hardware.log`. Human arithmetic/typing/menu-scrolling
visual retest pending; no USB file operations during review. Combined ZIP
refreshed and archive checksums verified. No math or data-format changes.

The user confirms the updated typing, Enter/history and menu scrolling behave
as intended. Requested next: category shortcuts must retain absolute item labels
`1234567890ABCD...` when scrolling. Also reported a launcher flash before app
entry. Source inspection confirms `launcher.draw("STAGE 2 PREPARING...")`
cleared/repainted the home page merely for a footer notice. Changed preparation
and locked-launch notices to a bounded footer-only paint (clock excluded);
post-app return still restores the launcher because the app owned the display.
Fixed category shortcuts and regression tests pass: scrolled0, lowercase a,
scrolled5, invalidZ and non-ASCII rejection. Alphabetical CATALOG retains
letter-jump browsing. All Arm packages and firmware stack/flash audits pass.
User exited the app for deployment; uploaded package SHA256
`6C76E29DC018DE4EA65294D919347B46B99536D4A09BF2F4AF582859103255B3`
(245,672 bytes) verified. Flashed matching UF2
`A1F358DB5BD11F918DAE6B49C7EB9B62C0B8F414C594B0CC43F885CDB543549A`
through verified RP2350 BOOTSEL. BIN1,068,088 (+128), static libc headroom50,192.
Clean boot all devices ready/fault0/no safe mode/no watchdog reboot. Combined
ZIP refreshed and verified. Passive COM11 capture40027 writes
`build/calculator-shortcuts-hardware.log`. Requested physical launcher-transition
and offscreen/scrolled0/a shortcut checks; outcome pending. Build/test logs:
calculator-shortcuts-{app-build,ui-test,firmware-build}.log.

User physically accepts both fixed shortcuts and launch transition ("looked and
acted real good"). Requested end-of-expression completion of omitted closing
parentheses/brackets/braces, including `MEAN({6,2,5`. Implemented at parser
group completion: only a successfully parsed group at EOF may omit its expected
closer. Recursive parser state determines closing order, with no extra buffer,
state mutation or arbitrary mid-expression insertion. Strings remain strict,
and mismatched closers, missing values/trailing commas and nesting overflow
remain errors. Shared parser entry points cover Home, cells and graph/forms.
Regression/build checks in progress; user exited Calculator for deployment.

Bracket completion engine and UI regression tests PASS, including nested mixed
groups, matrix delimiters, whitespace, quoted bracket text, assignment and graph
evaluators; malformed/mismatched syntax leaves state unchanged, depth limit
still holds, and an incomplete operand remains editable. Incremental painting
tests still pass. All Arm packages and matching firmware audits pass.
Candidate deployed: package246,440 bytes, SHA256
`C1AD4CA1851C752F99C190C2DFF07AA80685B61EA7C652DCF889AFC97642FA0A`;
UF2 `79DE7C8A1B2CACE26BA26498342EAD2C1B363E5E5A0042D9B2DC61790E4A939C`.
USB upload hash verified and RP2350 BOOTSEL checked. Clean startup all devices
ready, no fault/safe mode/watchdog reboot. Combined ZIP verified. Firmware BIN
unchanged1,068,088; app package+768 bytes, no extra completion buffer. Tests/logs:
calculator-brackets-{engine-test,ui-test,app-build,firmware-build,upload}.log.
Passive capture41487 owns COM11 and logs to calculator-brackets-hardware.log.
Physical bracket-completion and error-correction check pending.
