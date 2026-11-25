# Live SMB acceptance — 2026-11-17

**Current acceptance:** full extended matrix passes on final combined firmware
86AE5CA3EEDD85A3FE8774AED19FC5C767CD633E3C400FAB9A6F911B4CFC9F64.
Nine size/name round trips, conflict/staging preservation, cancellation, both
directions of Wi-Fi interruption/recovery and rejected-account recovery pass.
Independent PC hashes are in `build/final-smb-server-hashes.json` (nine files
plus recovered upload). Device log: `build/final-smb-matrix.log`, run
`smb-auto-0000000001f7f021`. Subsequent SHARED, FILES, RESOURCES, LOADER, PDF and
CLOCK diagnostics pass without a fault. No physical print was sent.

The final extra USB STAT of the recovered download failed on Windows COM11
with a semaphore timeout; do not count that as an independent verification.
The device's recovered-download hash passed. The earlier full run on5A979990
also passed, including independent recovered-SD STAT and PC server hashes
(`smb-auth-check-matrix.log`, `smb-auth-check-server-hashes.json`,
`smb-download-recovery-stat.json`). Intermittent initial connection delays
remain unresolved; these passes do not establish their cause or eliminate them.

The chronological notes below retain superseded blockers and pending states.

**Earlier:** after watchdog wait-loop correction, large import returns TIMEOUT
without reboot; partial cleanup verified. Diagnostic firmware1979F60A...C42753C7
now deployed for byte/timing trace; one user retry pending. No builds during test.

**Latest blocker:** multi-megabyte attempt failed: two browsing timeouts, then
watchdog reboot on import. See final section. Do not infer broad readiness from
the smaller-file successes below.

Status: Windows server prepared; PC credentialed file operations verified.
Actual Calc login/root-open and saved-profile restart/reconnection PASS.
File Shares incremental navigation/status redraw and basic picker-driven SMB
export/import pass human review and independent hashes. Nested navigation and
65,537-byte and empty-file imports also pass. Paging initially exposed reversed
ordering; user confirms corrected ordering is better, and repeated empty import
is independently verified. Other file cases and broader resilience acceptance
remain pending.

The user created `C:\SMB_TEST`, authorized sharing it, and supplied a dedicated
local account name/password. Password is intentionally omitted from this file.
Setup required Windows UAC elevation; it completed successfully.

- Server: `192.168.2.6`, interface `Wi-Fi 4`, private profile.
- Share: `SMB_TEST`; local root `C:\SMB_TEST` (verified empty/non-reparse before setup).
- Local user: `PROF`; domain/computer `PROF_64XPRO-I5`; no admin membership added.
- Share permission: Change for that account. Directory inheritance disabled;
  account Modify, SYSTEM/Administrators/current operator FullControl.
- Firewall rule `PicoOS-SMB-Test`: inbound TCP445, private Wi-Fi4, local address
  `192.168.2.6`, remote Calc `192.168.2.17` only. Existing rules were not changed;
  this does not claim to narrow unrelated pre-existing rules.
- SMB2 already enabled, SMB1 already disabled; server policy was not modified.
- Existing shares and CMM interface `10.0.0.1` were not changed.
- Fixtures: empty `RoundTrip`, `Browse/Nested/hello.txt` containing the ASCII
  line `PicoOS SMB import fixture` plus CRLF.

Setup script: ignored `build/setup-smb-hardware-test.ps1`. Successful setup log,
original folder ACL, created-state manifest and Windows DPAPI-protected
credential are in ignored `build/smb-hardware-private/`. No plaintext password
in the setup script or project documentation. Initial sandbox DPAPI attempt
failed; credential creation succeeded under the actual user outside sandbox.

Verification: a temporary credentialed PowerShell drive opened
`\\192.168.2.6\SMB_TEST` as PROF and read the exact fixture line. Drive removed
in finally. Share ACL inspection reports only PROF Change. A subsequent SMB
connection-detail query required additional Windows privileges and failed;
therefore no negotiated-dialect/signing claim is made from that command.

A second credentialed PC check also created, read, renamed, SHA256-verified and
removed its own temporary file in RoundTrip. The folder is empty again. A later
read-only firewall inspection lacked Windows privileges; the elevated setup log
records successful rule creation, but this check does not independently verify
effective firewall filtering. Actual Calc connection is the next test.

User asked to save Settings → FILE SHARES → PC Test with server/share/account/
domain above and empty root, then leave details open before TEST CONNECTION.
Avoid serial key capture while a password is being entered.

Next acceptance sequence: connection test; picker export into RoundTrip and
import same file; independent host/hash check; nested browse; saved-profile
restart persistence; bounded larger transfers/conflicts/cancellation/reconnect.
Do not open production gates based on PC-only verification.

