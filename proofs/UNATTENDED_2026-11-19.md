# Unattended standard-Calc checks, 2026-11-19

Standard Pico 2 W, stock keyboard, both USB cables, batteries out,
no GPIO accessories. Calculator pin in Slot 2 is preserved. Settled LCD captures
are actual controller-memory reads, not proof of physical flicker or key feel.

## SSH host resilience

- Corrected the disposable Paramiko fixture's packet sizing: logical fragments
  are split to at most 1024 bytes, the client's advertised channel limit. The
  prior 4093-byte send path exceeded that limit and invalidated its own stress
  test. Paramiko's channel/transport code clamps its internal remote packet
  minimum, so explicit splitting is necessary in this small-client fixture.
- Separately reproduced an actual libssh2 nonblocking keepalive stall during
  rekey/write backpressure. Reproducible generated-source patch retains stable
  payload identity and retries would-block without marking the packet sent;
  it yields to existing transport/KEX ownership. Session resumes pending
  keepalive before new channel work. No downloaded source was edited.
- SSH Terminal 0.3.2 native package: 309544 bytes; SHA256
  `8BFFD05A8093B1223632926B1A5DC677739CA2656DDE1BABAEF2FB82102D3FF2`.
  Native build and app-stack gates pass. Uploaded and readback-verified on SD.
- Final no-debug-trace Stress and WriteStalls each pass baseline authentication,
  profile/vault/migration/tamper/changed-host-key rejection, six rekeys with
  3072 output lines, exact complete plaintext digest, peer close and reconnect.
  Transport totals: encrypted RX192084/TX6356, 258 read stalls; WriteStalls
  additionally injects 16 write stalls. Logs: `build/ssh-loopback-stress.log`
  and `build/ssh-loopback-writestalls.log`.
- Upstream keepalive input SHA256 and generated patch hashes are locked in
  `dependencies.lock.json`; see `DEVELOPMENT.md` for the patch build route.
- Independent Windows SSH handshake to authorized Pi192.168.2.58 confirms
  ECDSA fingerprint `SHA256:ZCtVuI8aF2nwEhxd8dYuO9OUNLW7fE/eFVxi/CdzhUk`.
  Strict unknown-host rejection ended that handshake before authentication;
  no known-host file or server configuration was changed. Desktop shortcut
  credentials are available without writing them to logs.

## Actual LCD and Notepad

- Two static captures match at every pixel in rows0–299; footer/clock excluded.
- Notepad0.4.0 accepts immediate text, newline and symbol-picker ± insertion.
  Saved disposable `overnight-test.txt`, exited through F10, reopened and loaded
  it after the discard confirmation. Actual screen shows the exact two lines.
- USB readback: 26 bytes, `Overnight test\nSymbols: ±`, SHA256
  `bb433af33b13f7a351c05e827d0502af4e410160afca274f7288e885d3453983`.
- Existing `hw-notes.txt` remains SHA256
  `1563463c768e05c64312baaad90515f1d396663d8d54cc4f18d58ecdf718f3e4`;
  Calculator settings remain SHA256
  `74ada1fd0330e353694c454205e0e242cfe5d839f4defaf8aa07262109d13aee`.
- Disposable note remains in Notepad's private data directory. USB maintenance
  deliberately forbids deleting `/data`; its removal was refused without a
  mutation. Do not broaden that protection merely for test cleanup. It can be
  removed at a later supervised SD maintenance opportunity.
- Native returns status0/app0; observed shell free stack5824/heap24024, Wi-Fi up.
  Captures and logs are under `build/remote-ui/overnight-*` and `build/remote-ui.log`.

## Newly found launch issue

First large SSH launch reset before app entry, after the pre-launch Wi-Fi line.
Device recovered with fault0/no safe mode and all devices ready. The loader's
transient preparation path did not report completed work to the watchdog,
unlike pinning/compaction. A progress callback and bounded flash adapter are
verified for this path. Slow-source host tests cover fresh install, cached reuse,
bounded erases and failed reads without false progress or cache mutation.
Actual SSH subsequently installs/launches normally (`cache=0`) and a second
launch reuses the verified bytes (`cache=1`) without resetting.

Installed remote image SHA256:
`7DFD5AF04BEC39926EAC828BC4B306718A63D6BEB21C199F15385241069086E9`.
BIN1076216 (+112 bytes), libc49392; Loader::prepare frame1280/1536.
Full preflash backup `85B14A16F144BB35D01640473AB8DEA24AF5DA06E1E0933A8A01450246748F7C`,
readback `6E2D4E73632F2B407B124AA162D958017C812E806ED560408E57BC1557086AE2`.
All flash from0x120000 onward unchanged:
`D621B2A9774950B8EF0EC89BC23BE158D4093615152409E0127B0F2C51A5D5A2`.
Logs/backups: `build/overnight-launch-progress-flash/`.

## Actual Calc SSH acceptance

