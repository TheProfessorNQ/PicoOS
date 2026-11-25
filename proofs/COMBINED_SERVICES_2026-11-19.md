# Combined printing and SMB acceptance — 2026-11-19

Follow-up2026-11-20: the failures below are superseded by bounded raw directory
enumeration/continuation, a passing complete matrix and enabled everyday
firmware. Preserve this original failure record; see
[the follow-up](SMB_BOUNDED_2026-11-20.md).

Status: **partial pass; blocked by an actual SMB directory-enumeration crash.**
Standard Pico 2 W in the user's PicoCalc, factory keyboard, COM11. User
authorized unattended tests while soldering the still-disconnected W5500.
No accessory or Bluetooth activation, STM32 write, physical printer submission,
or production gate change was performed.

## Build and deployment

Used the existing combined validation mode (printing and file exchange enabled,
pin mutations disabled). No tracked firmware/application source was changed.
The current storage admission table plus the two network diagnostics produced
1,116,356 resident bytes, exceeding the unchanged 1,114,112 engineering limit
by 2,244 bytes. That image was not installed.

A task-local 13-entry exact-package table keeps the diagnostic packages and
Calculator's current root/placement entries. This smaller combined image passes
the normal build, stack and flash-safety checks: resident BIN 1,113,972 bytes,
initial libc headroom 50,800 bytes. Only 140 bytes remain below the engineering
budget. It is a restricted diagnostic image, not an everyday release candidate.
It does not include USB remote keys/screenshots. All installed diagnostic package
hashes were checked against their locally built copies before testing.

UF2 SHA256:
`82FF02868877D6825965194E3B3EBA3370E768525C4E09BD0ADA7D5E9A240E17`.
Full 4 MiB readback before/after deployment preserves bytes from offset
0x120000 onward, including Calculator Slot 2:
`ED883C64F60156FAD4DF0BC4436D9C87B4EF1E145EE7FA3CF87547BFC0ED304F`.
Startup reports display/keyboard/radio/SD ready, both network services enabled,
boot_fault=0 and safe_mode=no. Existing Wi-Fi profile reconnects; no credentials
or saved share fields were edited. Protected Wi-Fi/share configuration is not
readable through PFT; an attempted protected Stat was rejected as expected.

## Passed checks

- CLOCK, native Files Check, native Resource Check, and worker-driven Shared
  import/export pass before SMB. Shared verifies 65,537 bytes, confinement,
  existing-file preservation and partial cancellation cleanup.
- PRINT_CAPTURE sends 16,644 bytes to the PC at 192.168.2.6:19104. It is an
  exact match to the previously accepted reference PDF, SHA256
  `1B462EB57FB143CD860D67337D1ED19DCB11A63D066143D422331B2C97F61ADF`.
- SMB rejects a synthetic account, reconnects using the saved PC TEST account,
  and completes eight export/import/conflict cases: 0, 1, 4095, 4096, 4097,
  65,537, 2,097,153 and 257 bytes. The last filename includes ± and ⌖.
  The large upload takes 11.379 s, download 14.886 s. Independent server-side
  hashes verify all eight completed cases. **These do not make the matrix pass.**
- After recovery, the controlled TRANSPORT matrix passes exact byte streams,
  a peer reset, a stalled receiver timeout, a subsequent transfer and fragmented
  TCP echo. Both host and device report success. First exact transfer takes
  17.329 s; retry takes 181 ms. Retain this latency observation alongside the
  unresolved intermittent TCP delay; no cause is established.
- Post-recovery PRINT_CAPTURE matches the same reference hash. PRINT_CANCEL
  completes with zero bytes sent, using the PC endpoint override. Files,
  resources and Shared checks pass again.
- WIFI_RECOVER observes an outage and reconnects with fresh NTP in 7.548 s;
  CLOCK passes afterward. Printer catalog SHA256 is unchanged:
  `E83D98A2B2BC0A4BDEF0E040BFCD1F23331553B25E41D10F7BE62A8D36FD961C`.