Cleanup when testing is finished must target only this recorded share, firewall
rule and newly created account. Preserve test files/evidence and restore the
saved original folder ACL if requested; do not remove unrelated SMB mappings,
shares, users or network settings. Do not delete this setup while tests continue.

## First actual Calc connection and redraw correction

User saved PC Test via Settings and selected TEST CONNECTION. Result:
orange `SMB SHARE IS READY`. This confirms the actual resident SMB client can
authenticate and open the configured root, not yet an import/export result.
USB capture `build/smb-first-connection-20261117.log` shows stable heap free15,688,
minimum15,416, shell stackfree5,800, network worker4,136 after the test. The
old screen's key dispatch peaked at579,462us. User reports severe flicker.

`Launcher::draw_share_settings` previously cleared the full screen on every
event/status update. Added allocation-free ShareViewState (108 bytes on Arm):
old/new selection rows, edited value only, default YES/NO only and status strip.
Unchanged polling paints no share content. Editor scrolling repaints its seven
rows without erasing title/footer; page/profile/storage transitions and explicit
display invalidation restore the whole page. Password damage tracking keeps
only displayed asterisks, not another credential copy. No ABI or config change.

All113 host tests pass, including edit deletion/empty value, masked password,
long visible tail, status clear, selection, viewport, default/catalog updates
and scene restoration. Combined standard firmware builds with stack and SRAM
flash-worker audits passing. BIN1,054,624 bytes; libc headroom50,240. Delta from
8180D0CB baseline: +3,024 flash bytes, -108 bytes headroom.

Deployed combined UF2 SHA256
`C903C7F4DFB63D71C1D617E4A583700CC34AD8A7A7B9F45F7BDCD2F37F32F45F`
after checking BOOTSEL RP2350 identity. Boot log `build/smb-view-boot.log`
reports display/keyboard/radio/SD ready, fault0, no safe mode/watchdog reboot.
Host/build logs: `build/smb-view-host.log`, `build/smb-view-combined.log`.
Other firmware kits/ZIPs have not yet been refreshed with this redraw change.
User asked to verify saved PC Test, navigation and repeated connection after
restart; physical redraw/persistence result is pending. Production gates stay
locked, Plus and STM32 untouched.

User confirms after the update: "Screen flicker is gone, and SMB SHARE IS READY
shows." This closes the basic saved-profile restart/reconnection and File Shares
navigation/test-status visual check. It does not yet verify editor scrolling,
all profile operations, multiple profiles or data transfer.

Confirmed RoundTrip is empty with an authorized read. Began COM11 capture
`build/smb-first-roundtrip-20261117.log` and asked the user to launch Network
Files, export into PC Test/RoundTrip, then import that same newly created file.
The fixture writes16 bytes (`PicOS export OK` plus LF); expected SHA256 is
`8731ef43f5d16eb9d6dbb4a84e6adc8c8cd9db1264d3cc6b08971457bd633bd1`.
After return, compare the server file and the independently downloaded private
SD copy under app9ba3915b16a948ea89efb96e605d1603/conformance/import-<stamp>.
No transfer result claimed yet.

## First picker-driven SMB round trip — PASS

User reports normal return to Diagnostics. USB records Network Files SRAM
launch, `stage2 returned status=0 app=0`, Wi-Fi up before/after. Server file:
`C:\SMB_TEST\RoundTrip\picoos-export-229540848.bin` (16 bytes). Imported SD file:
`/data/9ba3915b16a948ea89efb96e605d1603/conformance/import-229540848/picoos-export-229540848.bin`.
Independent server hash and USB-downloaded SD copy both match the expected
8731ef43...633bd1 above. Download retained at
`build/smb-human-import-229540848.bin`; exact content `PicOS export OK` plus LF.
USB verification log: `build/smb-roundtrip-usb-verify.log`.

After workload: scheduler heapfree15,696/min15,424, shell stackfree5,800,
network worker2,760, keyboard2,744, maintenance2,792. The36.2-second maximum
dispatch measurement spans the entire blocking native app interaction, not a
single-key latency measurement. No production activation change.

Next fixture created without overwriting existing files:
`C:\SMB_TEST\Browse\Nested\pattern-65537.bin`, 65,537 bytes with byte i equal to
`(i * 37 + 11) % 256`; SHA256
`3123AFCA912E156E19BCD2055EB92E944CF6E6FDB0EEF16D65464342AD1F5A1A`.
User asked to repeat the short export, then browse/import this larger file,
checking Backspace stays in Nested and Escape returns to Browse. Capture
`build/smb-nested-import-20261117.log` running; result pending.

## Nested navigation and 65,537-byte import — PASS

