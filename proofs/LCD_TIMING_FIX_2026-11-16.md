# First PicoCalc LCD fault: physical diagnosis and correction

Target: user's actual ClockworkPi PicoCalc with standard Raspberry Pi Pico 2 W,
factory STM32 firmware, direct Pico USB COM11. No Plus test or STM32 reflash.

## Evidence

1. Original Stage 1: user saw continuous static, no logo. USB resource/key
   output established a running OS rather than a failed boot.
2. Isolated v1/v2 diagnostic, same initialization and polled drawing at about
   5.77 MHz: black screen with backlight glow. LCD readback MADCTL=48,
   COLMOD=66, POWER=9C established command/reply communication. Three intended
   RGB sample pixels read black.
3. Independent single-CS 1 MHz full-white transfer wrote FC/FC/FC at all three
   sample locations. User confirmed a white screen. The original HAL pattern
   could not replace those pixels at 1, 6 or 25 MHz. Disabling DMA and lowering
   the serial clock alone did not resolve the defect.
4. v3 changes the HAL to wait 1 us after raising CS. The same pattern at the
   same 6 MHz setting now reads FC/00/00, 00/FC/00, 00/00/FC at coordinates
   (32,100), (144,100), (240,100). User confirms text, RGB bars and gray strip.
   Repeating at 25 MHz also returns the correct RGB pixels.
5. Corrected full Stage 1 flashed over the diagnostic's explicit USB BOOTSEL
   command. Full OS boots with DMA enabled and 12.5 MHz display clock. Startup
   log reports keyboard/radio/storage ready, no boot fault or watchdog reboot,
   standard 4 MiB flash and no PSRAM. **The user confirms the full home screen
   and arrow navigation work.** The rest of Stage 1 remains to be performed.

## Root cause and correction

The ST7365P specification's 4-SPI table requires CS high for at least 40 ns.
Adjacent optimized RP2350 GPIO writes can produce shorter high pulses; the
original address-command/RAMWR path did not enforce a minimum. The one-variable
pause change restored writes. Actual pulse width was not measured with a scope.

The 1 us bounded busy wait applies after command and pixel transactions,
independent of compiler inlining and CPU frequency. It does not disable DMA.
Production also uses 12.5 MHz rather than upstream's 25 MHz to respect the
published 66 ns minimum write-clock period. The diagnostic retains a clearly
experimental CLOCK25 command for reproducing the comparison.

Main firmware: 996,960 BIN bytes, +272 from 996,688. Initial libc headroom remains
59,852 bytes. Critical Arm stack checks pass. UF2 SHA-256:
`A58A040FB186BB43A39A419DEB5D96188A93D2DDAA9B6608910EA315DB69482B`.

Corrected full-OS captures report 10,384 shell stack bytes free, 27,224
heap/minimum free, and 2,744 keyboard-task stack bytes free. One initial
dispatch maximum was 548,661 us; the subsequent idle reporting interval was
zero. These are observations, not acceptance of latency under app/network load.

## Logs and remaining checks

- `build/first-calc-static-COM11.log`
- `build/lcd-diagnostic-black-COM11.log`
- `build/lcd-diagnostic-v2-COM11.log`
- `build/lcd-diagnostic-raw-COM11.log`
- `build/lcd-diagnostic-clock-comparison-COM11.log`
- `build/lcd-diagnostic-v3-COM11.log`
- `build/lcd-diagnostic-v3-25mhz-COM11.log`
- `build/lcd-fixed-stage1-COM11.log`
- `build/lcd-fixed-stage1-idle-COM11.log`

Generated captures live in ignored build output. This document preserves the
conclusions across cleanup. `docs/HARDWARE_TEST.md` remains authoritative for
remaining keys, brightness, launcher, native launch, recovery and storage tests.
No app capability gates were broadened and no general hardware-readiness claim
is made by this fix.

All seven standard images and matching ZIPs were refreshed and integrity-checked.
BIN bytes: Stage 1 996,960; Stage 2 1,006,488; recovery 1,006,696;
storage 1,006,936; printing 1,008,968; file exchange 1,006,912;
combined 1,009,072. All cross-build stack/headroom checks pass. The direct
Stage 1 UF2 under `outputs/` matches the rebuilt SD bundle image. No full
host-suite rerun was needed for the hardware-only timing change.
