# USB SD file transfer

PFT1 is a small resident maintenance service on the **Pico's own USB port**.
The Calc mainboard USB-C still supplies mainboard power. The OS retains control
of FAT; Windows does not mount the SD card. No keyboard firmware change is needed.

Implemented 2026-11-16. Host protocol and actual storage-adapter tests pass;
physical acceptance results are recorded in `proofs/USB_FILE_TRANSFER_2026-11-16.md`.
This is a developer tool, not yet a graphical Windows file manager.

## Use

Use PowerShell 7.4 or newer from the project folder. Leave the Calc at the launcher and
close any serial capture or Lab window holding its COM port. Replace COM11 if
Windows assigns another port.

```powershell
.\scripts\usb-files.ps1 -Port COM11 -Action List -RemotePath /apps
.\scripts\usb-files.ps1 -Port COM11 -Action Mkdir -RemotePath /shared/tests
.\scripts\usb-files.ps1 -Port COM11 -Action Put -RemotePath /shared/tests/report.pdf -LocalPath build/report.pdf
.\scripts\usb-files.ps1 -Port COM11 -Action Get -RemotePath /shared/tests/report.pdf -LocalPath build/downloaded.pdf
.\scripts\usb-files.ps1 -Port COM11 -Action Stat -RemotePath /shared/tests/report.pdf
```

`Put` replaces an existing remote file after verification. `Get` requires
`-Force` to replace an existing local file. Create parent folders first.
`-LogPath build/usb-transfer.log` saves unrelated USB diagnostic lines.
After app changes the launcher rescans its catalog. Uploading does not launch an
app, bypass the hardware-validation allowlist, print, or flash firmware.
Read-only listing/download/checksum requests from the catalog now update only
the footer when entering and leaving USB maintenance, preserving the folder,
search and selection. Shared-file transfers also leave the app catalog intact.
App publication/removal/folder changes, including journal recovery that may
publish an app, request a catalog refresh. The dirty indication survives failed
cleanup and cancellation until that refresh is acknowledged. Entering from a
different resident page can still require scene restoration. This corrects the
whole-screen flashing reported on 2026-11-17; visual acceptance of this refinement
is pending. Passive serial logging alone does not open a PFT session.

Reads: `/apps`, `/shared`, `/data`, plus the exact printer-catalog file
`/picoos/printers.pprf` for persistence verification. Writes: `/shared` and
`.capp` packages beneath `/apps`. Directory creation is limited to apps/shared.
Wi-Fi credentials and general OS configuration paths are inaccessible.
Version 1 supports ASCII paths up to 192 characters and files up to 4 MiB.
Single-file removal is available with `-Action Remove -ExpectedSHA256 <hash>`;
the device verifies that exact existing file before deleting it. Back up first.
Directories and protected paths cannot be removed. Rename, recursive copying,
resume, general remote execution and USB mass storage are not provided. The
trusted physical USB connection is not authenticated.

## Ownership and recovery

The shell accepts a session only when no foreground app or conflicting network
job is running. Normal key actions are suspended while connected; Escape cancels.
Disconnect or 20 seconds idle after a sequenced request finishes abandons an
incomplete upload. Synchronous verification/commit time is not idle time;
partial or malformed frames do not prolong an active session.
New sessions and startup perform recovery before allowing transfers.

Cleanup is checked, not assumed. CLOSE/CANCEL report CLEANUP_PENDING if a FAT
close or recovery operation fails. The session continues excluding app launches,
Settings actions and named TEST execution; Escape retries cleanup rather than
silently returning ownership. A reconnecting host can retry with a fresh OPEN.
Disconnected/expired sessions do not repeatedly hammer a failed close. The
existing transfer cursor remains intact for an explicit retry. A failed close
of a temporary stack-owned file/directory latches the store unavailable until
restart; its temporary file must not be deleted or published in that state.
Package-validation closure is checked before publication too. These software
fault cases pass host checks; no new physical SD-failure test was performed.
This is transfer-session exclusion, not the complete OS shutdown barrier.

