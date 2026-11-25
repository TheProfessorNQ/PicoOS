# Bounded SMB directory enumeration

2026-11-20 implementation follow-up to
[the combined-service failure](../proofs/COMBINED_SERVICES_2026-11-19.md).
Host tests and the standard combined cross-build gates pass. The initial bounded
retry timed out during paging; the continuation fix below passes the complete
physical matrix, including independent server-side verification. Everyday
F959C76A is installed/promoted with SMB and printing enabled; native picker
export/import and reference print capture pass on that final image.
See [physical evidence](../proofs/SMB_BOUNDED_2026-11-20.md).

The previous `smb2_opendir_async` interface cached every entry and name before
PicoOS applied its bounded sorted-page selector. The new adapter uses raw SMB2
CREATE, QUERY_DIRECTORY and CLOSE operations. Each query requests at most
4096 bytes. The callback decodes borrowed FILE_ID_FULL_DIRECTORY_INFORMATION
bytes immediately, without allocating individual names or retaining the reply.
The pinned libsmb2 transport still owns its protocol buffers and session memory;
this is not a claim of a completely allocation-free network stack or a bound on
all malformed peer traffic beneath the adapter.

Little-endian fields, record lengths/next offsets and UTF-16 surrogate pairs are
validated before use. UTF-8 output is bounded to the existing 160-byte filename
contract. Longer names are skipped without truncation; dot entries, embedded NUL,
separators and reparse points are not exposed. Existing staging-name filtering,
directories-only requests and rooted path validation remain in SmbClient.

Directory sorting remains directories-first, then ordinal UTF-8. A bounded
continuation retains one last entry, its next offset and the exact relative
path/filter within the current SMB session. Sequential pages require one scan;
offset zero refreshes, while backward/random pages rebuild their sorted prefix.
Path/filter changes, disconnects, write/create/rename/remove attempts and failed
pages invalidate continuation. No all-name cache or borrowed pointer is kept.
Each scan opens and closes its own server handle. The whole listing has one ten-second deadline and
cancellation checks, plus a 4096-batch per-scan guard against endless responses.
Very large/slow or changing directories can time out; the operation returns an
error rather than an incomplete apparently successful page. This does not provide
a directory snapshot while other clients are modifying it. Forward continuation
follows the last sorted name; new names inserted before that boundary appear
after a refresh, rather than being silently mixed into the earlier pages.

Failure with an outstanding request destroys the SMB session while its callback
state is still alive. It also abandons the server directory handle. Success sends
CLOSE and waits for completion. Caller page count/more are reset on failures.
An allocation failure reported by libsmb2 is handled, but the Pico SDK's existing
global panic-on-allocation-failure policy has not been disabled.

The actual raw adapter is exercised by `calc_smb_directory_tests`, using pinned
libsmb2 headers and a fake PDU transport. It verifies 260 reverse-ordered entries
over multiple batches and later globally sorted pages, directories-first order,
Unicode including surrogate pairs, maximum/oversize names, malformed responses,
allocation failures at open/query/close, cancellation and timeout cleanup.
Logs: `build/smb-bounded-host-build.log`, `build/smb-bounded-host-test.log`.
The target is available when the existing pinned libsmb2 checkout is installed;
it adds no downloaded dependency.

SMB client translation is compiled for size (`-Os`), appropriate for this
network-paced adapter. No application ABI, flash partition, dependency version,
saved credential or user-file format changes. The final everyday build is
1,156,628 bytes with49,856 bytes initial libc headroom; its two row buffers use
checked lower scratch SRAM regions. The passing combined test build is
1,152,476 bytes. After the user's explicit authorization of further
OS flash allocation, the engineering check is 1,163,264 bytes (1136 KiB), leaving
16 KiB below the unchanged hard journal boundary. No app-storage address moves
are required for this image. The user also permits expansion of the total OS
region beyond 1.25 MiB when needed; that is standing authorization, not limited
to the engineering reserve. The previous everyday image is backed up for the
user's BOOTP work and remains available as a backup. The enabled everyday image
is now installed, with verified preservation of app flash.

## Initial performance failure and correction

The name-roundtrip diagnostic requests one entry at a time from an increasingly
populated directory. `directory_page::read` restarts sorted selection from the
beginning on each call and rescans once per skipped window. Offset13 with a
one-entry output therefore requires up to fourteen complete directory scans.
On hardware the first thirteen pages succeeded, then offset13 reached the
ten-second deadline and returned CALC_ERROR_TIMEOUT normally. Eight transfer
cases, including 2 MiB and Unicode, had already passed. The 160-byte-name case,
cancellation and link-loss matrix sections were not reached.

The subsequent bounded cursor fixes this repeated-prefix cost. Host checks cover
260 consecutive one-entry raw SMB pages (one open/scan/close each), mixed page
sizes, backward/random offsets, refresh, path/filter/session invalidation and
failure cleanup. The same hardware matrix now passes all nine cases, including
both name lookups, cancellation/conflicts and upload/download Wi-Fi interruption
recovery. All 43 listing calls succeeded in 62–623 ms (average194 ms). Independent
PC verification confirms all nine files and recovered export, names, hashes and
staging cleanup. Existing files were preserved; deadlines were not increased.
