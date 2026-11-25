# Keyboard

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

Version0.2.1 keeps USB host suspension separate from cable disconnection.
Enable waits up to five seconds for initialization/wake; no second click is
needed. If the computer refuses remote wake, the app asks you to wake it manually.
An already-enabled keyboard retains ordered first-key/release reports through
permitted USB wake. Disconnect/re-enumeration still requires explicit Enable.
Bluetooth handling is unchanged. The standard Pico USB port remains the data port.

See `docs/BLUETOOTH_HID_API.md` and `docs/BOOTP_AND_USB_KEYBOARD.md` in the
repository. Host UI tests use report sinks and cannot type into Windows.