Uploads use 512-byte chunks, sequential offsets, SHA-256, a flushed staging file,
readback verification and the existing recoverable file-replacement procedure.
Packages also pass the normal package/ABI/integrity validator. A small durable
journal records the destination before replacement. A complete old or new file
survives the tested interrupted-operation model; this does not make FAT immune
to arbitrary card/controller failure or physical power loss. Keep backups.
An error after publication but during cleanup can leave the new complete file
in place: reopen, recover, then use Stat rather than blindly retrying a write.
An invalid recovery journal fails closed and requires investigation.

Downloads are staged on the PC and checksum-verified before replacing the local
destination. Protocol errors are reported, not automatically retried.
The Windows client shows byte-count progress, followed by upload verification.
Add `-Verbose` for periodic byte counts in captured console output.
During an active session the shell processes up to 1,280 input characters per
tick and yields for 1 ms; outside a session its existing 256-character/10 ms
schedule is unchanged. This bounds work while avoiding the previous long pause
between fragments of each USB frame. SD staging still syncs every upload chunk.
One session-owned FAT file cursor is reused for sequential chunks and checksum
reads; it closes at read EOF, path/mode changes, publication, cancellation,
disconnect, timeout and session exit (including before named tests). This avoids
reopening the file and rewalking its allocation chain for every 512-byte chunk.

## Wire protocol

ASCII newline frames: `PFT1 <8-hex-session> <sequence> <verb> [arguments]`.
Replies: `@PFT1 <session> <sequence> OK|ERR <payload>`. Paths and bytes are hex.
OPEN has sequence 0 and returns chunk size 512; subsequent requests increment
sequence exactly. Tokens correlate replies; they are not security credentials.
Commands: OPEN, CLOSE, CANCEL, STAT path, READ path offset, LIST path index,
MKDIR path, PUT path size sha256, DATA offset bytes, COMMIT, REMOVE path sha256.
Buffers, frame length, file size and listing index are bounded. Diagnostic text
shares CDC but lacks the protocol prefix. Host and device filter accordingly.

Source: `firmware/src/app/usb_transfer.*`, `usb_file_store.*`, shell main loop,
and `scripts/usb-files.ps1`. No new runtime dependency or application ABI change.

## Restricted unattended diagnostics

The separate controller-update candidate additionally admits `CONTROLLER_RTC`
through `scripts/usb-test.ps1`. It enables the optional RTC until STM32 reset,
after checking the current controller identity/capability under the keyboard bus
lock. It refreshes the ordinary controller session afterward. No file/flash or
power command is sent. A successful result means admission was acknowledged,
not that oscillator/time/retention acceptance passed. A missing or corrupt reply
can occur after admission; inspect RTC status rather than assuming it stayed off.
The command is absent from ordinary firmware and refused by other test masks.
No new keyboard reflash is needed to admit RTC in the combined acceptance session.

Storage validation firmware admits only `FILES`, `RESOURCES` and `LOADER`:

```powershell
.\scripts\usb-test.ps1 -Port COM11 -Test FILES
.\scripts\usb-test.ps1 -Port COM11 -Test RESOURCES
.\scripts\usb-test.ps1 -Port COM11 -Test LOADER
```

These resolve the same fixed paths and exact package seals as manual validation
launches, run with the automated-test flag, and release USB file ownership before
execution. No arbitrary path or general remote launch command is added. Ordinary
firmware still admits no tests; storage mode cannot submit a printer job, admit
PSRAM or start a network test through this route.

Printing/combined validation firmware also supports explicit named diagnostics:

```powershell
.\scripts\usb-test.ps1 -Port COM11 -Test PDF -LogPath build/pdf-test.log
.\scripts\usb-test.ps1 -Port COM11 -Test FILES
.\scripts\usb-test.ps1 -Port COM11 -Test RESOURCES
.\scripts\usb-test.ps1 -Port COM11 -Test LOADER
.\scripts\usb-test.ps1 -Port COM11 -Test CLOCK
```