- Independently verified key matches the actual trust screen. Password login to
  authorized Pi succeeds; password was neither logged nor saved by the app.
- PTY reports32 rows/52 columns. ANSI clear/home, UTF-8 ±/⌖/°, 80 numbered output
  lines, Ctrl+Up scrollback and Ctrl+Down live view display correctly.
- Session remains usable beyond the30-second keepalive interval. Remote `exit`
  displays the final output and "Remote shell closed". Reconnect uses the saved
  trusted key and prompts for the unsaved password; second login succeeds.
- F10 closes the live second connection and returns status0/app0. Reopening
  uses the transient cache and exits normally again. Heap remains24024, shell
  free-stack minimum4552, keyboard2744 and maintenance2776 or better.
- `network_stack_low_water_free=0` refers to the optional lazy printer/share
  worker: it has not been created in this route, not a measured stack exhaustion.
  `max_key_dispatch_us` includes the foreground app's lifetime, not key latency.
- One screenshot request immediately during reconnect hit a Windows serial
  semaphore timeout. A subsequent read-only capture showed the expected password
  page, with no reset or fault. No key was replayed. Busy-handshake/capture timing
  remains a client usability limitation, not proof of a failed SSH session.
- Captures: `build/remote-ui/ssh-032-*`; native log `build/remote-ui.log`.
  This establishes these Wi-Fi workflows, not Ethernet, every server algorithm,
  long-duration unattended reliability or physical LCD repaint timing.

## Regression status

Initial full Release host run: 133/134 passed. The failed Controls Demo rendering
test assumed the pre-Slider tab order and a blank area under its dropdown.
Updated it for the current tab order and pixel-equivalent popup restoration,
and added Slider page/value/return coverage. Focused Debug2/2 and the final
Release134/134 pass (`build/overnight-final-host-tests.log`,136.78seconds).
Standard firmware, restricted storage and remote-storage builds pass all
stack/flash/headroom gates; ordinary linker map excludes remote hooks.

The pure screenshot decoder rejects bad dimensions, duplicate/out-of-order or
truncated rows, bad hex/digest, missing completion and mid-frame/end disconnects.
All10 cases pass. Actual hardware confirms PUI blocks PFT maintenance and PFT
blocks PUI; both can reopen after closing the other. No keys/file writes are
issued by that exclusion test (`build/remote-ui-exclusion.log`).

Launcher no-match search, clearing with an extra Backspace, details and grid/list
views pass in actual captures. Character Map's initially outdated SD package
was INVALID; it was replaced only after the rebuild and checks below.

## Character Map and final installed checkpoint

- Character Map0.3.0 uses shared SymbolGrid's retained selection/page damage;
  old/new cells update in place. Category/page changes clear unused cells and
  preserve the surrounding UI. Codepoint/name/UTF-8/item fields replace only
  changed suffixes; the large glyph replaces only its own35x49 region.
- Shared grid's full draw accepts the surrounding background color, preserving
  Notepad's popup. Unchanged selection/boundary input produces no drawing.
  All repository native packages rebuild and pass validation/budget/stack checks.
- Pixel oracle covers every symbol in all four categories on both dark and
  Notepad backgrounds. Actual Character Map app test verifies one initial clear,
  Backspace/boundary no-op, exact details restoration and full category cycle.
- Final full host135/135 passes in135.55seconds; focused final6/6 also passes.
  Logs `build/overnight-final-135-tests.log`, `build/overnight-character-final-tests.log`.
- Actual Calc captures verify degree, ±, metrology page2, math, Greek and technical
  categories. Backspace snapshot is byte-identical to its previous image; cycling
  categories restores the initial screen byte-for-byte. F10 returns status0/app0.
- Actual updated Notepad popup opens over a temporary unsaved two-line draft;
  Escape restores its entire pre-popup image byte-for-byte. F10 discards only
  that unsaved draft. Original user note and Calculator settings still match
  the hashes above. Final device left at launcher; no serial clients remain open.
- Character Map package18740B, XIP8192/RAM17416, SHA256
  `3415EA9B87FE5D313688D73A8A759FA46D8855BE79D1C824BB4C651F51999A7F`.
  Updated Notepad package117496B, SHA256
  `461F020E40ED121F74DFF4FD329CB770B91D6BE0F8352B5A0A96D8EF47CD8026`.
- Final installed remote UF2
  `7516449AEAA4357227CFBD6DD00DD78A8D05B3D88D9920DD6FA85AD53438320C`,
  BIN1076344/libc49392. Non-remote storage7FCC188C is1073272B/libc50984:
  remote test overhead3072 flash/1592 static RAM. Ordinary standard image8815638F
  is1042168B/libc51052 and excludes remote hooks.
