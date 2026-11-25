# PicoOS Network File Import and Export

**Current activation (2026-11-20):** enabled in everydayF959C76A alongside
printing, Wi-Fi and W5500 support. Bounded raw SMB directory enumeration and
sequential continuation replace the cached-all-name path. Full current-device
matrix and final everyday native picker export/import pass with independent
hashes. Older gated-status text below is historical. See
[current proof](../proofs/SMB_BOUNDED_2026-11-20.md).

Status: **Provisional export ABI 0.9, import ABI 0.19, both simulator paths,
saved-share Settings UI, the resident SMB session boundary, and the common
atomic transfer engine and device picker/API integration are implemented.
Basic physical Shared-picker acceptance passes; live SMB validation is partially
complete on the standard PicoCalc. An isolated Windows share and dedicated
account are prepared for the standard PicoCalc; credentialed PC read/write/
rename/delete checks and the actual Calc's TEST CONNECTION pass, including
saved-profile reconnection after restart. File Shares incremental navigation/
connection-status redraw also passes physical review. The first picker-driven
16-byte live SMB export/import passes, with independent matching server and SD
hashes. Nested navigation and65,537-byte import also pass independent hash
verification, as does a zero-byte import. Paging exposed reversed device entry
order; global ascending sorting is implemented/host-tested, user confirms the
corrected ordering, and repeated empty import passes independent verification.
A 2,097,153-byte import completes in 18.216 seconds and matches the source SHA256
after independent USB download. The corrected diagnostic services input during
long transfers; earlier intermittent SMB timeouts remain unexplained. Escape
cancellation during a live import also passes: normal app return, incomplete
file removed, server source hash unchanged. F10 cancellation also removes the
partial file, and a subsequent 2 MiB import completes with the expected hash.
A spaced-name 4,097-byte import also passes independent host hash verification.
Two saved profiles on the test server, one rooted at Browse/Nested, pass
switching from export to import, direct rooted listing with no parent row,
Backspace no-op, and independently hash-verified 65,537-byte import.
Both profiles survive restart; Shared export followed by rooted SMB import
also passes with independently verified file hashes. Idle Pico Wi-Fi recovery
after SMB use passes; a subsequent rooted SMB export and switch back to Shared
import also pass with verified hashes. The subsequent automated matrix passes
all nine size/name cases through2MiB, exact Unicode and160-byte names, existing
final/staging conflicts, both cancellation points, and Wi-Fi loss during uploads
and downloads followed by completed hash-verified recovery. An invalid synthetic
account is denied and the saved account reconnects. A discovered stale-handle
recovery bug was corrected with explicit zero-linger SMB teardown; fatal
transport errors stop further requests on the dead session. Original intermittent
connection delays/timeouts remain unexplained and are reported as bounded errors.
These results are for this Windows SMB server; they do not establish every NAS,
power-loss, physical SD-removal or simultaneous-device scenario.
See `../proofs/SMB_PICOCALC_2026-11-17.md`.**

The restricted `SHARED` hardware diagnostic now passes on the standard PicoCalc:
paged enumeration, path confinement, worker-driven 65,537-byte import/export,
existing-file rejection and partial-write cancellation cleanup. Independent USB
downloads match the original SHA256. This uses the real internal coordinator
and SD providers, not the modal picker or SMB transport. See
`../proofs/NETWORK_RECOVERY_2026-11-17.md` and `USB_FILE_TRANSFER.md`.

## Purpose

Some PicoOS applications need to exchange completed files through the SD card
or a network share. These are deliberately narrow **export and import
services**, not mounted filesystems and not a general application networking
API. The first OS-owned picker level contains **Shared** (the public SD
`/shared` directory) followed by as many as eight saved SMB profiles.

An application first creates a complete file in its ordinary identity-owned SD
directory through `CalcFilesApi`. It then asks PicoOS to upload that local file.
PicoOS presents an OS-owned text directory picker rooted in the selected
provider so the user can navigate to the destination folder. PicoOS owns the
SD or SMB provider, Wi-Fi, credentials, timeouts, retries, buffering, and
cleanup. Applications never receive a provider root, server socket, SMB
session, password, or unrestricted path. Only the selected SMB profile is
connected for an operation; saved profiles are not persistent simultaneous
mounts.