The four package tests use the existing automated-test flag, exact package/placement/digest
allowlist, complete identity audit and safe-mode gate. PDF writes a local report;
the other three run existing file/resource/loader checks. They return to the
launcher. Unknown names and ordinary firmware reject TEST. Upload never runs a
test. A TEST command closes the transfer session before execution and sends a
correlated `@PTEST1 token sequence DONE result` on completion. No automatic retries.

`-Test PRINT` explicitly submits **one physical page to the saved default printer**.
`-Test PRINT_CANCEL` now requires the private PC endpoint file and redirects
the job to port19104 before requesting cancellation. It must never open the
saved printer's port9100: even a zero-byte connection can have device-specific
effects. Start the PC capture listener first. This intentionally changes the
older diagnostic behavior, which opened the real printer before cancelling.
These diagnostics exercise the
resident public print API, SD spool and network worker from the shell, not the
PDF Maker button or a native app task. They are bounded to 30 seconds and reclaim
the service afterward. Run PRINT only with authorization to print. Never interpret
network completion as proof that paper emerged or the page looked correct.

The two print commands and named native tests exist solely in restricted
validation images. No keyboard emulation, arbitrary paths or general command
execution is provided. See `proofs/UNATTENDED_HARDWARE_2026-11-16.md` for evidence.

`CLOCK` is also restricted to printing/combined validation images. It temporarily
checks several UTC display offsets and an invalid offset against the resident
clock, verifies UTC progression and source flags, and restores the original
offset on success or failure. It writes neither UTC nor saved settings and
returns an error if time is unknown. It does not simulate an incoming NTP packet;
queued-update behavior is tested against the real firmware code on the host.

`WIFI_RECOVER` deliberately disconnects **only the Pico's Wi-Fi** and requires
the background maintenance task to reconnect and receive fresh NTP within
60 seconds. It runs through the ordinary app-task handoff, so the shell is not
polling networking for it. The bounded diagnostic refreshes its watchdog; the
maintenance task never does. Run only with no print/copy job active.

`TRANSPORT` uses a controlled PC listener, not saved printer profiles. Write the
PC's private IPv4 address plus newline to
`/shared/usb-transfer-test/network-endpoint.txt` with `usb-files.ps1`. Then run
`scripts/network-test-listener.ps1 -Address <PC-LAN-IP>` in one terminal and
`scripts/usb-test.ps1 -Port COM11 -Test TRANSPORT` in another. The listener binds
only that address on TCP 19100–19103 and closes after completion or 120 seconds.
It checks two exact 4096-byte printer-transport streams, forces a reset, withholds
reads to exercise the 15-second stall timeout, and echoes exact TCP bytes in
small fragments. No printer catalog or system network settings are changed.
The fixture uses the native app-task handoff and never accepts executable code.

`TRANSPORT_FAST` runs the same matrix with radio power saving temporarily
disabled. It records the previous mode and RSSI, then restores the previous
mode on return, including test failure. Use this only for controlled diagnosis;
it does not save a setting or change the production power policy. Overnight
normal-mode and temporary-fast-mode runs both passed, so these observations
do not establish power saving as the cause of intermittent initial timeouts.

`SHARED` is a restricted backend test, not simulated picker input. It requires
the existing 65,537-byte fixture `/shared/usb-transfer-test/roundtrip.bin`, imports
it into a newly created `unattended-<timestamp>` folder in Network Files' private
data, exports a new uniquely named copy to the test folder, and compares SHA-256.
It also checks paged directory access, path confinement, existing-file rejection
and cancellation after a partial write. Actual transfers use the network worker.
The original fixture is never overwritten. Completed copies are deliberately
retained for independent PC verification; their exact paths are logged.