- Final flash backup
  `5E1A2BA345C1A551410A871CA0F7C2613CFA29BD2BAFA44B9D8FDDCB61CEE2D7`;
  readback `9EC5148187A0B082ABA2D59DFCEDC0817764863F30082F4243787CBD95A8A70E`.
  App area unchanged SHA256
  `F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9`;
  Calculator Slot2 preserved. Logs `build/overnight-character-flash/`.
- CLOCK USB fixture correctly returns TEST_LOCKED in this storage-only build;
  WIFI_RECOVER was therefore not run. Do not mark these as failed hardware or
  passed recovery tests. They require their matching feature route.
- Portable emulator receives current SSH, Controls, TCP, Character Map and
  Notepad modules/packages only. Saved emulator data untouched. Four pre-existing
  stale Controls/TCP checksum entries were corrected. ZIP SHA256
  `3B3E775225810D45186402489C6607B8A77E815477E61A059A34BF4B930CBE8B`.
- Emulator ZIP51 and storage-kit ZIP33 manifest entries verify against their
  archived bytes. Storage kit and both Controls ZIP aliases match checksum
  `FE5C596F98E1A58F5DE1FE86400CA67E73E806C9ADA31E4DFB10F4AECAB71304`.
- Additional actual TCP checks reject `999` as an IPv4 address before saving;
  cancel restores192.168.1.100:64000/CRLF, dropdown cancellation preserves CRLF,
  Clear works and F10 returns normally. No new TCP network request was made.
  Captures `build/remote-ui/tcp-overnight-*`, `tcp-invalid-endpoint.png`,
  `tcp-cancel-restored.png` and `tcp-clear.png`.

No physical print, STM32 flash, accessory activation, user-file deletion or
power interruption was performed. See `docs/UNATTENDED_TEST_PLAN.md` for the
remaining individual tests and physical/approval dependencies.

## Morning continuation: restricted file-exchange route

- Added remote build admission for file-exchange only, alongside storage; all
  ordinary/printing/combined/PSRAM/Plus or header-less remote requests remain
  rejected. Six negative PowerShell admission checks pass.
- Corrected the file-exchange USB test mask: FILES/RESOURCES/LOADER plus
  CLOCK/WIFI_RECOVER/SHARED/SMB are allowed; printer/transport and PSRAM tests
  remain locked. Protocol admission regression and five related host suites
  pass (6/6), `build/morning-file-tests.log`.
- Current Network Files package5844B uploaded after backing up the old package:
  SHA256 `27A6976097014379B446E41BAF4CC57BDB49907BA6429FA574BE606A0211CF51`.
- Isolated SD fixture `/shared/ui-check-20261119` contains Folder01..Folder09,
  `Boundary check 4097.bin` (SHA256
  `042a02b55ba342cdd30322331816b6e4bca073f33bdb80149dc74a6f949802f4`)
  and Folder09/empty.bin. Existing files were not replaced.
- Actual Controls Demo Slider extra boundary captures pass: Left at0 and
  Right at100 leave the full PNG identical. Zero ticks clears all ticks; one
  tick appears centered. Switching readout to None erases the old number and
  extends the track with no stale pixels. F10 returned status0/app0; shell
  free stack5760, heap24024/min24024. Captures `build/remote-ui/morning-slider-*`.
- File-exchange remote build passes all gates: BIN1084240/libc49344, UF2
  `870F33A7E511D6A7CF15193EB0584CB02AF6C4C845C480F2D8AFF4CAF0123B37`.
  Nonremote counterpart BIN1081136/libc50936, UF2
  `965A69EEF96A04F6F3C1EE9F2325927FB766740C31B5FB7260498C060DEA2FAC`.
  Full backup/readback in `build/morning-file-exchange-flash/`; app region
  remains `F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9`.
- User reported a black/frozen screen and power-cycled during this transition.
  Timing relative to flashing is not established; do not label it a proven
  firmware defect or dismiss it as expected. Subsequent remote F1/capture shows
  display/keyboard/radio/SD ready, no recorded fault or safe mode. Repeated
  period/Backspace startup events were human activity, not remote replay.
- CLOCK passes with UTC offset-300 restored; WIFI_RECOVER passes with observed
  disconnect, reconnect and new NTP synchronization in8014ms. These affect only
  the Calc radio, not the shop computer's network adapters.
- SD picker export/root Backspace captures are byte-identical. Page1 shows
  Folder01..08, page2 Folder09 then files. Next/Previous restores page1 exactly;
  Escape from Folder09 returns to its parent. A4097-byte spaced-name import
  returns normally and downloaded contents match the fixture SHA above.
  Private destination `conformance/import-128311922/Boundary check 4097.bin`.
- PC NESTED opens at its configured root with no parent row; Backspace leaves
  the entire import capture identical. Its16-byte export
  `Browse/Nested/picoos-export-386405195.bin` independently hashes to
  `8731EF43F5D16EB9D6DBB4A84E6ADC8C8CD9DB1264D3CC6B08971457BD633BD1`.
  The following provider switch to Shared imports Folder09/empty.bin and
  returns normally, private directory `conformance/import-386405195`.
