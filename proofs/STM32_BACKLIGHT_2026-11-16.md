# STM32 backlight implementation — 2026-11-16

The actual backlight board driver is implemented and verified offline. The full
custom keyboard/power-controller image is not integrated or ready to flash.

## Implemented behavior

- LCD: PA8/TIM1 channel 1. Keyboard: PC8/TIM3 channel 3, full remap.
  PMU IRQ is PC9/EXTI9 and is not touched by this driver.
- Independent logical byte levels map to `(level * 240 + 127) / 255` raw duty,
  at 10 kHz. This retains the pinned stock normal-adjustment ceiling.
- Zero drives static-low push-pull GPIO and stops its timer; subsequent nonzero
  writes restore PWM. GPIO clocks are enabled before touching output latches.
- Fixed-lifetime timer objects; this adapter does not allocate dynamically.
  It refuses conflicting timer owners or incompatible pin maps. Do not mix
  this driver with stock `analogWrite` backlight calls or other TIM1/TIM3 users.
- Construction and default-denied writes leave hardware untouched. Both this
  object's permission and the outer controller output policy must opt in.
- Both channels are attempted even if one fails. Failed register acceptance
  forces that channel low and returns failure for the existing retry policy.
  Off checks pin-low and stopped-timer state. These checks do not measure light
  output, power consumption, or electrical correctness.

## Verification

`scripts/dev.ps1 all -Configuration Release`: **97/97 passed**.

Portable tests cover every normalized level, endpoints, monotonicity,
independence, missing callbacks, partial failures and off retries. The new
`calc_stm32_backlight_tests` compiles the actual board source against host-only
Arduino/timer fixtures: default-deny, occupied timers, bad mapping, duties,
off/on, failed start, retry and lost ownership. It also routes a backlight
command through the real server/model/permissioned adapter and verifies that
heartbeat expiry drives both outputs off without removing Pico power. Existing
controller tests retain shutdown ordering, failed-output retry and reset checks.

`scripts/stm32-firmware.ps1 backlight-proof`: **passed** with pinned
STM32duino 2.10.0, the locked Generic F103R8 FQBN and existing Arm toolchain.
The first sandboxed attempt could not follow the installed Arduino packages
link; the authorized build outside the sandbox succeeded.

| Measurement | Bytes |
|---|---:|
| Arduino CLI reported program use | 14,868 / 65,536 |
| Arduino CLI reported globals | 1,496 / 20,480 |
| BIN length | 15,168 |
| ELF text / data / BSS | 15,040 / 128 / 2,904 |
| `PicoCalcBacklights` object in ELF | 356 |

The ELF BSS includes the core's reserved heap/stack space, so its total differs
from the CLI global-use report. These are sizes of the isolated proof, not an
increase in the RP2350 firmware or a total for a complete controller image.

BIN SHA-256:
`76953BFE680653E84871A23CD577A52AF0AD750E998EB05640A66211C95FF887`

ELF symbol inspection confirms `initialize`, `write`, `write_callback`, and
`write_pwm` are retained through the volatile callback pointer. The sketch
never invokes that pointer and its board object defaults to disabled outputs.
It contains no complete keyboard, PMU, I2C or power-button integration and
**must not be flashed**. Artifacts/logs are under ignored `build/` directories.

## Remaining acceptance

Identify the user's controller/board revision and physically prove factory
backup/restore before enabling a custom image. Complete the other board
adapters and integration. On the Calc, check both lights independently at
0/1/mid/max, off-to-on, flicker/frequency/current, heartbeat loss, shutdown,
reset and eventual Stop/wake. Confirm timer/remap ownership against the whole
integrated image. The existing RP2350 first-boot kits remain unchanged and use
factory keyboard firmware. No device was flashed or physically tested here.