User reports all requested behavior worked: Backspace stayed in Nested,
Escape returned to Browse, reentry and import returned to Diagnostics with no
reported error/reboot/flicker. USB confirms `stage2 returned status=0 app=0`,
Wi-Fi up before/after. Independently downloaded
`/data/9ba3915b16a948ea89efb96e605d1603/conformance/import-400407867/pattern-65537.bin`
to `build/smb-import-pattern-65537.bin`. Exact65,537-byte size and full SHA256
3123AFCA...D1F5A1A match the source fixture above. Verification log:
`build/smb-nested-usb-verify.log`.

Margins after workload: heapfree15,696/min15,424, shell stackfree5,800,
network worker2,736. The62.9-second max dispatch spans the full interactive app
invocation, not one key's latency. This verifies multiple reads across transfer
buffer boundaries, not yet multi-megabyte files or the whole acceptance matrix.

Next prepared `C:\SMB_TEST\Paged\Folder01` through `Folder18`; only Folder18
contains `empty.bin` (zero bytes), SHA256
`E3B0C44298FC1C149AFBF4C8996FB92427AE41E4649B934CA495991B7852B855`.
User asked to export again into RoundTrip, then import this empty file through
Next page/Previous page navigation. Capture `build/smb-paging-empty-20261117.log`;
result pending. No existing files overwritten.

## Empty import and ordering finding

User reports no explicitly wrong behavior except Folder18,17,16... order.
Independent USB download of
`/data/9ba3915b16a948ea89efb96e605d1603/conformance/import-1916465628/empty.bin`
to `build/smb-import-empty.bin` verifies0 bytes and SHA256E3B0C442...B855 above.
The300-second capture had expired before this invocation; it contains health
lines only, so do not claim a captured app=0 result for this run.

Investigation: device SMB and SD providers passed through enumeration order,
unlike simulator sorting. Added shared `calc/directory_page.hpp`: folders first,
ordinal UTF-8 name order, globally across pages. Uses existing page storage,
one boundary entry and rescans; no additional permanent RAM or heap index.
The underlying libsmb2 directory allocation is unchanged. SMB processing checks
cancellation and a10-second sort deadline. SD uses FatFs directory rewind.

Host114/114 pass: reverse/rotated input, mixed kinds, all offsets and page sizes,
end/empty pages, cancellation and actual SD-provider forward/backward paging.
First host build hit test-only static-span deduction errors; corrected to an
explicit dynamic span, then all tests passed. Combined firmware audits pass.
BIN1,055,408 (+784); libc headroom50,240 unchanged. Static list frames: SMB944,
SD1,160 bytes; physical worker margins need rechecking after the sorted test.

Deployed UF2 SHA256
`545C5AC7AA583FB44807667C61AE28FD8B22913FAEE205482136FBA06F5AA72C`.
BOOTSEL RP2350 identity verified. Startup reports all devices ready, fault0,
no safe mode or watchdog reboot. Logs `build/directory-order-host.log`,
`build/directory-order-combined.log`, `build/directory-order-boot-and-test.log`.
User asked to verify Folder01–08,09–16,17–18 pages and Previous page, then
repeat empty.bin import. Await outcome; no production-gate change.

Sorted physical retest: user reports "That was better!" after the requested
page review. Independently downloaded
`/data/9ba3915b16a948ea89efb96e605d1603/conformance/import-252961480/empty.bin`
to `build/smb-sorted-import-empty.bin`:0 bytes, expected empty SHA256. Capture
contains launch but expired before return; do not claim recorded app=0 for
this run. Follow-up health log shows shell stackfree5,800, network worker2,456,
heapfree15,696/min15,424; no observed resource exhaustion from sorting.

Next fixture: `C:\SMB_TEST\Browse\Nested\pattern-2097153.bin`,2,097,153 bytes.
Byte i is `(i * 37 + floor(i / 256) + 11) % 256`; SHA256
`66E29655985D59592D32EAFB6052EA4A02F81D0852C1B60B89A94A89B50597C5`.
User prompted to repeat the short export and import this file, allowing up to
two minutes without retrying. Capture `build/smb-large-import-20261117.log`
uses a600-second window. Outcome/hash pending. Other standard firmware kits
and ZIPs are refreshing in `build/smb-refresh-*.log`; not yet claimed complete.

## Multi-megabyte failure and diagnostic wait-loop defect

User clarifies first two app exits occurred while navigating to the export
folder. USB reports app=-15/TIMEOUT twice, Wi-Fi up afterward. Third attempt
reached export/import and restarted. USB records watchdog_reboot=yes,
boot_fault=6 app=yes fingerprint0x5b91a39b safe_mode=yes. User reports the PC
was excessively bogged down; server load may explain browsing timeouts but has
not been proven causal. Avoid further transfer tests during builds.