- Shared export then rooted SMB2097153-byte import completes in15288ms,
  status0/app0, Wi-Fi up. `build/morning-file-ui/large-import.log` records
  progress and return. Private directory `conformance/import-508584983`.
  Shell free stack5760; FreeRTOS heap15696/min15424 (lazy worker now created),
  worker stack2544, keyboard2768, maintenance2476. These are RTOS margins,
  not measured libc allocator high-water marks.
- Independent USB download of2097153 bytes matches server SHA256
  `66E29655985D59592D32EAFB6052EA4A02F81D0852C1B60B89A94A89B50597C5`.
  Empty import has size0 and standard empty SHA256. F10 cancels a new large
  import at487424 bytes/3179ms, status0/app0; private import-871199341 is empty.
  Subsequent rooted hello.txt import27 bytes completes in230ms; downloaded SHA
  `90A5F974D9C1BC38C4F4A98C591B7186EF6AF255B6D17E3DFDE4857BC98F231B`
  matches the known independent server fixture. Directory import-938568321.
  Worker stack2512, keyboard2736, shell5760, heap15696/min15424 after reuse.
- Escape at the export location selector returns normally. PUI/PFT exclusion
  passes, `build/morning-file-ui/exclusion.log`. Final root launcher capture:
  `build/remote-ui/morning-final-home.png`; no serial owner/app left active.
- Original user note and Calculator settings SHA256 still match the earlier
  preserved values. Isolated shared fixtures/private imports remain for evidence.
  Ordinary firmware rebuilt and remains byte-identical8815638F, without remote
  symbols. No whole-suite repetition was needed after the focused admission fix.
- Refreshed file-exchange kit ZIP22 manifest entries and separate remote kit
  ZIP27 entries; every archived entry matches its manifest. Remote UF2 is also
  available as `outputs/PicoOS File Exchange Remote Test - Pico 2 W.uf2`.
  ZIP SHA256 nonremote:
  `42D64AF0911EECCBBFB08D4F29D7D549D6986A64CF1C8E5906C80573B3A40743`;
  remote:
  `7C0F30BCCC3BDCC9044418F418B660554A1D0A5E8F1A7032E607251F1E9DA49A`.
  Prior file-exchange archive backed up; storage/emulator artifacts unchanged.

### 2026-11-19 — Thermal Adjust retained-controls migration

- User excluded Universal Remote from this cleanup. Remaining app candidates
  are Gage Worksheet and Grinding Tracker; neither was modified in this batch.
- Thermal Adjust 0.3.0 uses retained forms and partial updates on worksheet,
  materials and setup pages. Results/status update only when changed. Fixed
  overlapping material CTE/editor presentation, invalid Save/Use messages that
  previously waited for another key, and Home/End/Delete committed-value editing.
  Measurement model and persisted settings schema remain unchanged.
- Added independent pixel/event acceptance using the actual app entry point.
  Five focused simulator/model/UI/control suites pass. Standard native package
  validation/stack gates pass: package148548B, XIP72448B, total app RAM21512B.
  Retained controls require20KiB stack; the existing8192B call headroom remains
  enforced. No firmware budget, ABI, dependency or shared-control changes.
- Inspected build/thermal-adjust-03.png. Updated only Thermal module/package
  entries in the portable emulator, preserving data and other apps. All51 ZIP
  manifest entries independently verified. ZIP SHA256:
  5A42C9EC9C7528CF14D4A6AB664B17F80A9C079C363D3DEB4CCE799759DBAE0F.
  Native package SHA256:
  79F455ECF40DAE1EC63940074153B70CCE41F4C283260765B6D405EE9CCF8940.
- No device write/flash/input occurred in this migration; installed restricted
  file-exchange route870F33A7 and Calculator Slot2 were not altered. Thermal's
  physical acceptance requires adding its exact package to an appropriate test
  route before deployment. Do not claim it has been tested on the Calc.
- Evidence: build/thermal-final-tests.log, build/thermal-native-build.log,
  tests/host/test_thermal_adjust_ui.cpp. Backup of previous emulator Thermal
  files/manifest: build/thermal-emulator-before-03.
- Coordination clarification: user suspects earlier black screen was the firmware
  upload interval. No independent freeze is reproduced. Never ask for manual
  input during firmware upload/restart or another operation preventing it; a
  mandatory announcement for every upload is not requested.
- Next: Gage Worksheet / Grinding Tracker retained redraw migrations and their
  own pixel tests; remaining D2/D3 picker presentation/error cases and D4 capture
  printing in docs/UNATTENDED_TEST_PLAN.md. Universal Remote remains excluded.

### 2026-11-19 — Two human Slider checks