`PRINT_CAPTURE` runs the actual resident print diagnostic, renderer, SD stage,
worker and TCP backend, but temporarily routes the socket to the private PC
address in `network-endpoint.txt` on fixed TCP port **19104**, never 9100. Start
`scripts/print-capture-listener.ps1 -Address <PC-LAN-IP> -OutputPath <new-file>`
first, then invoke the named USB test. The saved printer catalog and language
remain unchanged; normal transport callbacks are restored on return or failure.
The PC captures at most 64 KiB and does not forward bytes to a printer. Validate
the received document independently; transport success is not printed-page
acceptance. This command is for controlled diagnosis of error1177.

These five commands are available only in printing/combined validation images,
are refused in safe mode or with the network worker busy, and do not enable
production app capabilities. They do not replace visual UI or live SMB checks.

### Restricted automated SMB matrix

`SMB` is enabled only in the combined validation image (both printing test
dispatch and file-exchange gates must be enabled). Ordinary firmware rejects it.
It uses the existing saved profile selected by its exact, unique display name
in `/shared/usb-transfer-test/smb-profile.txt` (UTF-8, optional trailing newline).
It never logs credentials or accepts arbitrary remote paths over USB.

Before it can write, that profile's root must contain
`Automation/PICOOS-TEST.txt`, whose exact contents are `PicoOS-SMB-TEST` followed
by a newline. Prepare this only inside an authorized disposable test share.
The existing Automation directory and marker are never modified by the test.

Run `scripts/usb-test.ps1 -Port COM11 -Test SMB` with no app or transfer active.
The host allows ten minutes for this matrix, without automatic retry of a command.
It creates uniquely named private SD source files of 0, 1, 4095, 4096, 4097,
65537 and 2097153 bytes, exports each into Automation, rejects an attempted
replacement, imports each into a fresh private directory, rejects a repeated
import, then verifies source and imported SHA256 against the generated pattern.
All network operations run on the existing worker from the bounded diagnostic
app-task context. Each worker operation requests cancellation after120s; a
wedged teardown is left to watchdog recovery rather than freeing live context.
Outputs are retained for independent PC checks. Unexpected failures stop the run.
Additional cases exercise UTF-8 `±`/`⌖` filenames, the160-byte entry-name limit,
stale regular staging files, cancellation after partial writes and before
publication, and import-side staging-directory preservation. Prepare the remote
directory `Automation/.picoos-staging-directory.bin.part` with a sentinel file;
the test verifies refusal to replace that directory, and the host independently
checks its sentinel. No arbitrary directory cleanup is performed.

The interruption cases deliberately request reconnect of only the Pico Wi-Fi after
64 KiB of a new2MiB upload. It observes the link going down, fresh connection/NTP,
and checks the final/staging outcome. A completed final is imported and hashed,
never overwritten. If no final exists, the diagnostic retries exactly its own
unique filename once to verify stale-staging recovery, then imports/hashes it.
This controlled retry is test logic, not a changed production retry policy.
It repeats the disconnect during download into a fresh private directory,
requires local staging cleanup, and retries/imports/hashes the completed file.
Finally it tries one generated nonexistent username (not a wrong password on
the real account), requires a permission-denied result, and reconnects with the
unchanged saved profile to read the marker. No profile is edited or saved.
The run has a540-second overall deadline plus bounded ownership-preserving
teardown, within the host's600-second response window.

These are backend tests, not human picker/UI acceptance. Validation
firmware also logs numeric connection/enumeration results and elapsed time to
distinguish those phases without revealing saved profile fields.

After a complete passing run, independently verify the Windows test share:

```powershell
.\scripts\verify-smb-matrix.ps1 -LogPath build/smb-matrix.log `
    -ShareRoot C:\SMB_TEST -ManifestPath build/smb-matrix-hashes.json
```

This read-only check requires both interruption and authentication-recovery
passes, regenerates the expected byte pattern, hashes all nine
exports plus the recovered upload, checks exact Unicode/maximum names, and
rejects leftover staging/cancelled finals. The directory-conflict fixture uses
`KEEP.txt` containing `PicoOS preserve this directory` plus a single LF.
The verifier refuses an incomplete or failed hardware log; it does not retry,
delete evidence, alter profiles, or configure the share.
