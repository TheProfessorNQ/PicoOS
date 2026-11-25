# Anonymous SMB — 2026-11-24

## Follow-up: Test Connection used a separate path

User reports Calc still fails with -3 and suggests Wi-Fi was not waking.
Confirmed: SmbClient::test duplicated the login setup and bypassed both the
radio lease/readiness wait and the anonymous correction in connect(). The
initial fix below did not repair this separate Settings path; its pending
physical check FAILED. Same-library PC success did not prove this path worked.

Test Connection now calls the production connect() used by file browsing,
holds that session through cancellable root stat, then disconnects/releases its
radio lease on all post-connect outcomes. A failed/busy connect does not destroy
another active session. Wi-Fi readiness gets its existing 30-second bound;
SMB connection and root stat each get a 10-second bound. No timeout-only workaround.

scripts/test-smb-session.ps1 compiles the actual production connect/test bodies
against deterministic radio/protocol boundaries and real catalog validation.
PASS: wake/readiness before socket creation, anonymous versus named empty
password, root selection, readiness failure, authentication failure, allocation
failure, immediate/stat failure, non-directory root, cancellation before/after
connect and resource-busy ownership preservation. Standard everyday cross-build
and safety gates pass; resident 1,313,772 bytes, libc headroom 49,176 bytes.

Corrected UF2 SHA256:
FB8B6DB0930797C20D37F40966D87FE4F08A8DC0B1C106DFB0F9FC74B53504E1.
Installed with picotool verification. build/share-test-wifi-startup.log reports
display/keyboard/radio/storage ready, fault0/safe_mode=no, controller53540111.
Release copy: outputs/PicoOS Beta - SMB Test Wake - 2026-11-24.
Calc-side anonymous TEST CONNECTION still requires one follow-up result.

## Original change and evidence (superseded candidate)

User's open-access U-Drive / 192.168.2.250 / Projects profile exposed two issues:
validation required USER but reported Name/Server/Share, and the client always
passed a password string. In pinned libsmb2, NULL password selects anonymous
authentication; an empty string represents an ordinary empty password.

Decision: blank USER/PASSWORD/DOMAIN explicitly selects anonymous authentication.
Named accounts with empty passwords retain their distinct behavior. Reject a
secret or domain without a user rather than silently discarding credentials.
Catalog schema/ABI unchanged. Firmware and simulator show precise field errors
and label USER as optional for anonymous access. Connection failures now log
numeric callback/NTSTATUS evidence without credentials or paths.

## Verification

- calc_share_catalog_tests, calc_share_ui_tests, calc_share_view_tests: 3/3 PASS.
  Includes anonymous encode/decode, actual form/save/reload, blank-password named
  account, conflicting anonymous fields, and field-specific invalid paths.
- Simulator rebuilt. Standard everyday firmware build and USB descriptor,
  stack, flash safety, libc-lock and scratch checks pass.
- Read-only native probe using the same pinned libsmb2 connected anonymously to
  the actual share: result=0, NTSTATUS=00000000; root stat result=0, type=1.
  No Windows/server security, credentials, firewall or share configuration changed.
- PicoOS installed via picotool load with verification/execution options.
  Startup log build/share-anonymous-startup.log: display/keyboard/radio/storage
  ready; boot_fault=0, safe_mode=no, controller53540111 unchanged.
  Screenshot build/share-anonymous-after-update.png confirms normal launcher.
- Physical Calc anonymous TEST CONNECTION remains PENDING. Original -3 is a
  generic I/O error, not standalone proof of an authentication cause.

## Installed identity

- Standard Pico 2 W everyday beta, ABI0.28/layout4, 1.5 MiB reservation.
- UF2 SHA256: 6358B4EAFF72D811197AE3DD504A487514DCF8017B2F68F6405BE4DC52BB064E.
- Resident 1,313,900 bytes; libc headroom 49,176 bytes.
- outputs/PicoOS Beta - Anonymous SMB - 2026-11-24.
- Prior known baseline preserved in build/share-anonymous-baseline.
- No controller flash, app retransmission, saved-profile edits or broad retests.

Next: edit U-Drive, clear USER/PASSWORD/DOMAIN, save and TEST CONNECTION. Preserve
Name/Server/Share/Root. Expect SMB SHARE IS READY; retain failure details if not.
