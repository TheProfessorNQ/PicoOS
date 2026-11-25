# Firmware

Resident RP2350 firmware for the standard Raspberry Pi Pico 2 W and Pimoroni
Pico Plus 2 W (PIM726).

The current image initializes the PicoCalc LCD, keyboard/backlight/battery MCU,
FAT32 SD card, USB logging, wireless radio, and watchdog. The Plus target also
initializes and reports its board-defined PSRAM. It includes the full
streaming package validator, SRAM-first hybrid loader, power-safe unified XIP
allocator, services, icon/list launcher, settings, and fault/safe-mode path.
Both targets expose twenty-nine logical pin entries. A dynamic allocator packs
apps into adjacent 64 KiB units (thirty-six units on standard, 228 on Plus), and
larger apps span as many units as needed. F6 opens the
paged resident storage manager. Normal builds keep mutation locked until
physical flash and relocated-XIP validation succeeds. Exact geometry is in
`../docs/PERSISTENT_APP_STORE_PLAN.md`.
An internal bounded PIO SPI mode-0 transport for J703 GP2/GP3/GP4/GP5 is also
cross-built without sharing the SD card's hardware SPI0 controller. It is not
advertised to applications or initialized as a public endpoint until the
accessory broker and physical electrical tests are complete.

All of those paths cross-build and their platform-independent state machines are
host-tested. Physical native invocation remains explicitly gated until the
user's PicoCalc can validate drivers, flash behavior, launch/return, and recovery.
See `docs/FIRMWARE_READINESS.md` and `docs/HARDWARE_TEST.md`; do not describe the
firmware as hardware-ready from a UF2 build alone.