- Post-recovery resource sample: shell stack low-water free 6,160 bytes,
  RTOS heap free/minimum 15,696, network-worker stack free 7,056, keyboard
  2,744, maintenance 2,688. These are RTOS measurements, not libc-heap evidence
  at the point of the SMB failure.

## Failure and investigation

The SMB matrix emits `*** PANIC ***` immediately after
`smb phase=enumerate begin offset=0`, while checking the Unicode filename.
The serial client loses the connection. The Calc recovers to the shell but
blocks subsequent named tests; the diagnostic gate is consistent with safe
mode, although the immediate post-crash startup record was missed. Explicit
BOOTSEL-to-application restart produces boot_fault=0/safe_mode=no and permits
the independent tests above. A direct application reboot command alone did not
clear the observed block. No automatic SMB retry was issued.

At failure the existing Automation test folder contains 86 entries (85 files),
3,921 UTF-8 name bytes. No existing test evidence was removed to shrink it.
Run prefix: `smb-auto-000000000502ff3a`.

Source inspection finds an important unbounded layer: `SmbClient::list` uses
`smb2_opendir_async`. Pinned libsmb2's `decode_dirents` allocates and retains
every directory entry/name before its completion callback. PicoOS's bounded
sorted-page selection runs only afterward. The upstream ordinary directory
response limit is 0xffff bytes. Pico SDK's default allocation wrapper panics
on allocation failure. This is a strong memory-pressure hypothesis and a
boundedness defect, **not a captured proof that this panic was out-of-memory**:
the specific panic text/PC is unavailable.

The ninth long-name case, subsequent cancellation/staging checks and deliberate
upload/download link-loss matrix were not reached on this image. Preserve the
partial result; the existing full-matrix verifier must reject it.

## Next implementation and acceptance

1. Replace cached-all-entry directory opening with bounded SMB directory reads;
   preserve global sorting/paging, root confinement, Unicode and reserved-name
   filtering. Bound response size, memory, elapsed time and cancellation, with
   deterministic close/disconnect on errors. Do not merely delete old test files
   or increase the RAM allowance to conceal the failure.
2. Add actual-adapter regressions for multi-response/large directories and
   allocation/cancellation failures. Review panic diagnostics and error returns
   without globally disabling safety checks as an unexplained workaround.
3. Re-run the unchanged populated-folder SMB matrix, then printing/Shared
   coexistence and runtime margins. Combined GUI/native-app checks remain
   separate: this build has no remote UI and the PDF named-test dispatch still
   references the old `/apps/PicoOS/pdf-maker.capp` path despite the package
   living under Diagnostics. Correct that test route before claiming native
   PDF creation acceptance on this exact image.
4. Address combined everyday-package/remote-test flash footprint with measured
   changes, preserving app-flash geometry and existing limits. Do not distribute
   the over-budget image or imply the reduced diagnostic table is a release.

Evidence: `build/combined-services-20261119/` contains the plan, table, build
logs, flash backups/readbacks, serial results, PC captures and partial server
hash manifest. Restoration of the pre-session remote storage image is recorded
separately below once verified. No new paper inspection is required for these
PC-only captures. Human flicker, physical power loss and other NAS acceptance
are not inferred from them.

## Final state

Original remote storage firmware38F321E8 is restored. Full4MiB readback
confirms the same ED883C64...0ED304F app-area hash before/after restoration.
Startup has display/keyboard/radio/SD ready, boot_fault=0 and safe_mode=no;
actual LCD capture shows the root launcher. Settings sequence209 is unchanged.
Original printer catalog, test endpoint and SMB selector bytes are preserved.
All serial clients and controlled listeners are closed. No new kit was published.
All ordinary packages/paths remain installed; only newly generated diagnostic
files remain as evidence. No W5500 or other expansion pins were driven.
The next work is software investigation/fix of bounded SMB enumeration, not a
request for another human retry of the crashing matrix.
