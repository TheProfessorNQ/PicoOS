# Aligned W5500 resident binding — 2026-11-18

The resident W5500 backend now uses AlignedW5500Spi. Runtime activation remains
disabled; no physical shared-bus acceptance is claimed. MainboardMemory still
uses the isolated serial-memory owner. Public ABI remains provisional 0.21.

## Behavior and verification

Each bounded socket operation owns the bus across its register frames. Only
pre-call contention maps to WOULD_BLOCK. Partial-operation failures quarantine
the transport; cached status preserves the original failure without further I/O.
Failed cleanup retains ownership. Explicit recover uses GP28 reset, cleans up,
and leaves the endpoint requiring initialization; ordinary app cleanup does
not reset the module. Invalid configuration is rejected before hardware changes.

All 131 host tests passed in 22.93 seconds (`build/aligned-resident-host-final.log`).
The actual resident adapter is tested through the actual aligned HAL and fake
W5500 wire/chip, including contention, data transfer, timeout, cached failure,
cleanup retention, busy recovery, explicit recovery and fresh handles. These
tests do not prove electrical timing, rail behavior or real shared Ethernet.

Sequential, single-job, BelowNormal builds resumed after the user's CMM pause.
All applicable stack, flash-safety and firmware-budget checks passed:

| Target | BIN bytes | libc headroom | Shell stack | UF2 SHA256 |
|---|---:|---:|---:|---|
| Standard Pico 2 W | 1,039,928 | 49,764 | 1064/2048 | AFB08DF8FFF68DAA2A288B7D1520D255B594FAC644208A1F409160382B1DA8E3 |
| Restricted isolated PSRAM | 1,069,344 | 49,696 | 1240/2048 | 6ECEE72C20B8ECF72734E8F8BF2CD71C9D2C824347F3C98A83FEACACDC175E50 |
| Separate RP2040 W5500 lab | — | — | — | B80032E3168016D7B9CFBC389297FF15B31E4E97DC44D8F05B6A405BDECFA2E7 |

Logs: `build/aligned-resident-firmware-resumed.log`,
`build/aligned-resident-kit-resumed.log`, `build/aligned-resident-rp2040-resumed.log`.
No Plus build, RP2040 flash or historical lab output replacement occurred.

Separate `outputs/PicoOS PSRAM Test - Pico 2 W.uf2` matches 6ECEE72C above.
Its ZIP SHA256 is `799871FFF6B053C072C0BD295C7366D2E64A688B795546CEA018C7790216D51A`;
all 20 archived SHA256SUMS entries were independently verified after packaging.
Temporary demo, restricted restore and E93 combined firmware hashes remain
6733099A, F3EC2829 and E93FA817 respectively, unchanged.

## Initial isolated hardware deployment

User confirmed batteries removed, both USB cables, idle launcher, disconnected
J703 accessories/jumpers and a complete power-off before today's connection.
COM11/chipid D386A372154FB6FE identifies the installed standard Pico 2 W.

Before updating, picotool saved and verified all 4,194,304 flash bytes to
`build/hardware-backups/2026-11-18-psram/pre-psram-flash.bin`:
SHA256 `62BAF1C8478080D61E86B840FFD47ACED8521F2B9178874DCA7D24BA4A50A3CD`.
Existing Loader Check and Display + Input SD packages were also downloaded and
hash-verified there. A premature new-package upload was rejected by the old
ABI firmware; remote verification confirmed the original package was preserved.

The restricted PSRAM UF2 above was loaded and verified, without mass erase.
Startup reports display, keyboard, radio and SD ready, boot_fault=0 and safe_mode=no.
The watchdog reset flag reflects the software bootloader/reboot sequence; it
is not accompanied by an application fault. Startup log:
`build/psram-initial-startup.log`; flash log: `build/psram-initial-flash.log`.

Matching packages were uploaded and remotely hash-verified:

| Package | Bytes | SHA256 |
|---|---:|---|
| Loader Check | 1320 | 3df9c61c2dd96955a57cb5f30cd57a258caaef5e9dc7a4c004bd5448f9447fc7 |
| Display + Input | 9936 | 7d41d7ae842cdb93e5497f9e5cb0ea667dd559a93e1abca636d50ad6e98529a5 |
| Memory Check | 20760 | 7591f056361b8309c3b57bd40f0b2e5f566d8d7a4c4f9ec0c7bf8f7bd12a9270 |

Other SD contents and saved settings remain intact. Old demo packages require
their matching ABI0.20 recovery/demo firmware. PSRAM admission is still unknown
at this checkpoint. First physical identity/integrity, cancellation, repeated
acquisition, retention and shared-bus electrical gates remain pending.