For import, an application supplies only an existing folder in its own private
SD directory. PicoOS presents an OS-owned browser of directories and regular
files beneath the selected Shared or SMB root. Once the user selects a file, PicoOS
downloads it to a temporary local name, flushes it, atomically publishes it
under the remote basename, and returns that local relative path to the app.

## Version 0 behavior

- PicoOS is an SMB client. It does not host an SMB share.
- Support targets SMB2/SMB3 only. SMB1 is out of scope.
- `/shared` is the public user/app exchange directory on the SD card. Internal
  structured shared-record storage is separate at `/picoos/records`.
- The source must be a regular file in the calling application's private data
  directory. Shared records and arbitrary SD paths are not export sources.
- The application supplies the local relative path and a bounded proposed
  filename. It does not choose an invisible fixed destination on the user's
  behalf.
- The selected provider and, for SMB, its server, share, account, and optional
  starting/root directory are shell-owned. The user navigates directories
  beneath that root in a compact text list and explicitly confirms
  **Export here**.
- The picker enumerates directories for navigation. It may display a matching
  existing filename to explain a conflict, but it is not a general remote file
  manager and does not open remote files.
- Device SD/SMB pages match the simulator's order: directories first, then
  ordinal UTF-8 filename order (case-sensitive, not locale/natural-number sort).
  Ordering covers the entire directory, not each page separately. Device page
  selection uses the caller's bounded page plus one boundary entry, rescanning
  earlier windows for later offsets instead of adding an unbounded filename
  index. Later pages therefore cost additional enumeration work. This does not
  change libsmb2's own directory buffering. SMB sorting observes cancellation
  and a 10-second processing deadline.
- One foreground export job may exist at a time initially.
- Destination selection is an OS-owned modal interaction during `request`.
  After confirmation, transfer is nonblocking from the application's
  perspective: the app polls status/progress, may cancel, and releases the
  terminal result.
- A job is cancelled and its resources are reclaimed when the foreground app
  exits or faults. Background jobs may be considered later.
- The local source file is never removed automatically. A failed or interrupted
  transfer therefore leaves the complete local copy available for retry.
- PicoOS uploads to a temporary remote name and renames it only after the
  complete file is acknowledged, when the server supports the required rename
  semantics. An incomplete transfer must not masquerade as the final file.
- Existing destination files are not replaced by default. A future explicit
  replace flag may request replacement; it must never be implicit.
- Apps receive portable result/progress information, not transport-specific SMB
  handles or library error structures.
- Import exposes directories and regular files only through the OS picker. It
  does not reveal the selected remote path to the app.
- Import never replaces an existing local file implicitly and never modifies or
  removes the remote source.
- A failed, cancelled, or interrupted import removes its incomplete local
  temporary file. Only a completed download appears at the reported local path.

## Application contract (provisional ABI 0.9)

`CalcNetworkExportApi` expresses four operations:

1. Request export of a closed local file with a proposed destination filename;
   PicoOS obtains the destination directory through its own picker.
2. Query state, bytes transferred, total bytes, and final `CalcResult`.
3. Cancel an active job.
4. Release a completed, failed, or cancelled job.

The service uses `CALC_CAPABILITY_NETWORK`, a nonzero opaque
`CalcNetworkExportHandle`, and fixed numeric states for connecting,
transferring, publishing, completed, failed, and cancelled. `request` owns the
modal destination-picker interaction; after confirmation, transfer progress is
nonblocking and advances through `status` polling. A status query itself returns
`CALC_OK` when it successfully describes a failed job; the terminal failure is
in `CalcNetworkExportStatus.result`. A terminal handle must be released. The
existing network pointer has become only this narrow export table, not a general
socket API.

## Application import contract (provisional ABI 0.19)

`CalcNetworkImportApi` mirrors the four-operation lifecycle:

1. Request import into an existing relative directory in the calling app's
   private data root; PicoOS obtains the remote file through its own picker.