Server contains completed16-byte `picoos-export-554312593.bin`. SD private
`conformance/import-554312593` contains only the0-byte
`.picoos-import-pattern-2097153.bin.part`, no completed large-file publication.
Evidence retained; zero directory size after crash does not prove zero bytes
were written before metadata was flushed. USB listing: build/smb-timeout-usb.log.

Source inspection found Network Files polls job status and sleeps without
input/presentation while transfers run. Those calls do not feed the foreground
watchdog; input/presentation do. This is a definite fixture defect capable of
resetting long transfers after about8s; hardware retry still must verify it
explains this restart. Both loops now poll input, honor Escape/F10 cancellation,
and emit phase-only log messages (no credentials/paths). APP_DEVELOPMENT records
the long-job input/watchdog requirement. No visual-progress polish added.
Host/app builds underway in build/smb-wait-*.log; corrected app not yet deployed.

All seven standard kits/ZIPs completed refresh with ordering/UI fixes before
this fixture edit (build/smb-refresh-package.log). The changed fixture will need
matching file-exchange/combined seals and SD package deployment. Current Calc
remains at launcher in safe mode until the reviewed matching update is loaded.

## Corrected diagnostic deployed; controlled retry pending

Host114/114 and native package builds pass (build/smb-wait-host.log and
smb-wait-apps.log). New network-export.capp5,844 bytes, SHA256
8EEC4F974898D4003A422858951C918C860E194E7D20080F36DFE5E9912408E1.
Backed up previous4,792-byte package to build/network-export-before-wait-fix.capp
(SHA256901cdb33...6fd8734), then USB-uploaded and verified the new package at
/apps/PicoOS/Diagnostics/network-export.capp.

Matching combined allowlist image built with one worker/below-normal priority:
UF2 SHA256FF4835F62F29A5A6C8DD3C808A0BAAB72FB9A4AFCA76ED326DA64D3DF07F39A7.
BIN1,055,408, libc headroom50,240 unchanged; stack/flash safety audits pass.
Verified RP2350 BOOTSEL and flashed via USB. Boot now reports all devices ready,
watchdog_reboot=no, fault0, safe_mode=no. No heavy builds running for retry.

User prompted to make one export/import attempt using the2,097,153-byte source,
stop/report exact phase on error, and allow up to two minutes. Capture
build/smb-large-retest-20261117.log (900s). Success/hash still pending; earlier
browsing timeouts remain unexplained, with user-reported PC overload plausible.
Other file-exchange/combined ZIP copies still need the revised fixture/allowlist;
no builds will run during this transfer test.

## Corrected wait loop: no reboot, but import still times out

User reports STAGE 2 APP ERROR. Capture build/smb-large-retest-20261117.log shows
five app-info prefixes (export picker/running/complete, import picker/running),
then app=-15/TIMEOUT and Wi-Fi remains up. No watchdog reset. Dispatch duration
114.8s includes user navigation and cleanup; not a measured transfer rate.
Heapfree15,696/min15,424, worker stackfree2,440, shell5,800.
USB lists import-34643966 as empty: temporary cleanup succeeded and no failed
large download was published. Earlier crash's stale staging evidence remains.

The phase message bodies were unexpectedly blank: Services::log mixed SDK
printf with libc fwrite. Routed message bytes through pico stdio_put_string,
with INT_MAX-bounded chunks, preserving explicit byte lengths. Added
validation-only DeviceExchange start/progress/terminal counts and elapsed time,
plus SMB read errno/requested length/duration on error. No credentials or paths
in these trace lines; no change to transfer timeout, retry or publication rules.

Combined build and stack/flash-safety audits pass; BIN1,055,936 (+528), libc
headroom50,240. UF2 SHA256
1979F60AFB65ED48B7ABBB65845EF657FDB61B6FB90DFEBBB8CFAF3EC42753C7.
Verified BOOTSEL RP2350 then flashed. Boot all devices ready, fault0,
safe_mode=no/watchdog_reboot=no. App package remains8EEC4F97...12408E1.
Build log build/smb-trace-combined.log; capture build/smb-large-trace-20261117.log
(900s). User prompted for one retry with no builds running; result pending.
Packet-monitor status query required additional Windows elevation and failed;
no packet capture or network-monitor configuration was started/changed.

## Sustained import passes with independent hash verification

User reports "STAGE 2 RETURNED". Capture
`build/smb-large-trace-20261117.log` records the 16-byte export in 594 ms,
then all 2,097,153 import bytes in 18,216 ms, terminal result=0/state=4,
and stage2 status=0/app=0. Wi-Fi remains up; no restart. Shell stackfree
5,800, network worker 2,472, scheduler heapfree 15,696/min 15,424.

