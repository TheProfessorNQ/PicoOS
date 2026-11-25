# SD startup recovery — 2026-11-19

User observed Settings only after battery-only terminal use, battery removal,
mainboard USB-C connection followed by Pico USB. Mainboard power-button cycle
did not help; unplugging/reconnecting both USB cables restored apps. No failed
boot log, so electrical cause remains unproven.

Implemented startup retries, idle-only late mount and restoration of dependent
services without reboot, unavailable-volume catalog exclusion, explicit errors
and bounded first-catalog rescan. See docs/SD_STARTUP_RECOVERY.md.

Host startup/mount-helper and real catalog suites pass (2/2); complete existing
host suite plus the new test passes139/139. Standard restricted remote,
nonremote, ordinary locked and separate injected builds pass RAM/flash/stack
gates. No dependencies, app ABI or app package changes.

Current device was inspected remotely and is at launcher. PFT deliberately
rejects reads of `/picoos/settings.bin`; no OS-profile backup was claimed and
the maintenance path restriction was not weakened. Firmware readback will
verify pinned app preservation. Existing app/private files remain untouched
apart from explicitly named conformance fixture output during testing.

Evidence directory: build/sd-startup-recovery.

## Actual PicoCalc, standard Pico 2 W, factory keyboard

- Deliberate-failure image0C6C49EE rejects the first three startup probes and
  first two idle probes. Log shows storage failed, USB unavailable, networking
  disabled and settings default sequence0 before recovery. No SD apps admitted.
- The sixth probe mounts the real SD card. `sd_recovery phase=ready fat=0`
  followed by `sd_services files=yes usb=ready network=started settings=0
  sequence=195`. No reboot between failure and recovery. LCD capture shows
  root Settings/Hardware Test/PicoOS/Loader Check and SD RECOVERED.
- FILES and RESOURCES USB-triggered native fixtures both return status0/app0.
  They prove late app file I/O and resource binding, not just icon discovery.
- TCP Terminal opens with TCP SERVICE READY, connects over restored Wi-Fi to
  the user-authorized Keyence emulator192.168.2.55:64000 and receives the twelve
  values for one M0 command. F10 returns normally. No endpoint/profile edits.
- Restored normal non-injected remote529F8519. First SD attempt succeeds;
  display/keyboard/radio/storage ready, USB ready, settings loaded sequence196
  (recent-app launch updates), network maintenance background, boot_fault0 and
  safe_mode=no. `watchdog_reboot=yes` is the picotool reboot mechanism; this is
  not an unexpected recovery restart. Final screenshot verifies root catalog.
- Both update/readback pairs preserve app flash0x120000..0x400000 byte-for-byte:
  SHA25669C65BB081B0E0678C6B1BABFF00AC69948993CDE39D41CAF72E1E1567C87E29.
  Full4MiB before/after backups and picotool verification logs retained. The
  transient cache hash differs from historical sessions; equality is checked
  against this session's actual pre-update bytes, not a stale historical hash.
- Final runtime stack low-water free8520B, heap free/min24016B, keyboard2744B,
  maintenance2792B. No worker job ran in this route; worker watermark0 is not
  evidence of worker stack exhaustion or acceptance.

## Build and deliverable identities

| Image | SHA256 | BIN bytes | libc headroom bytes |
| --- | --- | ---: | ---: |
| Installed restricted storage remote | 529F851983EB89BB1F47B58A881D7E6323E0F6357A8172B85079B18E300CEF04 | 1074792 | 49372 |
| Restricted storage nonremote | 2E1D68F69135B7E21655C1FA2A3E395FF61B573522FF76C2E53BB92DDC60BC71 | 1071496 | 50964 |
| Ordinary locked standard board | 295FC6DB12237FE477FC0D71D162D6C898DFCBFEE4474CF66FC5643B98F9D34B | 1041312 | 51032 |
| Isolated injected proof, not published as normal | 0C6C49EE8A4B2642A071BE8ECEB9BBEF3C17F1532E15E3AD76D0D0CE85321B95 | 1074896 | 49364 |

Updated Controls Test UF2/three storage ZIP aliases, Remote UI Test UF2/helper
folder and Stage1 UF2. Storage archive hash
C65472BF31C985203A62D6FBD9676F0A4331B0227092B23A2F752032E96D3B87;
39 entries checked against SHA256SUMS,17 packages. No emulator/app updates needed.
Injected proof image stays in its separate ignored build directory.

## Remaining acceptance

User subsequently replied "Good" to the real cold-start check: batteries out,
SD installed, both USB cables disconnected ten seconds, mainboard USB-C first.
App folders and physical arrows worked before reconnecting Pico USB. Normal
image cold-start acceptance passes; no recovery delay was reported. This was
not a repetition of battery-only operation, and the original electrical cause
remains unproven. The startup-recovery checkpoint is accepted. This does not validate
hot-swap, arbitrary mid-write power loss, production feature combinations,
Bluetooth, accessories or replacement STM32 firmware. Printer/SMB catalogs and
gated late bindings are implemented, but actual print/SMB after late mount were
not physically exercised by this storage-only image.