2. Query state, byte progress, terminal result, and final local relative path.
3. Cancel an active download.
4. Release a terminal job.

The service has its own `CALC_CAPABILITY_NETWORK_IMPORT` bit and opaque handle.
The local path is bounded to the private-file path limit and remains valid in
status until release. Existing destinations fail with
`CALC_ERROR_ALREADY_EXISTS`. Apps never receive an SMB handle, credential,
server/share name, or remote path.

The simulator advertises both capabilities and maps them to confined public
Shared and simulated-SMB directories. Interactive runs render the provider and
folder/file pickers. Headless conformance selects the default saved SMB profile
(or Shared when no profile exists), then selects deterministically. The same
`.capp` source cross-builds for the device. Every ordinary device image now
contains the `/shared` and SMB providers plus the two API implementations, but
one explicit production activation gate keeps both tables null and both
capabilities clear until the physical acceptance matrix passes. Applications
can therefore be compiled and tested now while still being required to handle
the features being unavailable on current production images.

## Configuration and credentials

Wi-Fi and SMB destination settings belong to PicoOS, not individual apps. A
CRC-protected atomic catalog at `/picoos/shares.pshr` stores up to eight named
profiles, one optional default, and each profile's bounded server, share,
account, domain, password, and root. The initial configuration extends
`/picoos/wifi.cfg` with bounded optional
`smb_server`, `smb_share`, `smb_user`, `smb_password`, `smb_domain`, and
root-relative `smb_root` fields. Server/share/user are required as a group;
omitting all SMB fields disables the feature. On boot, this legacy single
entry seeds an empty catalog; it does not limit the catalog to one profile.
The catalog, host/device stores, simulator location picker, and allocation-free
Settings add/edit/default/test/remove screen are implemented. The simulator's
test action activates the selected confined provider. The ordinary device image
contains the real connect/root-open implementation but reports SMB testing as
unavailable until the file-exchange activation gate is opened.

The PicoCalc has no secure credential store assumed by this design. If an SMB
password is stored on removable media, documentation and UI must say plainly
that it is recoverable by anyone with the card or device. Use a dedicated NAS
or Windows account restricted to the export directory; never recommend a broad
administrator account.

Regular filenames beginning `.picoos-` and ending `.part` are reserved for
incomplete PicoOS exchange artifacts. Import enumeration hides those regular
files on Shared, SMB, and simulator providers, and a matching stale file may be
removed only when starting the exact publication that owns its final name.
Directories are never treated as staging artifacts even if their spelling
matches; a collision with such a directory fails closed. Users and apps should
not create ordinary files in this reserved namespace.

## Implementation route

1. **Complete:** build a host-tested export-job state machine and path policy
   without changing the application ABI.
2. **Complete:** add a simulator backend and text folder-picker model rooted in an explicitly
   configured host export directory. Test bounded navigation, traversal
   rejection, conflicts, cancellation, short writes, source preservation,
   temporary-name cleanup, and final rename.
3. **Complete:** cross-build a resident SMB2/SMB3 client proof using pinned dependencies,
   including directory enumeration, transactional upload, and remote file read.
   Measure resident flash, internal SRAM, transfer buffers, and behavior on both
   standard and Plus targets. The standard Pico 2 W remains the portability
   baseline; Plus PSRAM may be an optional internal optimization.
4. **Complete:** append the provisional narrow export service as ABI 0.9, add
   the allocation-free C++ convenience wrapper, simulator implementation, and
   separately compiled conformance app. C apps use the C table directly.
5. **Implementation complete in ordinary firmware behind the activation gate:** provide the public `/shared` root, an atomic
   eight-profile catalog, device/host stores, one-at-a-time provider selection,
   the simulator location picker, and the Settings add/edit/default/test/remove
   UI. The resident session boundary now implements signed SMB2/3 connect,
   confined enumeration, stat, create/read/write/flush/close, rename, remove,
   and disconnect. A fixed-memory 4 KiB copy engine joins FatFs and SMB
   endpoints with no-overwrite atomic publication and cancellation/failure
   cleanup. The device modal pickers, ABI tables, progress polling, cancellation,
   release, early app-private path checks, and foreground-exit reclamation are
   integrated. Keep the production capability absent until its physical
   gates pass and keep it unavailable when Wi-Fi or a valid destination is absent.