User accepted physical Slider movement/release, partial redraw appearance,
Left/None/Right readout changes, and11/21 tick layouts, with one cosmetic
exception: white square appears slightly offset inside the blue thumb.
Source and previously captured real LCD pixels show exact centering: thumb
x234..244/y87..97, white center x237..241/y90..94, common center(239,92).
Both dimensions are odd (11 and5); no half-pixel rounding in this geometry.
Do not assert the perceived issue is fixed or guess its physical cause. Retain
an optical-appearance follow-up; do not deliberately shift the centered square
without evidence. No rendering code, package or firmware was changed.
Evidence: build/remote-ui/slider-right.png (measured LCD pixels),
build/remote-ui/slider-human-offset-report.png (current launcher after exit).
User's two available hands-on checks are consumed; no further manual request.

### 2026-11-19 — Slider optical correction installed

User explicitly requested fixing the left-leaning white inset despite pixel
centering. Applied a one-pixel rightward optical correction to the5x5 inset
only; outer11x11 thumb, value coordinates and damage bounds unchanged.
Controls Demo0.4.1; shared Slider change applies to future app builds.
Existing host Slider pixel/damage suite passes across ranges, focus, endpoints,
coalesced input, readout modes and popup restoration. All standard native
packages and exact-admitted file-exchange firmware gates pass. No ABI change.
Actual Calc capture verifies inset x238..242 instead of237..241 at y92;
Right/Left restores the complete prior screenshot exactly. F10 clean return.
This proves deployment/state restoration, not human optical preference.
No further manual test requested; user can inspect later when convenient.

Installed UF2 SHA256:
9A3CFFCA013FA5598405E45F6C3F957B7E079E7F57BD14B793B0FFC0DDA85396
Remote BIN1084240/libc49344, nonremote BIN1081136/libc50936 unchanged.
Controls package151594B SHA256:
026B9DC0B72E7B83A18226C167ED2C391C9D4FB11B1F53B56412DB231560EBD8
Backup/readback in build/slider-optical-device preserves all app flash beyond
0x120000 (including Calculator Slot2), hash:
F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
Original Controls package backed up there before verified USB replacement.
Startup display/keyboard/SD ready; no recorded fault or safe mode.
Device left at Diagnostics launcher, no serial owner/app active.

Updated portable emulator (51 archived entries verified) SHA256:
A3ADCCD4872AA64A58FF521BA5A13F192EDC9AAC14C92CA419D235AE336567EE
Updated remote file-exchange kit (27 archived entries verified) SHA256:
C2888386ED4FE0C694D35D0152553D86D01F656C05691774B209301D8F3F52C4
Nonremote file-exchange kit regenerated and verified by package-bringup.
Prior storage kits remain their own older matching snapshots, not rebuilt here.
Logs: build/slider-optical-{tests,native,kit,firmware,package}.log.
Device evidence: build/slider-optical-device/slider-corrected.png,
slider-restored.png, final-launcher.png and startup.log.

### 2026-11-19 — Slider sizing revision supersedes optical offset

User reported0.4.1 now looked tilted right and requested a size correction.
Removed the positional shift. White inset is now centered3x3 inside11x11 thumb,
leaving more surrounding blue. Controls Demo0.4.2. Added rendered-mask symmetry
and small-inset ring coverage to existing Slider tests; complete Slider pixel/
damage suite passes. All standard native packages and both file-exchange
firmware gates pass. No ABI, loader, memory-budget or damage-bound changes.
Actual LCD: nine white pixels x238..240/y91..93, common thumb center239,92.
Right/Left restores exact complete screenshot; F10 returns to launcher.
Physical optical preference for this size remains unconfirmed. No extra manual
check requested; earlier position-only change was explicitly rejected.

Current installed remote UF2 SHA256:
A82E9CD9DF02CFEEB52A442E735C822170E69B7902D773DB6A83DC57C486DFE3
Remote BIN1084240/libc49344; nonremote BIN1081136/libc50936.
Controls151594B package SHA256:
705A9E901043C1B950DE0BD480F7CB076109DD05237BD01ABE81888B8AF585EA
Full flash backup/load/readback preserves all app flash beyond0x120000,
including Calculator Slot2, hash:
F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
Backup/readback/startup/captures in build/slider-sizing-device; prior package
backed up before verified USB replacement. Startup display/keyboard/SD ready,
no fault/safe mode. Device at Diagnostics launcher, no active app/serial owner.
Evidence: slider-smaller.png, slider-restored.png, final-launcher.png.
Logs: build/slider-sizing-{build,tests,native,kit,firmware,package}.log.
Portable emulator51 archived hashes verified; ZIP SHA256:
2032C5080209D7A2F4A6F35D7B693036D510EEEF31FF3B97EA07201A05BC0C67
Remote kit27 archived hashes verified; ZIP SHA256:
BF98291C73462C2F23D566F05C216C24AA00BE87ED502AEF0D59D3DBA5497456
Nonremote file-exchange kit regenerated/verified. Preserved other emulator app
files/data; old storage kits remain independent matching snapshots.