Downloaded the completed SD file
`/data/9ba3915b16a948ea89efb96e605d1603/conformance/import-83389689/pattern-2097153.bin`
through USB to `build/smb-import-pattern-2097153.bin`. Its length is 2,097,153
and independently calculated SHA256 is
`66E29655985D59592D32EAFB6052EA4A02F81D0852C1B60B89A94A89B50597C5`,
exactly matching the server fixture. USB log: `build/smb-large-trace-usb.log`.
This proves this sustained import; earlier intermittent timeouts remain
unexplained. No claim that trace instrumentation repaired the transport.

Next: Escape about three seconds into the same import, verify incomplete-file
cleanup and unchanged server source. Capture `build/smb-large-cancel-20261117.log`.
No builds during the transfer. Broad acceptance and production gates remain open.

## Live Escape cancellation passes

User reports normal return without observed error. Capture
`build/smb-large-cancel-20261117.log` records successful 16-byte export (144 ms),
then cancellation of the 2,097,153-byte import after 49,152 bytes / 2,053 ms:
result=-7, state=6, stage2 status=0/app=0, Wi-Fi up, no restart. Independent USB
enumeration of `conformance/import-1105793216` returns no entries: neither
staging file nor completed download remains. USB log:
`build/smb-cancel-inspect-usb.log`. Server export picoos-export-1105793216.bin
is 16 bytes; source pattern-2097153.bin remains 2,097,153 bytes with SHA256
`66E29655985D59592D32EAFB6052EA4A02F81D0852C1B60B89A94A89B50597C5`.
Worker stackfree 2,464, shell 5,800, heapfree 15,696/min 15,424.

Next user check: F10 during the same large import, then reopen the fixture,
export again and import pattern-65537.bin to completion. Capture
`build/smb-large-f10-20261117.log`. No competing builds. This does not yet
validate cancellation during connection/publication or network loss.

## F10 cancellation and immediate recovery pass

User reports both runs looked right. `build/smb-large-f10-20261117.log` records
cancellation at 258,048 / 2,097,153 bytes after 1,932 ms, result=-7/state=6,
stage2 status=0/app=0, Wi-Fi up and no restart. USB listing confirms
`conformance/import-1466848726` is empty. The next run imports the same large
file, not the requested 65,537-byte fixture: 2,097,153 bytes in 15,617 ms,
result=0/state=4, app=0. USB STAT of
`conformance/import-1494532977/pattern-2097153.bin` returns size 2,097,153 and
SHA256 `66E29655985D59592D32EAFB6052EA4A02F81D0852C1B60B89A94A89B50597C5`.
This repeat uses device-side hashing; the earlier full download remains the
independent host hash proof. Inspection log: `build/smb-f10-inspect-usb.log`.
Worker stackfree 2,392, shell 5,800, heapfree 15,696/min 15,424.

User observed home flicker during these checks. Source main.cpp draws on USB
maintenance open/close and reopens root on close; several list/hash sessions
were just issued. Explained this likely cause and stopped USB sessions. No
independent persistent-idle-flicker defect established or claimed repaired.

Next fixture: `C:\SMB_TEST\NameCheck\Boundary check 4097.bin`, created without
overwriting existing files. 4,097 bytes, byte i=(i*29+7)%256, SHA256
`1C33F7415FF963382F8B53DA1B7C03352AB29641F939B0E47ACDC99C1274E1F3`.
User asked to observe idle home for 15 seconds first, then import this fixture.
Only passive logging runs: `build/smb-spaced-boundary-20261117.log`.
No USB file sessions/builds during observation. Result pending.

## Spaced filename and 4,097-byte import pass

User reports correct behavior. Capture expired before the test, so no captured
app=0 or duration is claimed. USB download from
`conformance/import-3168954419/Boundary check 4097.bin` to
`build/smb-import-spaced-4097.bin` verifies 4,097 bytes and host-calculated SHA256
`1C33F7415FF963382F8B53DA1B7C03352AB29641F939B0E47ACDC99C1274E1F3`.
USB inspection log: `build/smb-spaced-inspect-usb.log`.

User was away during requested idle observation; that check is inconclusive.
Later flicker coincided with our next USB listing/download. Documented as the
visible maintenance-session redraw; separate idle defect remains unestablished.

Next: user adding PC Nested profile using existing test account/server/share,
root Browse/Nested, preserving PC Test. Verify TEST CONNECTION and both entries
before picker switching/confinement. Passive capture
`build/smb-second-profile-20261117.log` runs for 3,600 seconds. No builds or USB
file sessions during the user's visual checks.

## Second rooted profile: save and test connection pass

User confirms the PC Nested setup, TEST CONNECTION and both-profile listing
went smoothly. Original PC Test remains unchanged; PC Nested uses the same
server/share/test account with root Browse/Nested. Health trace retains heapfree
15,696/min 15,424 and network stackfree 2,392. No reboot-persistence claim for
this newly added profile yet.

