# Keyboard USB receiver

Use Adafruit 5199, Raytac MDBT50Q-RX. The receiver accepts live keyboard
and mouse reports from the selected Calc over BLE. The computer uses its
standard USB keyboard and mouse drivers. Bluetooth setup on the computer
is unnecessary.

## Install

1. Build with `./scripts/keyboard-receiver.ps1` from the repository root.
   The first build requires the normal bootstrap and `-InstallTools`.
2. Hold the dongle's button while inserting it into USB. Release the button.
   Open `INFO_UF2.TXT` on the removable drive. This build is for board ID
   `nRF52840-MDBT50Q_RX-verD` with S140 6.1.1. Use a matching build if either
   value differs. Copy the existing `CURRENT.UF2` to the PC for recovery.
3. Copy `build/nrf-keyboard-receiver/Keyboard-Receiver.uf2` to that drive.
   The drive disappears and the two HID interfaces enumerate automatically.
   The application image preserves the bootloader and SoftDevice.

## Pair and use

1. Use Keyboard 0.6.0 with PicoOS receiver support. Enable
   Bluetooth in PicoOS Settings. Open Keyboard and select **USB receiver**.
2. Click and release the plugged-in receiver's button three times within
   two seconds. Its LED turns on after the third release and stays on for
   up to 30 seconds. In Keyboard press **F1** during that window. One discovered
   receiver pairs automatically. If several appear, select yours and press
   **Enter**. The first accepted pairing request
   consumes the window. If it expires, repeat the triple click.
3. Use Left/Right to choose among paired receivers. Press **Enter** to type or **F2** to start in mouse mode. **Ctrl+]** switches
   between typing and mouse control. Arrows move, Enter left-clicks and Alt
   right-clicks. **Break** pauses output and **F10** exits.

Each side stores the bond. Subsequent sessions and moving the receiver to a
different computer use the saved pairing. Press Enter or F2 to start each session. The
USB cable and direct Bluetooth host options in Keyboard are independent.

## Wire format

Service `b59c0001-da35-48bf-a14d-0e722792b441` exposes one write-with-response
characteristic with the same UUID except for `0002` in the first group.
Payload 1 carries the eight-byte USB boot keyboard report. Payload 2 carries
buttons, signed relative X, Y and wheel. New enrollment uses LE Secure Connections Just Works with a 16-byte key.
The physical window allows the first nearby central to enroll without a PIN
or number comparison. Existing links re-encrypt using the stored bond. A busy USB endpoint returns ATT error 0x11 before
accepting the report. The Calc retries that report in order. For a successful
write, S140 requires the authorization reply to include the update flag and
the complete value. The Calc waits for this reply before sending a release
or subsequent motion. If the stack rejects the reply after USB accepted
the report, the receiver releases held keys and buttons and closes the link.
Link loss also releases held input. The maintenance drive is available only
in bootloader mode.
