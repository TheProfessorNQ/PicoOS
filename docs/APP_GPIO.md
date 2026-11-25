# App-owned GPIO requests — ABI 0.27

PicoOS owns the hardware; a foreground app leases logical endpoints through
`CalcAccessoryIoApi`. Standard Pico 2 W only. This implementation exposes the
six signals on the upper J703 header. It does not enable the STM32 pins on J702,
Pico GP0/GP1, interrupts, PWM, or arbitrary register/pin-mux access.

## Select the accessory before boot

Settings (F5) → HEADER ON RESTART selects ETHERNET (default) or GPIO. Escape
saves. The active mode never changes under a running service. Fully power off
before replacing an accessory; next boot applies the selection. GPIO mode skips
W5500 initialization, reset and polling and keeps the mainboard PSRAM deselected.
Ethernet and mainboard buffered PSRAM are unavailable in this mode; Wi-Fi still
works. This is user-selected ownership, not automatic accessory detection.

Unreadable SD/preferences at startup leave the header inactive for that boot.
Late SD recovery does not activate a guessed header mode; save preferences and
restart. Missing preferences default to Ethernet; corrupt/incompatible ones do
not authorize pin initialization. General settings format is now version 5;
older provisional settings reset rather than being silently reinterpreted.
Saved Wi-Fi/Ethernet/SMB/printer profiles are separate files.

## Exposed signals

Apps enumerate descriptors and select a logical endpoint with the required
operation. Physical mappings belong to this board profile, not app-side SDK GPIO
calls. Descriptor profile revision is 1 and input range is 0–3300 mV.

| Logical name | Endpoint ID | J703 pin | RP GPIO | Operations |
|---|---:|---:|---|---|
| Header A | 0x7030 | 2 | GP2 | Digital input/output |
| Header B | 0x7031 | 3 | GP3 | Digital input/output |
| Header C | 0x7032 | 4 | GP4 | Digital input/output |
| Header D | 0x7033 | 5 | GP5 | Digital input/output |
| Header E | 0x7034 | 6 | GP21 | Digital input/output |
| Header F | 0x7035 | 7 | GP28 | Digital input/output, analog input |

J703 pin 1 is 3.3 V and pin 8 is ground. A lease claims one operation until
released. Multiple different GPIO pins can be held simultaneously. The first
GPIO lease exclusively reserves the expansion group; the last releases it.
Generic SPI/I2C and PSRAM cannot take over while any GPIO lease remains active.
The existing electrically admitted Ethernet path remains separate and unchanged.

Acquiring a pin leaves it as an input with no pulls. `gpio_configure` is required
before reads/writes. Digital inputs permit no pull, pull-up or pull-down. Digital
output has a fixed 2 mA drive-strength setting, no internal pull and an explicit
initial level, latched before output is enabled. This setting is not a current
limiter. Use appropriate accessory circuitry for loads.

`gpio_read` returns 0/1 for digital inputs or raw 0–4095 for GP28 analog input.
Analog readings use the nominal 3.3 V reference; this is not a calibrated
voltmeter. Each call makes one conversion, bounded to 1 ms, without a streaming
buffer or DMA. ADC error/timeout is reported. Only Header F advertises ADC.

`gpio_write` accepts only 0 or 1 on a configured output lease. Wrong modes,
invalid pulls, unknown endpoints, occupied pins and stale handles return errors.
Explicit release, normal app return and cooperative F10 restore input/no-pull
state; reset/reboot relies on hardware reset plus boot admission. No output
state is persisted. Accessories needing a defined inactive voltage while the
Calc is off or a pin is released must provide their own bias resistor.

## Example: one analog sample

```cpp
calc::sdk::AccessoryIo io(api);
uint32_t count = 0;
if (!io.gpio_available() || io.endpoint_count(count) != CALC_OK)
    return CALC_ERROR_UNSUPPORTED;
for (uint32_t i = 0; i < count; ++i) {
    CalcAccessoryEndpointDescriptor pin{};
    if (io.describe(i, pin) != CALC_OK) return CALC_ERROR_IO;
    if (!(pin.operations & CALC_ACCESSORY_OPERATION_ANALOG_INPUT)) continue;
    CalcAccessoryLease lease = 0;
    auto result = io.acquire(pin.endpoint_id,
                            CALC_ACCESSORY_OPERATION_ANALOG_INPUT, lease);
    if (result != CALC_OK) return result;
    const CalcGpioConfiguration config{sizeof(config), CALC_GPIO_PULL_NONE, 0, 0};
    result = io.gpio_configure(lease, config);
    uint32_t raw = 0;
    if (result == CALC_OK) result = io.gpio_read(lease, raw);
    const auto closed = io.release_lease(lease);
    if (result != CALC_OK) return result;
    if (closed != CALC_OK) return closed;
    // Use raw here; repaint only a changed value. Poll input/yield between samples.
    return CALC_OK;
}
return CALC_ERROR_NOT_FOUND;
```

The emulator exposes identical logical GPIO endpoints with SIMULATED flags.
Its virtual fixtures remain available independently of the saved physical-header
preference; that setting does not represent PC hardware.
Unbiased digital inputs initially read 0; pulls set their simulated level.
Analog input defaults to 2048. Host fixtures may supply other samples. These
values are not measurements of physical hardware. The existing accessory
conformance fixture also checks the simulated analog path.

## Verification boundary

Host checks exercise the real device adapter against fake GPIO/ADC registers,
including conflict denial before pin writes, output-latch ordering, ADC channel
selection/error/timeout, multiple leases, stale handles and cleanup retries.
The GPIO owner occupies 3,832 bytes on the Arm target, allocated only in GPIO
mode; there is no permanent bank of sample buffers. Cross-build and physical
acceptance are recorded in the current tracker/proof.
Actual pin voltages, analog range and accessory exit behavior still require one
grouped hardware check with a suitable accessory; no device was flashed here.
