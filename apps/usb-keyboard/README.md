# Keyboard

Version 0.6.0 opens with the last connection type highlighted. Up/Down selects
USB cable, Bluetooth or USB receiver. For a wireless connection, Left/Right
chooses among saved devices when there is more than one. Press **Enter** to
start typing or **F2** to start in mouse mode. Shift+Esc pauses output and
returns to the same selection. Ctrl+] switches modes while connected.

Version 0.4.4 paces held-arrow mouse movement to the USB receiver's write
acknowledgments. Releasing an arrow stops further repeats. Clicks, releases
and keyboard transitions retain their order. When the receiver link is idle,
the app submits the first report immediately.

Version 0.4.3 offers **USB receiver** as a separate output. With Bluetooth enabled,
click the receiver button three times within two seconds, then press F1 within
30 seconds. One discovered receiver pairs automatically. If several appear,
select yours and press Enter. After pairing, press Enter to start typing.
See [receiver setup and controls](../../accessories/keyboard-receiver/README.md).

Version 0.3.0 adds Mouse Mode on USB and the selected Bluetooth HID host.
After enabling output, **Ctrl+]** toggles modes. Hold arrows to move (with
gradual acceleration), Enter for the left button, or Alt for the right button.
Tap to click; hold a button with an arrow to drag. Mouse-mode keys are not sent
as keyboard keys. A mode change releases both interfaces; held mouse keys need
a fresh press after switching. Shift+Esc pauses and F10 exits, releasing output.
Only the mode/hint/status text repaints; motion does not repaint the page.
USB requires the matching ABI 0.28 PicoOS firmware, which adds a separate HID
mouse interface. No keyboard-controller update is needed.

The app offers USB cable (default) or an explicitly selected saved Bluetooth
host. Pair and alias hosts in OS Settings first. Enable starts output; Break
pauses and F10 exits/relinquishes held input. USB uses the existing keyboard
service; Bluetooth uses provisional ABI0.25 `bluetooth_hid` with secure host
selection and bounded report queues. Neither transports input before explicit
activation. Bluetooth host LED feedback is not implemented; turn host Caps Lock
off for matching letter case. The app includes no joystick hardware driver.

### Media mode (0.7.0)

After connecting, Ctrl+[ toggles media mode and Ctrl+] switches to mouse.
Typing, arrows and Enter still work in media mode.

| Key | Action |
| --- | --- |
| Esc | Back |
| Shift+Tab (Home) | Home |
| F1 | Play/Pause |
| F2 / F3 | Previous / Next track |
| F4 / F5 | Volume down / up |

Direct Bluetooth restores the last mode for each bonded host. USB cable and
USB receiver sessions start in keyboard mode when you press Enter. F2 starts
in mouse mode on any route. The dedicated receiver needs the media-capable UF2.
The host decides how each Consumer usage behaves in the foreground application.

Version0.2.1 keeps USB host suspension separate from cable disconnection.
Enable waits up to five seconds for initialization/wake; no second click is
needed. If the computer refuses remote wake, the app asks you to wake it manually.
An already-enabled keyboard retains ordered first-key/release reports through
permitted USB wake. Disconnect/re-enumeration still requires explicit Enable.
Bluetooth handling is unchanged. The standard Pico USB port remains the data port.

See `docs/BLUETOOTH_HID_API.md` and `docs/BOOTP_AND_USB_KEYBOARD.md` in the
repository. Host UI tests use report sinks and cannot type into Windows.