### 2026-11-19 — Centered 5x5 circular Slider inset

User confirmed3x3 square was centered but disliked it, requesting5x5 circle.
Controls Demo0.4.3 now draws centered rows3/5/5/5/3 (21 white pixels) within
unchanged11x11 thumb. No optical offset. Host symmetry/circular-mask and
incremental movement/popup/damage tests pass; all standard native packages and
both file-exchange firmware gates pass. Actual LCD mask matches the circle,
and Right/Left restores the prior screenshot byte-for-byte. Physical preference
awaits user; Slider page intentionally left open for viewing, no serial owner.
Close app before subsequent firmware/package changes. No extra human test asked.

Controls151654B, XIP73216B, total RAM22312B (unchanged allocation), package:
0617D8616E0EB865C78151D8F80EC6A4E84EE6EB2E6D75AADF923CE481AB9E79
Installed remote UF2:
28ABFB1281941F4D1066E57169DBFB465CA398BBAFCAB299E060C983E35D5C55
Remote BIN1084240/libc49344; nonremote BIN1081136/libc50936, unchanged.
Flash backup/readback preserves all app flash beyond0x120000, including
Calculator Slot2: F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
Startup all devices ready, no fault/safe mode. Evidence/backup/USB logs:
build/slider-circle-device; host/native/build logs: build/slider-circle-*.log.
Actual images: slider-circle.png and slider-restored.png.
Emulator51 archived entries verified, ZIP:
6411C9D05731C28363F3DEB2B9E9E1E7C3998928A6B1E5D72F2B083A46472AF2
Remote kit27 archived entries verified, ZIP:
A0CC03F0D45B8F1EBC08862D1AEF6E7167EB95623715824819492609383B3E8D
Nonremote file-exchange kit regenerated/verified. Other apps/data preserved.

### 2026-11-19 — Physical Slider photo evidence

User supplied .codex-attachments/56b38bee-5b38-4770-a326-9fbbe45dfa13/eeb59966-b51a-49de-813b-97ec3b88086a/10182.png after reporting that the centered5x5 circle still looks off-center physically. Photo visibly shows a wider blue margin on the right than the left, despite verified symmetric LCD memory pixels. Treat the optical issue as unresolved; neither source geometry nor screenshots establish physical visual acceptance. RGB subpixel layout/color-dependent apparent position is a hypothesis, not a confirmed panel diagnosis; photo exposure/fringing also prevents precise physical-center measurement. Next diagnostic: unchanged concentric shapes rendered in neutral gray/white versus blue/white, to isolate color-dependent appearance before any further coordinate changes. No app/firmware/device modification performed for this observation. Current Controls0.4.3 remains installed and Slider was intentionally left open in prior work.

### 2026-11-19 — Three-pixel Slider marker

User chose a vertical line instead of concentric inset and clarified width3.
Controls Demo0.4.4 draws centered3x13 line, one pixel above/below11x11 circle.
Damage bounds expanded from11x11 to11x13 including merged movement rectangles,
so the ends cannot trail. Intermediate1-pixel build was not deployed; final
three-pixel build replaces it. Shared host Slider mask/symmetry, movement,
coalescing, focus, endpoints and popup restoration tests pass. Standard native
packages and both file-exchange firmware gates pass; no ABI/budget change.
Actual Calc mask confirms39 white pixels at x238..240/y86..98. Right/Left
restores exact full screenshot. Slider intentionally left open for user; no
serial owner. Physical preference awaits confirmation. No further manual test
requested. Source geometry does not resolve the earlier subpixel hypothesis;
this is the user's chosen visual alternative, not a panel diagnosis.

Installed remote UF2:
99EB642A4DABFAA8544959AAEF0940BD4FC755834221FEFC826ED504B21D3299
Controls151594B package:
2EB57A4AC8DE20D5BB2900ED0A629C023EDF499DD6EE7272B9FE34244D2ED417
Remote BIN1084240/libc49344; nonremote BIN1081136/libc50936 unchanged.
Controls XIP73216 and totalRAM22312 unchanged. Full flash backup/readback
preserves app flash beyond0x120000 (Calculator Slot2 included), hash:
F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
Startup all devices ready, no fault/safe mode. Backup, USB and actual screenshots
in build/slider-line-device (slider-line.png, slider-restored.png). Build/test
logs in build/slider-line-*.log. Previous package backed up before replacement.
Portable emulator51 archived entries verified; ZIP:
3079D04BAC54232992BFE14965E5139D6978AACEFC6633C3B18DF23CF6466CDE
Remote kit27 archived entries verified; ZIP:
B956F74CE014463FCAA4EEEC325B0A22D835DA1258B71C7D7DB2954744ECC423
Nonremote file-exchange kit regenerated/verified; other emulator files/data
preserved. Old storage kits remain their independent matching snapshots.

### 2026-11-19 — Single-pixel tips on three-pixel Slider marker