6. Validate authentication, signing/encryption policy, interruption, reconnect,
   large-file behavior, and remote filename handling on the user's physical
   PicoCalc before calling the feature ready.
7. **Complete on host:** append the matching narrow import service as ABI 0.19,
   including a file picker, private destination confinement, temporary local
   staging, no-overwrite publication, cleanup, and a C++ wrapper. Device
   integration and the physical checks in steps 5–6 remain shared by both
   directions.

The selected route is security-fixed `libsmb2` 6.3 over lwIP sockets and
FreeRTOS 11.3.2. Both exact commits and the RP2350 community port commit are
pinned in `dependencies.lock.json`. The alternative would require PicoOS to
write and maintain an SMB2/SMB3 protocol adapter directly over raw lwIP; that
would reduce scheduler overhead but create a much larger security and server-
compatibility burden than this personal project can safely own.

A future WIZnet W5500 SPI accessory may provide a wired Ethernet transport.
ABI 0.12's bounded diagnostic TCP client stream does not alter this export
workflow: export apps still submit a completed private file to
`CalcNetworkExportApi`. PicoOS owns the W5500 SPI driver, link/network
configuration, hardware sockets, and cleanup; the stream API exposes only an
opaque foreground handle, not controller ownership. Whether `libsmb2` can be
adapted cleanly to that socket model, and its resulting SRAM/flash/throughput
budget, must be proven separately; the existing Wi-Fi/FreeRTOS/lwIP route
remains the selected production-integration candidate until that evidence
exists. See `ACCESSORY_IO.md` and `TCP_TERMINAL.md`.

The isolated MinSizeRel proof links connect, directory enumeration,
create/write/flush/close, rename, reopen/read/close, unlink, and disconnect for both supported
boards. Standard/Plus payloads are 215,748/215,796 bytes and BSS is
160,128/160,136 bytes, including a conservative 96 KiB FreeRTOS heap and 24 KiB
lwIP heap. Both fit the enforced 320 KiB resident SRAM boundary. These are
standalone transport totals, not direct additions to the resident shell, which
already contains Pico SDK, CYW43, and lwIP code.

PicoOS production firmware now runs the complete shell loop as a FreeRTOS task,
selects `NO_SYS=0` socket-mode lwIP, and retains every SMB
operation needed by import and export. With the resident eight-profile share
catalog, Settings controller, session boundary, `/shared` provider, modal
picker/API integration, and endpoint adapters included, the current
standard/Plus Release builds fit the 1,088 KiB firmware engineering budget
and 320 KiB resident-SRAM boundary. Current measurements are recorded in
`PROJECT_TRACKER.md` and the dated review proofs. This is the ordinary firmware
configuration.

That combined proof establishes compile/link and static-budget feasibility only.
The scheduler originally reserved 96 KiB. It now uses a 48 KiB FreeRTOS heap
and separate static system stacks. The figures in `RTOS_PLAN.md` distinguish
the scheduler heap, lwIP pools, and libc allocations used by libsmb2. Hardware
will supply stack high-water and peak-heap measurements. The proof does not claim an
authenticated network session, cancellation during a live socket operation, or
physical-radio behavior.

The production scheduler build enables FreeRTOS stack-overflow and
allocation-failure hooks and prints the shell task's stack high-water mark,
current free heap, and minimum-ever free heap every 30 seconds. The reporting
path cross-builds. A recoverable bare-Pico runtime-lab variant was physically
run on a standard Pico 2 W: after startup it stabilized at 7,656 stack bytes
free, 77,200 heap bytes free, and 77,120 minimum-ever heap bytes, then retained
USB control. These figures validate the scheduler/radio resource scaffold only;
they are not a PicoCalc, SD, authenticated SMB, or transfer result. The full
PicoCalc shell image did not enumerate USB on the bare board because it follows
PicoCalc-only peripheral startup, so it supplied no runtime SMB evidence and
was replaced with the recoverable lab image.

