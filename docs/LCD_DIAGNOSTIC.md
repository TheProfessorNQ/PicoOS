# PicoCalc LCD diagnostic

## Failure and physical diagnosis — 2026-11-16

The first Stage 1 boot on the actual PicoCalc with standard Pico 2 W produced
continuous multicolor static, including before any logo. USB enumerated as
COM11. A requested F1 press produced key events in
`build/first-calc-static-COM11.log`. The shell reported 10,464 free stack bytes,
27,224 free/minimum heap bytes and 2,736 free keyboard-task stack bytes.
The first isolated diagnostic was black with backlight on. Registers correctly
returned MADCTL=48, COLMOD=66, POWER=9C, but sampled color-bar pixels were black.
An independent single-CS full-screen white write at 1 MHz produced FC/FC/FC
pixel readback, and the user confirmed a white screen. The original HAL pattern
failed to replace those pixels at 1, 6 and 25 MHz, ruling out SPI clock alone.

The HAL could raise then lower CS in adjacent RP2350 GPIO writes, shorter than
the specified 40 ns minimum high pulse. Adding a bounded 1 us high pause after
commands/pixel transfers restored the pattern at 6 and 25 MHz: readback is
FC/00/00, 00/FC/00, 00/00/FC at the red/green/blue sample points. The user
confirmed readable text, color bars and gray strip. This isolates a transaction
timing defect, rather than requiring a keyboard firmware or hardware change.
Actual pulse width was not measured with an oscilloscope.

Corrected Stage 1 was flashed over USB and reports display/keyboard/radio/SD
ready. Full shell visual/navigation confirmation and remaining Stage 1 tests
are separate from the diagnostic result. Production retains DMA and uses
12.5 MHz, inside the specification's 66 ns minimum write-clock period;
the reference's 25 MHz exceeds that published timing even though this unit
passed the corrected diagnostic at that speed.

## Isolated test

Build with `scripts/lcd-lab.ps1`. It uses the existing pinned toolchain and the
actual `hal/display.cpp` initialization/drawing routines, at 6 MHz with DMA
disabled. The main OS uses 12.5 MHz and DMA. No RTOS, radio,
SD, apps or keyboard controller writes run in this diagnostic.

Output: `outputs/PicoOS LCD Diagnostic - Pico 2 W.uf2`.
Flash only the Pico 2 W, using BOOTSEL as for Stage 1. Keep the Calc powered and
connect USB directly to the Pico. Expected image: white border, readable LCD
TEST heading, red/green/blue bars and grayscale strip. No SD setup is needed.
The factory STM32 firmware is not modified.

USB repeats a report every five seconds. Read only the confirmed Pico COM
port (initially COM11); never probe unrelated serial equipment:

```powershell
.\scripts\capture-serial.ps1 -Port COM11 -Seconds 20 -OutputPath build/lcd-diagnostic-COM11.log
```

Optional newline-terminated commands: `STATUS`, `REDRAW`, `RAW` (independent
1 MHz white fill), `WHITE`, `RED`, `GREEN`, `BLUE`, `CLOCK1`, `CLOCK6`,
`CLOCK25` (diagnostic only; exceeds the published write timing), `BOOTSEL`. The last
explicitly reboots the Pico into its ROM USB flashing mode. No command writes
the SD, app cache or settings. Reflash the Stage 1 image after diagnosis.

Register reads run at 1 MHz and report two raw bytes for MADCTL (0B), COLMOD
(0C), power (0A), and IDs (DA/DB/DC). ST7365P specification section 8.4.2.2 and
9.2.7/9.2.8 specify no dummy byte for these single-byte serial reads; expected
first bytes after initialization are MADCTL=48 and COLMOD=66. The extra raw
byte is retained to investigate different controller response framing. Do not
treat all-zero/all-FF replies alone as a faulty LCD: an unconnected read path,
different controller, command framing or electrical problem can look similar.
Reference is the pinned upstream `ST7365P_SPEC_V1.0.pdf`.

The v3 diagnostic also reads three pixel locations using RAMRD with one dummy
byte, following the upstream read-buffer implementation. Register ID reads
returned FF/FF on this unit; do not use those replies as panel identification.

## Interpreting future failures

- Correct image: investigate transfer clock/DMA and interaction with the full
  shell. The diagnostic changes more than one variable; this alone does not
  identify which variable caused the failure.
- Static/blank: compare register responses and initialization to the actual
  panel/board revision and stock firmware before concluding hardware is bad.
- USB failure: re-enumerate the Pico port and distinguish boot/USB problems
  from the display result.

Physical diagnostic passed on the user's standard Pico 2 W/PicoCalc. This is
not acceptance of native app launch, recovery, all keys or network services.