User liked0.4.4 and requested shorter left/right columns at both marker ends.
Controls Demo0.4.5 draws3x11 body plus1x1 tips at center y-6/y+6;35 white pixels.
The blue11x11 circle/value position are unchanged;11x13 damage bounds remain.
Host mask/symmetry and full incremental Slider suite pass, standard native
packages and both file-exchange firmware gates pass. Actual LCD mask matches,
Right/Left restores exact screenshot including tips. User preference for this
refinement awaits confirmation. Slider deliberately left open, no serial owner.

Installed remote UF2:
7D08EE9D77BB2E3CD3475453E0C9E86DE2825024C84D741C2487A7802C21E89F
Controls152026B package:
AC0F64E818545F687AE8A6E90C81201B6D2366304F92B6837A43BFDA58DF12B8
Controls XIP73472B, RAM22312B,20KiB stack; all gates pass.
Remote BIN1084240/libc49344; nonremote BIN1081136/libc50936 unchanged.
Full4MiB backup/readback confirms identical app flash beyond0x120000,
including Calculator Slot2: F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
For verification, seeked file streams hash the same region directly, avoiding
large PowerShell byte-array slices. Backup/previous package/startup/USB/captures
in build/slider-tips-device. Startup all devices ready, no fault/safe mode.
Actual images slider-tips.png/slider-restored.png. Logs build/slider-tips-*.log.
Emulator51 archived entries verified; ZIP:
6C97ACAB8A89B3ECCFC1F4F467177EE671AA72709250E92852643B00D3EE3E1A
Remote kit27 archived entries verified; ZIP:
BE28E8BC9ED711676B7896F65963D8CAC5CCA151CCF2B34F9DAD15A0E303876F
Nonremote file-exchange kit regenerated/verified; other emulator files and data
preserved. Existing storage kits are independent older matching snapshots.

## 2026-11-19 — Gage/Grinding retained redraws and Thermal device acceptance

The user accepted Slider 0.4.5 and requested the remaining ordinary-app redraw
migrations, still excluding Universal Remote. Slider appearance is unchanged.

Implemented:
- Gage Worksheet 0.3.0: retained creation/feature forms, immediate validation
  labels, old/new list and measurement rows, bounded editor damage, action/status
  patches, edit cancellation restoring committed measurements, Alt+Tab reverse
  focus. Export progress uses retained Label/ProgressBar controls and changed-only
  updates; cancellation releases its job and preserves the local CSV.
- Grinding Tracker 0.5.0: retained setup/point/confirmation forms, old/new list
  rows, bounded map/cursor markers, geometry-only map redraws, and DataGrid-owned
  cell damage. Target numeric/status changes preserve unchanged labels/frame.
- Shared Label no longer submits an empty null-backed string to the display;
  empty/error/cleared/idle behavior has regression coverage. The freestanding
  native runtime now provides bounded memchr, required by size-optimized
  string_view calls. Grinding uses Release -Os to retain the existing hybrid
  96 KiB SRAM-code profile rather than raising memory limits. No schema change.

Verification:
- All 138 host tests pass (155.91 s); targeted new actual-app pixel/input tests
  cover restoration, idle non-paint, cancellation, validation, save/decode and
  export progress/cancel behavior. The full suite also ran the two existing
  Universal Remote baseline tests; no migration, device admission or changes to
  that app were performed. Full native build also enumerated existing apps.
- Standard native package/stack gates pass. Gage package190888 B, XIP92672 B,
  SRAM code92536 B, total data95240 B, stack36 KiB. Grinding134620 B,
  XIP63232 B, SRAM code63148 B, data86488 B, stack48 KiB. Thermal148580 B,
  XIP72448 B, SRAM code72244 B, data21512 B, stack20 KiB. No Plus build.
- Windows actual-module Gage/Grinding previews inspected; portable /MT modules
  rebuilt and all51 archive-manifest entries verified. Emulator ZIP SHA256:
  CC74533FE5ACE5432636AC2374090E72BEFAFB8A39B664FC0CE3BB678834719C.
- Matching restricted storage nonremote and remote firmware gates pass.
  Remote E65BCB7F00703AE31062B4BBC8F0F13F30307F3DA7F017731EB1F88A854F57DA,
  BIN1076832 B/libc49392 B; nonremote
  5C348042BC19309EAF3A62550E69639D4B94BD62AF5798A8D575EEF38594EC23,
  BIN1073744 B/libc50984 B. Exact35-entry allowlist. Network export is not
  enabled on this route; ordinary production firmware was not rebuilt here.
- Backed up changed SD packages, uploaded current matching copies, readback
  hashes verified. Full4MiB flash backup/readback preserves everything from
  0x120000 onward, including Calculator Slot2:
  F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
