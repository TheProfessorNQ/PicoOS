# Clock/timezone correction — 2026-11-16

## Scope and findings

User correctly challenged the suggestion that all remaining work required their
input. Continued with independent clock correctness, simulator consistency,
network readiness failure handling and reconciliation of stale phase checkboxes.

The device NetworkTime object captured the startup offset. Settings changed the
current wall clock with set_manual, so an offset-only edit both changed its
source flags and could be undone by a later SNTP reply. A second formatting
problem displayed -00:30 with a positive sign. The Windows launcher persisted
its offset setting but ignored it for the home clock and application time API.

## Changes

- WallClock owns the current offset. Its validated offset setter changes no UTC
  timestamp, hardware timer, known/unknown state or source flags. Initialization
  applies the saved offset even before any time is known. NetworkTime supplies
  UTC only and cannot overwrite the current offset with an old captured value.
- Shared offset formatting preserves the sign for sub-hour offsets and handles
  both +/-14-hour limits and invalid values without signed overflow. Both
  Settings implementations use it; pushing beyond a limit no longer saves an
  unchanged setting repeatedly.
- The Windows launcher and its apps use Windows UTC with the saved OS offset.
  Fresh settings seed the host's local offset; existing values are honored,
  including zero, rather than guessed. Direct standalone app runs still use
  Windows' current local offset. Windows time/timezone are never modified.
- Wi-Fi readiness checks the actual radio link after valid configuration. A
  failed clock update no longer incorrectly makes raw TCP/printing unavailable.
- Restricted CLOCK test temporarily checks offsets -00:30, +05:45, -14:00,
  +14:00 and an invalid value, verifies source flags/UTC progression, and restores
  the original offset on all paths. It neither changes UTC nor persists settings.
  Ordinary firmware rejects TEST; printing/combined images permit this named test.

No public application ABI, package format, library dependency or radio/keyboard
firmware change. Plus remains deferred.

## Verification

108 host tests pass: build/clock-fix-verified-host.log. New tests compile the
actual firmware WallClock and NetworkTime sources against deterministic AON,
radio, SNTP and FAT adapters. Cases include unknown time, saved offset before
first sync, an offset change while an SNTP reply is queued, retained fractional
seconds/source flags, invalid offsets/fractions, AON write/read failures,
diagnostic restoration on failure, subsequent resynchronization, and live
Wi-Fi despite a clock-write failure. Windows host-clock tests cover selected
offsets, real UTC/source preservation and invalid ABI arguments. These are host
failure-injection tests, not claims that physical timer failures were induced.

Actual standard Pico 2 W in user's PicoCalc, stock STM32, COM11, batteries out,
both power/data cables connected and original SD retained:

- Initial clock image 504E2F92...5F05C71A passes CLOCK twice.
- Final printing image SHA-256:
  72E55767D257EAB1F66A8875A35F87219A3A67F35648ABD4E9E1EB7E19D0B8A1.
  BIN 1,036,016 bytes (+720 over preceding 0210BD6F image); resident libc
  headroom 50,572 (+4); shell frame 1,168, validator frame 3,488. All build
  size/stack/flash-safety gates pass.
- Final CLOCK passes before and after print cancellation and after native PDF
  Maker. Each reports result=0, restored_offset=-300, source_flags=5 (known,
  network synchronized). The real AON clock keeps advancing; no reset or saved
  setting change is requested by the diagnostic.
- PRINT_CANCEL passes with sent=0/16644, Wi-Fi up/time_state=3. No additional
  completed print job is sent. Native PDF Maker returns status=0/app=0.
- Printer catalog downloads unchanged at 4,096 bytes, SHA-256
  63eadc18622bfd86675861412417fbf75e0c11782df2de3c2cea91e028c773cc.
- Final two health reports agree: shell stack minimum free 5,920 bytes, heap
  free/minimum 18,896, network stack 7,168 and keyboard stack 2,768 free.
  This narrower clock/print/PDF sequence is not a replacement for the prior
  broader transfer/app stress measurements. Device left at launcher; captures
  and test scripts completed normally.
- Logs: build/clock-fix-startup.log, clock-fix-hardware.log,
  clock-fix-final-startup.log, clock-fix-final-hardware.log,
  clock-fix-health-complete.log. Final startup capture ended partway through
  startup output, but all four devices report ready and the gated diagnostics
  run successfully; no safe-mode bypass was used.

The same-code host test proves a later/queued SNTP update retains the changed
offset. The physical diagnostic intentionally restores the offset before
returning; it does not claim a real subsequent network packet arrived while
the temporary offset was selected. Human Settings/LCD acceptance remains open.

Seven standard firmware variants rebuilt in build/clock-fix-artifacts.log;
kit manifests and ZIP contents are verified in build/clock-fix-package.log.
Updated Windows
emulator ZIP contains 22 apps, SHA-256
f339239911ffcc97949dfe8f4e86d8f43275dc36ae509667754cee5650567698.

## Remaining independent work

Wi-Fi initial-failure/link-loss retry policy, readiness/capability behavior
after reconnect, and maintenance while a foreground app blocks the shell loop
need review and deterministic tests. Printer transport loss/recovery can also
be exercised against controlled endpoints without a person pressing keys.
Physical printed-page inspection, on-device interaction judgment, power/media
destructive tests and unconnected accessories remain separate gates. This is
not an all-work-blocked-on-user milestone.