Requested export through PC Test/RoundTrip, followed by import through PC Nested:
direct hello.txt/pattern-file contents, no parent row, Backspace stays, then
pattern-65537.bin import. Passive capture remains
`build/smb-second-profile-20261117.log`; transfer/hash outcome pending.

## Export-picker timeout after profile rename

User reports WAITING FOR FILES then return to launcher. They renamed the
original profile from PC to PC TEST and ask whether saved masking asterisks
replaced the password. Capture records export picker then app=-15/TIMEOUT,
Wi-Fi up, no restart; no export-running trace. Exact picker phase is pending.

Read-only code review: Controller::begin_edit copies the full actual profile;
the renderer's ShareViewState::visible_text returns a separate masked buffer;
save updates from the draft. No path found that turns a name-only edit into
an asterisk password. The actual on-card credential was not read. Existing
share UI, incremental-view and catalog test binaries pass; no new regression
test or firmware change made.

Current read-only PC snapshot: CPU28%, free memory16,567,976 KiB out of
33,517,640 KiB; both RoundTrip and Browse/Nested exist. This does not establish
load during the failed attempt or rule out network/server delay. No processes
or system settings changed. User asked to test both profiles once without
editing, and identify whether timeout preceded listing or followed folder
selection. Capture stays active; rooted profile/switching acceptance pending.

Both TEST CONNECTION actions subsequently report SMB SHARE IS READY (user),
without profile edits. Saved credentials are usable; no mask-password failure
established. User clarifies the failed attempt never displayed any folders and
appeared frozen for roughly10–15 seconds, but browsing now works again. Current
trace does not distinguish connection from initial root enumeration. Intermittent
timeout remains unresolved, not attributed to server load or declared fixed.
Requested continuation of the currently open test through PC TEST/RoundTrip
export and PC Nested/pattern-65537.bin import with root-navigation review.

## Rooted profile switching and import pass

User confirms direct rooted file listing, no parent row, Backspace no-op and
normal return. Capture `build/smb-second-profile-20261117.log` records 16-byte
export in 183ms, 65,537-byte import in 774ms, app=0 and Wi-Fi up. Downloaded
`conformance/import-5372721097/pattern-65537.bin` independently over USB to
`build/smb-rooted-import-65537.bin`: 65,537 bytes, SHA256
`3123AFCA912E156E19BCD2055EB92E944CF6E6FDB0EEF16D65464342AD1F5A1A`.
Inspection log `build/smb-profile-switch-usb.log`. Heapfree15,696/min15,424;
network stackfree2,392. Prior timeout remains unresolved.

Restart for persistence: initial picotool application reboot produced no new
startup evidence. Entered BOOTSEL, verified RP2350 INFO_UF2, then rebooted to
the existing application. No firmware writes. Startup reports all devices
ready, boot_fault=0/app=no/safe_mode=no. watchdog_reboot=yes follows deliberate
USB reboot; not classified as a spontaneous app failure. Capture
`build/smb-profile-reboot-20261117.log` active. User asked to confirm both saved
profiles, then export to Shared/usb-transfer-test and import PC Nested/hello.txt.
Outcome and file verification pending.

## Saved profiles survive restart; Shared-to-SMB switching passes

User confirms both profiles remain and rooted contents/normal return are correct.
`build/smb-profile-reboot-20261117.log` records 16-byte SD export in75ms, 27-byte
SMB import in186ms, app=0 and Wi-Fi up. Heapfree15,696/min15,424, shell5,800,
network stackfree2,544 after restart.

Downloaded `/shared/usb-transfer-test/picoos-export-118235384.bin` to
`build/shared-after-reboot-export.bin`:16 bytes, expected SHA256
`8731EF43F5D16EB9D6DBB4A84E6ADC8C8CD9DB1264D3CC6B08971457BD633BD1`.
Downloaded `conformance/import-118235384/hello.txt` to
`build/smb-after-reboot-hello.txt`:27 bytes, SHA256
`90A5F974D9C1BC38C4F4A98C591B7186EF6AF255B6D17E3DFDE4857BC98F231B`,
matching a fresh independent hash of C:/SMB_TEST/Browse/Nested/hello.txt.
Inspection log: `build/smb-mixed-inspect-usb.log`.

Ran existing restricted WIFI_RECOVER only with the app returned/no active job.
`build/smb-after-profiles-wifi-recover-20261117.log`: app_task=yes,
observed_down=yes, link=up, ntp=resynchronized, elapsed_ms=6140, TEST PASSED.
Only Pico Wi-Fi affected. This is idle reconnect after SMB use, not a
mid-transfer-disconnection test. Next user test exports PC Nested/Export here,
then imports Shared/usb-transfer-test/roundtrip.bin, verifying a fresh SMB
session and reverse provider switch. Capture
`build/smb-after-wifi-recover-20261117.log` active, no builds or file sessions.