- Actual Calc Gage: empty initial list; created disposable UI CHECK, rejected
  missing positive actual tolerance immediately, saved a round10 mm feature,
  committed actual9.9, changed draft to99 and cancelled back to9.900. Deleted
  UI CHECK, exited and reopened to an empty collection. SRAM launch and return
  status0; first F10 app=-7 is CALC_ERROR_EXIT_REQUESTED, not a crash.
- Actual Calc Grinding: empty initial list; created UI CHECK rectangle4x2 in,
  added corner points, saved dial1.2, cancelled99 back to1.20000, moved map
  selection right/left with aligned marker/details. Deleted UI CHECK, exited,
  reopened to an empty collection. SRAM launches and returns successful.
- Actual Thermal: loaded saved preferences, typed measured1.234 immediately,
  opened Setup, opened/cancelled units dropdown, forward/reverse Tab, cancelled
  Setup back to the original preferences, F10 returned normally. Settings
  SHA256 before/after identical:
  A8DDAAF09E14061DAE7849C476E3289F530C8D8C8287F2A4F625D3FF03ABC79B.
- Device at launcher, no serial client. No physical print, external network
  operation, accessory activation or keyboard-controller firmware change.
  Native empty collection files may remain in the two app-private folders;
  no disposable record remains. Private-file deletion boundary was preserved.

Evidence: build/gage-grind-redraw contains host/native/firmware logs, package
backups, full flash images, preservation hash, actual-LCD PNGs, serial log,
portable packaging log and before/after Thermal settings. Gage/grind clean
screens confirm reloaded empty collections. Host dirty-region tests establish
paint bounds; settled screenshots do not measure physical flicker. Remaining:
brief human redraw review of these three apps, populated polygon/slot visual
variants as needed, and Gage live export progress on an admitted network route.
No pin/defrag retest is called for by these app-only changes.

Published storage artifacts: all38 archive entries and17 packages independently
verified before replacement. The three storage/Controls archive aliases share
SHA256 B03C7E01B38B4D0600AF3639C805FC8902E1AAA2E50A6B8205C56D885110A41F.
Remote output UF2/helper folder and nonremote Controls UF2 now match the installed
storage route and exact package admission. Older file-exchange output artifacts
are preserved as separate matching snapshots; do not combine their old allowlist
with the freshly rebuilt SD packages. No device operation followed the final
launcher capture. All serial clients closed normally.

## Human follow-up: Gage New form, 2026-11-19
User passed new-worksheet name typing/caret editing, unit toggle/restore, Alt+Tab
reverse focus, Escape cancel and F10 exit, without whole-screen flicker. No
worksheet was created. This accepts this form's physical behavior, not every
measurement/export workflow. Thermal's subsequent fix/acceptance is recorded in
THERMAL_CORRECTION_2026-11-19.md; Grind Quick Points in GRIND_QUICK_2026-11-19.md.

Human TCP follow-up, 2026-11-19: user passed Setup line-ending dropdown
open/cancel/restoration, Alt+Tab to Port/edit/cancel, Send text/caret/Backspace,
and F10 exit without full-screen flicker. No network sends or settings saves.
Live transcript repaint timing is not established by this form-only check.

Human SSH follow-up, 2026-11-19: user passed optional-name typing/caret,
profile dropdown open/cancel/restoration, Alt+Tab and F10 without full-screen
flicker or leftover text. No connection or save. User left the launcher visible;
no serial client active. This form check does not stand in for physical live
terminal output/scroll feel or a long-duration connection soak.

### 2026-11-19 — Gage measurement accepted; row flicker deferred
User confirmed GO actual9.9 turns green, draft99/Escape restores9.900, and
actual10.2 turns red. Individual rows flicker. User explicitly requests no
troubleshooting now because an appearance redesign is planned. Rendering is
not fully accepted; retain this observation for that redesign.
Removed only disposable UI CHECK 2 using the app's delete confirmation; captured
empty collection, exited F10 and downloaded private file through read-only PFT.
Before/after12-byte files both SHA256
781B2EB3C05AF50EC1E3BD24A433F21B74F769F13AE5B965CAE66F66BBD79F76.
Evidence: build/gage-human-20261119/human-result.png, cleanup-confirm.png,
cleanup-empty.png, remote.log and worksheets-before/after.gws.
Calc left at launcher, serial client closed; no code/firmware/artifact changes.
Next distinct human acceptance: SSH live output and scrolling. TCP intermittent
reply delay remains unresolved; no further Gage rendering work requested.

### 2026-11-19 — SSH live-display human acceptance
User answered "Looked pretty reasonable to me" to the requested Raspberry Pi
192.168.2.58 login, seq 1 60 output, Ctrl+Up/Down scrollback and normal shell
exit check. Accept the physical live-display checkpoint with no defect reported;
do not infer zero redraws, a long soak, or Ethernet acceptance. App requested
left open afterward; no remote input, serial capture, firmware or package change
performed while recording this reply. TCP delayed-response investigation remains
open separately. Next: remaining distinct acceptance gates, without repeating
this visual check or the completed pin/defrag tests.
