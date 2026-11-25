# SMB transport cross-build proof

This is a build-only experiment for measuring the resident cost of the upstream
`libsmb2` Pico route. It is not PicoOS firmware, is never placed in the release
bundle, contains no real credentials, and must not be flashed as a product.

The proof deliberately links the operations needed by the accepted export and
import designs: connect, list directories, create/write/flush/close a temporary
file, rename it into place, reopen/read/close a remote file, remove a file, and
disconnect. It uses full lwIP sockets
under FreeRTOS because that is the integration supported by upstream libsmb2.

The reviewed sources are pinned by exact commit in `dependencies.lock.json` and
installed under ignored `.deps/` by `scripts/bootstrap.ps1`. Run either:

```powershell
.\scripts\smb-proof.ps1 -Target pico2w
.\scripts\smb-proof.ps1 -Target pico-plus2w
```

The 2026-11-10 MinSizeRel cross-build measurements were:

| Target | Binary payload | ELF text | ELF BSS |
|---|---:|---:|---:|
| Pico 2 W | 215,748 bytes | 219,840 bytes | 160,128 bytes |
| Pico Plus 2 W | 215,796 bytes | 219,888 bytes | 160,136 bytes |

The BSS figure includes a deliberately conservative 96 KiB FreeRTOS heap and
24 KiB lwIP heap. Both proofs link inside PicoOS's 320 KiB resident SRAM
boundary. The figures are standalone transport totals, not bytes to add
directly to PicoOS: a production integration shares Pico SDK, Wi-Fi, and lwIP
code already present in the shell. Conversely, this proof does not execute a
real SMB session, measure peak dynamic allocation, or prove cancellation on a
physical radio.

The more representative combined shell measurement is reproducible with:

```powershell
.\scripts\smb-firmware-proof.ps1 -Target pico2w
.\scripts\smb-firmware-proof.ps1 -Target pico-plus2w
```

That mode runs the existing PicoOS event loop as a FreeRTOS task, switches lwIP
to socket mode, retains the full import/export libsmb2 call surface, and keeps
the normal firmware mode unchanged. Its measured results are:

| Target | Resident binary | ELF text | ELF BSS |
|---|---:|---:|---:|
| Pico 2 W | 722,016 bytes | 726,112 bytes | 212,560 bytes |
| Pico Plus 2 W | 722,680 bytes | 726,776 bytes | 212,568 bytes |

Both are below the 896 KiB flash engineering budget and 320 KiB resident SRAM
boundary. BSS includes the 96 KiB FreeRTOS heap; task stacks and libsmb2 dynamic
allocations consume that reserved heap at runtime. This still is not evidence
of boot, stack high-water marks, radio operation, or a successful SMB session.

libsmb2 6.3 contains a CMake packaging error in its Pico branch: it creates the
static target `libsmb2` but its install stanza still refers to hosted target
`smb2`. The proof defines an unused interface target of that name so the
unmodified upstream checkout can configure; it does not alter or replace the
library being measured.

Upstream `libsmb2` is LGPL-2.1-or-later and FreeRTOS Kernel is MIT licensed.
Pinning them does not choose a license for PicoOS, but any future distributed
firmware bundle must satisfy their respective notice/source/relinking terms.