## SMB export after Wi-Fi recovery and reverse provider switch pass

User confirms normal behavior. Capture `build/smb-after-wifi-recover-20261117.log`
records16-byte export in3,012ms,65,537-byte Shared import in468ms, app=0,
Wi-Fi up/no reset. Server file
`C:/SMB_TEST/Browse/Nested/picoos-export-375238894.bin` is16 bytes with expected
SHA256 `8731EF43F5D16EB9D6DBB4A84E6ADC8C8CD9DB1264D3CC6B08971457BD633BD1`.
Independent USB download from `conformance/import-375238894/roundtrip.bin` to
`build/shared-after-smb-reconnect-import.bin` is65,537 bytes, SHA256
`D96DB8728920B0BBBF53048193BCE0238A30A7D7D01B16ECD1C1C892D972BEDB`,
matching USB STAT of `/shared/usb-transfer-test/roundtrip.bin`. Inspection log:
`build/smb-reconnect-inspect-usb.log`.

Heapfree15,696/min15,424, shell stackfree5,800, network2,504, maintenance2,476.
Capture stopped; no active USB client/build or pending human test. Device at
launcher. This closes fresh SMB transfer after idle Wi-Fi recovery, not loss
during a live copy. Larger SMB exports, name/conflict cases and interrupted
connections remain pending; intermittent open timeouts are still unexplained.

Reviewed the restricted SHARED diagnostic as a basis for automated SMB tests.
No SMB command exists yet; no source/firmware change made. Future automation
must explicitly target a disposable test subtree, use unique create-new files,
preserve pre-existing finals/staging directories and report actual provider
phase errors without leaking credentials. Do not declare broad acceptance from
the completed subset or hide timeouts by unmeasured timeout/retry changes.

## Automated matrix and UTF-8 filename correction

Implemented restricted `SMB` USB command: exact unique saved-profile name from
Shared selector plus exact remote Automation/PICOOS-TEST.txt marker required;
unique create-new outputs and bounded network-worker ownership. Full host suite
114/114 passes, including new rename/password-reload and command-gating checks.
First matrix on174896CBDE503AB52F4103945B8E459E7E5F91E5772C40BE21A1A9A10B934F49
passes0/1/4095/4096/4097/65537/2097153-byte export/import and duplicate-final
rejection. Independently generated PC hashes match all7 server files:
`build/smb-auto-server-hashes.json`.2MiB export11,903ms/import15,483ms.
Logs `smb-auto-matrix-20261117.log`, `smb-auto-reject-profile.log`.

FatFs previously interpreted char paths as ANSI/OEM although ABI paths are
validated UTF-8. Build-tree config now explicitly sets FF_LFN_UNICODE=2; SDK
checkout remains pinned/unmodified. Added real UTF-8 ±/⌖ and160-byte filename
cases, incomplete regular staging reuse, cancellation after partial upload and
before publication, and staging-directory preservation.
BB4DC2853E057AB81CA89FDD0F5618A3A4AADE344864E07B4A0A54E97FC0C959 passes all9
cases. `build/smb-auto-names-matrix-20261117.log` reports TEST PASSED.
PC hash verification `smb-auto-names-server-hashes.json` verifies exact names,
contents and no cancelled/staging leftovers. Directory KEEP.txt retains SHA256
B1D35A7113CEF2285D9485B4FFDF3392DBB82A9697AD2542A56AE4170FD2496A.
USB listing `smb-auto-names-inspect-usb.log` confirms actual Unicode SD names
for private directory smb-auto-0000000041187ad3/in (returned listing was also
captured in tool output). Missing-marker negative test explicitly moved our
marker aside and restored it in finally: successful connection/enumeration then
refusal before any source creation. `smb-auto-reject-marker-verified.log`.
An earlier selector spelling PC Nested failed profile lookup instead and is
not counted as marker rejection.

Newest build8EB5153E255F4E8705A96F79D06A3801D917CFB59919F50A0C70C38F36889FD4
adds import-side staging checks and mid-upload Pico Wi-Fi reconnection/recovery.
BIN1,064,104, libc headroom50,192; stack/flash checks pass. Verified RP2350
BOOTSEL, flashed, clean startup all devices ready/fault0/no safe mode/no watchdog
reboot. `build/smb-auto-loss-matrix-20261117.log` currently running, no builds.
No transport-policy, credential, PC-network, Plus or STM32 changes. Outcome
pending; do not claim interrupted-link acceptance yet.

