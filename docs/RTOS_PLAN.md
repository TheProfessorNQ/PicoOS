# FreeRTOS responsiveness and dual-core validation

Active validation is for the standard Pico 2 W only. Plus-specific checks and
revalidation are deferred until the user resumes that target (2026-11-15).
Retained dual-target descriptions/results below do not require routine Plus
builds or block standard-board acceptance.

Both firmware targets run the SMP FreeRTOS port. The shell owns the display and
native launch. Native packages run one at a time on a FreeRTOS task backed by
their validated application-arena stack. The app and waiting shell share core
0 so the shell can delete the completed task before clearing its arena.
FreeRTOS can schedule other work concurrently. There is one shared, 8 KiB
network worker which sleeps between jobs and one stock-keyboard sampling task.
Configured Wi-Fi also has a 3 KiB maintenance task, polling every 250 ms. It
owns reconnection and queued SNTP updates while apps or shell operations run;
it performs no SD access and never feeds the foreground watchdog. Wall-clock
reads/updates share a mutex. Failed joins time out at 30 seconds; retries back
off from 2 to 30 seconds. Clock synchronization failure does not disable Wi-Fi.
For app code, the foreground and job contract is in
[APP_DEVELOPMENT.md](APP_DEVELOPMENT.md#foreground-loop-and-os-jobs) and
[APP_ABI.md](APP_ABI.md#lifecycle).

The shell task reserves 16 KiB, but permanent shell objects have static
resident storage: they must not occupy that task stack for the whole session.
The allocation journal uses a guarded 7,228-byte resident workspace with
256-byte readback chunks. Recursive identity scanning keeps package metadata
in a separate leaf call; compaction keeps directory handles/paths in its
bounded foreground-owned workspace. Printer/share managers encode directly
into their existing buffers rather than creating extra 4/6 KiB temporaries.

The scheduler heap is 48 KiB, separate from libc. Dynamic scheduler users
include the 16 KiB shell, 8 KiB network job, 3 KiB keyboard task, lwIP task,
the optional 3 KiB Wi-Fi maintenance task,
queues and control blocks. CYW43, idle and timer task stacks are static.
Printer discovery allocates one bounded scratch object from libc only during
a scan. Its mDNS and HTTP/IPP buffers share storage, with the UDP callback
detached before switching phases; TCP callbacks are detached before freeing
the object. Candidates own their strings and remain available for saving.
Allocation failure reports an error without starting discovery. SMB can use
that memory after the serialized scan finishes.

Every firmware build emits Arm stack-usage reports and checks critical frame
limits plus at least 48 KiB of initial libc headroom. These are engineering
guards, not a complete static proof of every call chain, recursion depth or
allocator peak. Earlier loose-board figures do not validate a later revision.
Current on-Calc bounded service/recovery observations are in
[2026-11-20 evidence](../proofs/OS_READINESS_2026-11-20.md); reopen only the
affected workload after a relevant change. Historical review:
[2026-11-15 inspection](../proofs/PROJECT_REVIEW_2026-11-15.md).

The 2026-11-20 everyday print/SMB integration places the display's 960-byte row
buffer in lower SCRATCH_X and the USB screenshot's separate 960-byte row buffer
in lower SCRATCH_Y. These are internal SRAM banks, not flash or PSRAM. The SDK
startup copy table initializes both; their reserved upper-half 2 KiB SDK stacks
are unchanged. `firmware.ps1` checks each scratch end against the corresponding
stack bottom and fails on overlap. Each currently leaves1088 bytes before that
stack. This frees1920 bytes in general SRAM without reducing transfer chunks,
task stacks or changing display/DMA behavior. Everyday initial libc headroom is
49,628 bytes after the runtime-observation update; the build-time48 KiB floor
remains enforced.

Runtime `libc_memory` reports are now separate from FreeRTOS heap reports.
They include allocator arena/used/free bytes, memory not yet claimed by libc,
and the minimum available total observed by snapshots. Snapshots occur every
30 seconds in the shell and after network-worker operations. They are not a
continuous allocation peak, largest-free-block guarantee or UI latency test.
The SDK's outer allocation mutex is unchanged; resident recursive newlib lock
hooks protect both allocator operations and `mallinfo` on both cores. The
linked-image check in `check-libc-memory.ps1` verifies these hooks are actually
called by malloc/free/realloc/mallinfo. No allocation or logging occurs while
the snapshot holds the lock. Initial linker space and RTOS free heap are
different quantities; neither substitutes for these runtime observations.

The table below retains the original validation design. Completed native,
keyboard, display, SMB and printing checkpoints are summarized in the current
`FIRMWARE_READINESS.md`; its remaining gates supersede historical imperatives
below. Do not re-run those completed tests solely because this design table
describes the original procedure.

| Work | Implementation | Physical acceptance |
|---|---|---|
| Wi-Fi maintenance | Separate 250 ms task, bounded joins/backoff, SNTP restart, serialized clock access; no background watchdog refresh. | Corrected restricted app-task disconnect/reconnect/NTP tests pass on actual PicoCalc. Controlled TCP/printer reset, stall and retry also pass; this does not prove every AP/DHCP failure or a sustained router outage. See `../proofs/NETWORK_RECOVERY_2026-11-17.md`. |
| Native launch | FreeRTOS manages each invocation's process stack and limit. Fault entry selects the interrupted exception frame and a per-core emergency stack. | The bare-board `APP_STACK` probe passed on standard Pico 2 W on 2026-11-14. Run it on Plus, then verify SRAM and XIP launch, app callbacks and return with Wi-Fi active, F10, controlled faults, and cache recovery on each target. |
| SMB | Settings test, connection and folder reads, copy preflight, and the transfer pump run on the worker. Foreground supplies copied status and retains the picker. | Exercise a working and unreachable host, bad credentials, long directory lists, SD and SMB transfers, cancellation, conflicts, and reconnection. Some blocking library calls in the copy path finish before cancellation can complete. Measure that delay, including DNS and link loss. |
| SD | FatFs serializes each volume and rejects conflicting access to open objects. Long-filename scratch is per caller. App handle and recoverable replacement operations share a mutex. Mount stays under shell ownership. | Test foreground file I/O alongside background copies and printing. Verify that busy operations recover, open-file rename/remove is rejected, and transfers clean staging after faults or card removal. |
| Diagnostics | USB reports minimum unused task stacks and FreeRTOS heap plus maximum key sample-to-dispatch completion in each 30-second window. Zero worker stack means the task may be absent. | Record idle, scrolling, game, SMB, and printing measurements. Also verify libc allocation headroom during real SMB operations. The 48 KiB scheduler heap excludes libc, lwIP pools, and statically allocated system stacks. |
| Display | SPI1 uses DMA for large solid fills with a blocking SPI fallback. Opaque text batches each glyph into one window and transparent glyphs merge adjacent pixels. Within a launcher page the old and new selection cells are redrawn. | Compare pixels, edge clipping, navigation and held-key latency across DMA and fallback. Check these while Wi-Fi and SD are active. Use a full-page transition and a fast game as separate timing cases. |
| Printing | Discovery and the submitted spool pump use the worker. The shell persists discovery results and the app builds the document before submission. | Verify saved/default profiles, scan cancellation during discovery and probes, acknowledged spooling, job cancel, and retry. |
| Keyboard | Stock I2C sampling writes a bounded raw-event queue while the shell/app owns normalization. A mutex spans each complete controller transaction, including battery/backlight requests. | Check stock event order, repeat, sticky modifiers, queue backlog, F10, and editing-only Backspace. Test release under a long redraw. A future interrupt belongs to the custom controller bring-up. |

Everyday file-exchange and printing are enabled after combined acceptance.
The historical scheduler-only probe is separate from everyday admission;
do not repeat it without an affected change. Its standard-board command is
`scripts/smb-firmware-proof.ps1 -Target pico2w -BareRuntimeLab`.
Its USB serial output reports `APP_STACK` after repeated
task delays on the app stack and reports resources until its BOOTSEL timeout.
The lab uses a firmware fixture and requires no SD card or network credentials.
Capture USB serial from startup because `READY` and `APP_STACK` are printed
once. For the standard-board run, a lab-only build used a 12-second Pico SDK
USB connection wait (`PICO_STDIO_USB_CONNECT_WAIT_TIMEOUT_MS=12000`, set in
the C compiler flags) so the serial reader could reconnect before either line.
`APP_STACK|PASS` confirms that the fixture ran on the app-arena stack, kept
its pointer and limit across repeated scheduler delays, and returned with the
shell's stack limit restored. Actual package loading still needs a PicoCalc.