The reusable folder-picker model uses no dynamic allocation. It presents an
explicit **Export here** row, child-directory rows, `..` only below the
configured root, and bounded previous/next pages. Escape moves to the parent and
can never cross the root; Escape at the root cancels. SMB enumeration remains a
provider operation, so the model never receives credentials or an unrestricted
server path. The model and simulator provider are host-tested; simulator and
device screens are implemented, with device directories visibly suffixed by
`/`. The device API route validates the app's private source/destination before
presenting a modal, then reclaims every active provider when the foreground app
exits. Physical PicoCalc UI review and a live SMB-backed transfer remain pending.

`libsmb2` is LGPL-2.1-or-later and FreeRTOS Kernel is MIT. This does not select
a license for the private PicoOS source tree, but their redistribution terms
must be honored if firmware containing them is shared publicly.

## Physical acceptance checklist

2026-11-17 visual test found that selecting Shared returned INVALID_ARGUMENT:
the SD provider rejected the empty relative path used for the picker root.
The provider now permits that path for enumeration and metadata only; root
file opens/removal/rename and traversal remain rejected. A host regression uses
the actual provider and FolderPicker, and the restricted SHARED diagnostic
now begins with root enumeration before its subfolder transfer checks.
The resident location/export/import pickers also repaint only old/new selection
rows; full painting is reserved for page/folder transitions. These are OS-owned
screens, so the fix applies to every app using the public exchange APIs.
The user confirms on corrected hardware that Shared opens, selection no longer
flickers across the whole screen, and Backspace keeps the picker open. The
picker-driven 16-byte export/import also passes: USB records app=0 and both
files have identical SHA-256 and expected content. See
`../proofs/SHARED_PICKER_2026-11-17.md`. The broader SMB matrix remains pending.

Do not unlock the production capability from a cross-build alone. On the
user's PicoCalc, use `scripts/stage2-kit.ps1 -Feature file-exchange` after core
and recovery tests (`FEATURE_VALIDATION.md`) and a dedicated SMB account
confined to a disposable test share, then
record all of the following:

1. Confirm the Settings profile survives reboot, its Test action reaches the
   configured root, and no credential appears in logs or app-visible state.
2. Browse nested and multi-page directories on both `/shared` and SMB. Confirm
   Escape moves to the parent, Escape at the root cancels, Backspace never
   navigates, and F10 returns through normal app cleanup.
3. Export zero-byte, short, 4 KiB-boundary, multi-megabyte, maximum-name, and
   Unicode-name files. Compare byte count and SHA-256 at the destination.
4. Import the same matrix into existing private directories and compare the
   returned private path, size, and SHA-256. Neither provider path nor account
   information may reach the app.
5. Pre-create final and staging-name conflicts in each direction. Finals must
   never be replaced; only PicoOS's incomplete regular staging file may be
   reclaimed, and a staging directory must remain untouched.
6. Cancel during connect, transfer, and publication where reproducible. Remove
   Wi-Fi, reboot the NAS, remove the SD card only at a documented safe point,
   and force an app exit. The source and any pre-existing final must survive,
   handles must close, and an incomplete staging file must not be published.
7. Repeat after reconnect and reboot, alternate Shared and at least two saved
   SMB profiles, and verify only the selected profile is connected.
8. Record transfer rate, shell-task stack high-water, current/minimum heap, UI
   responsiveness, and results separately for every compute-module target
   physically tested. Wi-Fi is the selected SMB transport; W5500 is not part of
   this acceptance route.

Only after this matrix passes may the ordinary image expose either file-exchange
table. A partial pass must leave both production capability bits clear and be
recorded as evidence rather than described as readiness.

## Non-goals

- Application-controlled remote browsing or editing. Selection remains an
  OS-owned modal interaction; import yields only a completed private local copy.
- Running `.capp` code or ROM images directly from SMB.
- Presenting SMB as part of `CalcFilesApi`.
- Giving apps raw TCP sockets or SMB credentials.
- Silently deleting the local file after upload.
- Advertising the feature before physical device/network validation.
