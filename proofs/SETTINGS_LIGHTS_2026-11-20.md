# Main Settings and saved backlights — 2026-11-20

Implemented user requests: Up from first row wraps to last, Down from last wraps
to first; labels `KB BRIGHTNESS` and `DIM KB AFTER`; independent `LCD BRIGHTNESS`.
Changed selection/value rows retain partial redraw behavior. Fourteen resident
rows fit between header and footer. Simulator matches navigation/preferences;
its brightness values do not control the Windows display or keyboard hardware.

Pinned ClockworkPi stock source exposes LCD REG_ID_BKL0x05 independently of
keyboard REG_ID_BK2x0A. LCD writes use0x85 and check the register/value response
through the existing serialized I2C transaction. Stock lcd_backlight_update
rounds/clamps to16..240 in steps16; the OS uses exactly that range (never off),
default32 matching stock reg_init. Replacement STM32 firmware is not required.
Source: `.deps/PicoCalc-fdcfe2c87a56b6dbcd540e91de1161d483872af9/Code/picocalc_keyboard/`
`{picocalc_keyboard.ino,backlight.ino,conf_app.h,reg.ino}`.

Brightness changes apply immediately, then commit atomically on leaving Settings.
Both saved values are reapplied after startup preference loading, late SD
admission, and keyboard recovery. Idle dim/wake remains keyboard-only.
POS0 version3 adds LCD PWM byte315, retaining512-byte size. Versions1/2 migrate
explicitly with default LCD32, preserving TCP route/user settings where present.
Invalid/non-step LCD values fail decoding; v0 remains rejected.

Verification: focused settings codec/migration/limits and partial painter tests
pass (2/2,0.13s). Windows emulator and standard Pico2W firmware build; stack,
flash-safety, allocator/scratch and image guards pass. Source inspection confirms
wrap at both ends and all four LCD apply paths. No physical control/brightness
or reboot-persistence acceptance claimed; COM11 absent, only COM1/6/7 enumerated.

Initial prepared build (superseded by2DBB5660; see PRINTER_RECOVERY_2026-11-20.md), SHA256:
`3A4F478A272AFA3AAD0A15E6904E48D4E2D77981CA1BB21B4D2D97C64D72D5B6`.
BIN1,158,684 (+816 from prepared5103E004), libc headroom49,256 (-36).
Last installed remains979C8356. Previous prepared image preserved in
`build/settings-lights-20261120/previous-prepared-5103E004.uf2`.
Logs under `build/settings-lights-20261120/`.

Next: install with ordinary backup/readback precautions when reconnected; check
main Settings end-to-end wrap, independent LCD/KB adjustment, close to save,
then restart and verify both saved brightness values are actually applied.
Combine this with pending NET-4 instead of repeating unrelated acceptance.