The above run finished with a recovery failure, not a pass. All nine size/name
cases and import staging/cancellation/directory tests succeeded. Wi-Fi dropped
after65,536 bytes; transfer timed out at77,824 acknowledged bytes after33.5s.
Wi-Fi/NTP recovered. Remote final absent, staging present; immediate same-name
retry returned IO(-3) in132ms including51ms connection. No restart.
Run smb-auto-0000000003221958; server staging length81,920 and SHA256
76E67C1CB1F809DF4A569AC8C57AD0751DC85CEBB8300A41BC9DD4783EF4AD49.
Preserved evidence. A later exclusive read succeeded; that does not establish
whether a transient handle/lock prevented immediate cleanup. Added numeric
operation/NTSTATUS failure traces for diagnosis, no credential/path logging and
no timeout/retry policy changes. Trace firmware2B747E20...475216C builds with
BIN1,064,576/headroom50,192 and passing stack/flash audits.

Trace firmware2B747E20...475216C cleanly booted. First command timed out in
connect at10,035ms before marker/enumeration/writes (`smb-loss-trace-matrix.log`),
localizing one instance of the older intermittent picker timeout. A separate
deliberate repeat connected in64ms and passed all pre-interruption cases.
`smb-loss-trace-matrix-second.log` then reproduced write/close/stat timeouts
(-116, NTSTATUS c00000b5), followed by unlink=-26 (ETXTBSY/sharing conflict)
after successful reconnect. This rules out a local SD error for that retry.
Run smb-auto-0000000003c34deb staging94,208 bytes; both interrupted files and
their hashes are preserved in build/smb-interruption-evidence and
build/smb-interruption-server-evidence.json. No final was published.

Pinned libsmb2's Pico configuration allows TCP to linger; lwIP previously did
not support SO_LINGER. Proposed fix enables that socket option and explicitly
uses zero linger at session destruction. Successful jobs still fsync and close
their files before teardown; abandoned queued traffic must not keep the old
server handle alive. Other socket defaults stay unchanged. Sharing/lock errors
now map to RESOURCE_BUSY rather than generic IO. Build/test outcome pending.

AA9C6E7CE9684D3B44494C75A607C83E224FE675BFAC9D31058F4E8244411DF3
(BIN1,065,824, headroom50,192) passes the complete upload-loss matrix, including
all nine earlier cases. Run smb-auto-000000000196b309, log
build/smb-teardown-matrix.log. Wi-Fi disconnect leaves no final and one staging
file; after reconnect the immediate same-name retry succeeds and its2MiB final
re-import matches the expected SHA256. No restart. Independently regenerated
PC byte patterns and hashes match all nine exports plus recovered upload;
cancelled/staging files absent, fixed directory sentinel unchanged. Manifest:
build/smb-teardown-server-hashes.json. Verifier rejects earlier failed logs.

Failure cleanup itself took54s on this run: subsequent CLOSE/STAT on the dead
session accumulated waits. A follow-up now destroys the failed session at the
first transport IO/timeout; the copy engine can still close its independent SD
handle. libsmb2's generic -1 must map to IO, not EPERM. Actual login rejection
is distinguished by NTSTATUS. Added download-side disconnect/retry and one
synthetic nonexistent-account denial followed by real-profile recovery; no
incorrect-password attempts against the real user and no saved-profile edits.
Follow-up build and physical result pending.

6E4E7D12FC570DC2A1161AF6ED29F845F952ABA23CB37754665F1834A16D1809
(BIN1,067,320/headroom50,192) boots cleanly and passes all size/name/staging
checks plus BOTH interrupted directions. Upload failure cleanup21.043s including
reconnect observation; download fails promptly at98,304 bytes, SD staging/final
both absent, observed-down/fresh-NTP recovery10.877s, then retry/import/hash passes.
The subsequent blank-password synthetic-user connection unexpectedly succeeded,
so the complete command correctly failed; do not relabel that run a full pass.
Evidence: build/smb-bidirectional-matrix.log, run smb-auto-00000000014f0ec5.
All114 host tests pass in build/smb-bidirectional-host.log.

Read-only Windows inspection: Guest enabled but not in Administrators/Users;
forceguest=0; SMB_TEST share grants only PROF Change, and test-directory NTFS
grants SYSTEM/Administrators/Professor full, PROF Modify. No account/policy/ACL
changed. Blank-password guest/session semantics were not conclusively traced.
The negative fixture now uses a nonempty synthetic password and checks actual
marker metadata if session establishment succeeds, instead of equating a
connected session with file access. It runs before creating new test files.
5A979990BB04BBEC38ED8F5BC5E854E066290AF431A5E4C1E7955B57E7CA2768
(BIN1,067,392/headroom50,192) builds/audits and boots cleanly. On hardware it
rejects the synthetic account with PERMISSION_DENIED(-10), then reconnects and
reads the marker with the unchanged real profile. Full repeated matrix is now
running in build/smb-auth-check-matrix.log; no competing build/USB client.
