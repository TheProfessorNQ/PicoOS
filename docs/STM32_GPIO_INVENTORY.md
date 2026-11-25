# Stock controller pin inventory — 2026-11-21

This is a source-backed exclusion inventory, not a connector pinout. No optional
STM32 GPIO channel is physically admitted. The existing logical allowlist/broker
can represent approved channels, but the stock extension continues to return
Unsupported for GPIO commands. Never interpret an unused symbol as a spare pad.

| Pins | Existing ownership / source |
|---|---|
| PA0–PA6 | Seven keyboard rows; stock `pins.h` |
| PC0–PC7 | Eight keyboard columns; stock `pins.h` |
| PB0–PB7, PB12–PB15 | Twelve direct keys; stock `pins.h` |
| PA8 | LCD backlight PWM; `backlight.ino` / stock setup |
| PC8 | Keyboard backlight PWM; `backlight.ino` / stock setup |
| PA9, PA10 | Serial1 TX/RX and documented ROM-loader recovery path |
| PB8, PB9 | RP controller I2C SCL/SDA; stock Wire initialization |
| PB10, PB11 | PMU I2C SCL/SDA; `conf_app.h` |
| PC9 | PMU interrupt; `conf_app.h`; prospective Stop wake requires validation |
| PA13 | PICO_EN; stock setup/power code; also debug multiplexing concern |
| PA14 | Audio amplifier enable; stock setup/headphone code; debug concern |
| PC12 | Headphone detect; stock setup/loop |
| PC13 | Status/battery indicator; stock setup and `battery.ino` |
| PC14, PC15 | LSE oscillator; reserve for the fitted RTC clock |
| PA11, PA12 | USB-function-capable pins: unavailable until actual board routing is checked |
| Oscillator, reset, BOOT, supply and debug pads | Never general accessory channels |

## Full schematic review, 2026-11-21

Inspected the pinned `clockwork_Mainboard_V2.0_Schematic.pdf` visually, including
U201, the keyboard matrix, USB/debug switches and J702/J703. Render retained at
`build/stm32-net-review.png`. The earlier stock-source-only inventory above is
expanded by these actual schematic connections:

| Pin | Schematic net / consequence |
|---|---|
| PA7 | ROW8. Stock scans only seven rows, but the schematic labels this as a keyboard net. It is not an established spare accessory pin. |
| PA15 | Explicit no-connect marker at U201. No accessible connector or test pad is shown. Using it would require identifying a physical pad or a board modification. |
| PC10 / PC11 | M_UART3_TX / M_UART3_RX, cross-connected to Pico UART1_RX / UART1_TX (GP9 / GP8). These are inter-controller serial nets, not free external GPIO. |
| PA11 / PA12 | M_USB_DM / M_USB_DP, routed through U701 USB switching and J702/test pads. They are reserved for the controller USB path, not spare pads. |
| PA9 / PA10 | M_UART1_TX / M_UART1_RX, connected through the serial switch/debug path used for ROM-loader recovery. Preserve recovery ownership. |
| PD2 | Resistor R202 to ground, not an unconnected accessory pad. |
| J703 | Pico GP2/3/4/5/21/28 plus power/ground; these are RP pins, not STM32 GPIO. |

## Correction: lower header J702 does expose four controller pins

The earlier conclusion that no STM32 GPIO is exposed was incorrect. The user
identified the lower eight-pin connector; the same pinned schematic confirms:

| J702 pin | Net | MCU signal |
|---:|---|---|
| 1 | MCU_3V3 | Controller 3.3 V rail (distinct from J703's 3V3_OUT) |
| 2 | UART0_RX | Pico GP1 |
| 3 | UART0_TX | Pico GP0 |
| 4 | M_UART1_RX | STM32 PA10 |
| 5 | M_UART1_TX | STM32 PA9 |
| 6 | M_USB_DP | STM32 PA12 |
| 7 | M_USB_DM | STM32 PA11 |
| 8 | GND | Ground |

These are exposed GPIO-capable STM32 pins with existing alternate-function
routing, not inaccessible pins. PA9/PA10 share the switched CH340/recovery UART
path; PA11/PA12 share the switched mainboard USB data path. Their presence does
not require a mainboard modification. Conversely, it does not establish that all
four can safely be driven in every switch/USB/recovery configuration.

**Revised outcome:** review J702 PA9/PA10/PA11/PA12 for optional logical GPIO
channels, including switch isolation, firmware UART/USB ownership, reset behavior
and recovery conflicts. Keep the current allowlist empty until that review and
appropriate electrical admission are complete. The previous blanket physical-
routing blocker is withdrawn; GPIO integration is reopened as implementation/
ownership work. No firmware or physical pin configuration changed in this correction.

For any newly identified candidate, verify the exact board revision,
net destination, pad accessibility and any boot/debug alternate function before
adding a channel. Record input/output voltage, safe state, pull policy, conflict
set and physical connector. No charging, power-enable or matrix net may be
reassigned. Accessory SPI/I2C remains the separate RP-side service.

No physical hardware was inspected or driven for this inventory. The Wednesday demo does
not depend on optional STM32 GPIO. This is the exact physical-information gate
for this item; existing generic GPIO models do not satisfy it.
