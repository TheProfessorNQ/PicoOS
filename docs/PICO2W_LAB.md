# Bare Pico 2 W laboratory

This kit exercises USB serial, Pico 2 W Wi-Fi, raw TCP streaming, an
unauthenticated SSH identification probe, the common PicoOS print renderers,
and reconnect behavior before a PicoCalc is available.
It uses a loose **standard Raspberry Pi Pico 2 W**. It does not test the
PicoCalc LCD, keyboard, audio, SD card, battery, or connector wiring.

The laboratory UF2 is intentionally separate from production PicoOS. It does
not alter production firmware or the application ABI. Replacing it later is a
normal BOOTSEL reflash.

The serial command `STM32_SELFTEST` runs the shared controller protocol/model
self-test on the RP2350. It validates the actual Arm build's codec, CRC failure,
duplicate replay, protected-power token behavior, keyboard overflow recovery,
PMU snapshot, logical-GPIO safe state, lost-response client retry, and the
default-deny hardware boundary with reset-nonce token invalidation. It also
instantiates the restricted diagnostic runtime and proves that a power command
is rejected as unsupported after session synchronization. It does
not emulate or validate the physical STM32, keyboard matrix, PMU, RTC crystal,
I2C wiring, backlights, or power rails.

## Safety and privacy

- Flash `picoos-lab-pico2w.uf2` only to a standard Raspberry Pi Pico 2 W. It is
  not the Pimoroni Pico Plus 2 W build.
- The Windows tester hex-encodes Wi-Fi credentials for the private USB command
  channel. It never displays or saves them. The lab firmware retains them only
  in RAM, so unplugging the Pico clears them.
- The exact-validation route sends synthetic data only to the tester's fake
  printer. It never forwards that data to a physical printer.
- A physical-printer route asks for confirmation and sends one small Letter
  page to the numeric IPv4 address on TCP port 9100.
- Select only a document language the printer supports. An unsupported PDF,
  PostScript, or PCL stream can print as garbage text or be discarded. Plain
  text is useful only for printers that accept raw text.

## Flash and connect

1. Disconnect the loose Pico 2 W.
2. Hold its BOOTSEL button while connecting USB, then release the button.
3. Copy `picoos-lab-pico2w.uf2` to the `RPI-RP2` drive. The drive disappears
   when the Pico restarts; that is expected.
4. Start `PicoOS Lab Tester.exe`.
5. Tester 0.3 places an attached Windows `USBSER` port first; confirm that it
   selected the Pico's COM port and choose **Connect**. The log should show a
   `PICOOS-LAB|1|HELLO|PASS|board=pico2w` response.
6. Enter the Wi-Fi name and password. An empty password is supported for an
   open test network. Both the PC and Pico must be able to reach one another.

If no COM port appears, unplug and reconnect the Pico normally, wait a few
seconds, and press **Refresh**. BOOTSEL mode itself is not the serial device.
If connection fails, tester 0.3 reports the exact Windows error and transferred
byte count. Replacing the tester EXE does not require reflashing the unchanged
lab UF2.

## Exact PC-listener test

1. Keep **Exact validation using this PC** selected. The tester fills in a
   detected PC IPv4 address. It asks the Windows route table for the source
   address on the default IPv4 route, avoiding isolated instrument and virtual
   adapters that have no gateway. Confirm that the address is on the same LAN
   as the Pico; the field remains editable.
2. If Windows Firewall asks, permit the tester on the current private network.
   The tester listens on TCP port 9100.
3. Choose **Run Tests**.

The Pico joins Wi-Fi, then opens three independent TCP connections and sends
deterministic 4 KiB, 256 KiB, and 16 KiB payloads. The tester independently
checks byte count and CRC. A complete run has `PASS` for Wi-Fi, all three Pico
phases, all three `FAKE PRINTER` records, and the final run. This proves exact
streaming and reconnect behavior without wasting paper.

If Wi-Fi passes but connection fails, check Windows Firewall, confirm the shown
PC address belongs to the same LAN, and disable guest-network/client isolation.
Loopback address `127.0.0.1` cannot work from the Pico.

Packaging preserves manually copied `picoos-lab-*.txt` result logs in the
unpacked kit folder, but deliberately keeps them out of the shareable ZIP.

## One-page physical printer test

1. Find the printer's numeric IPv4 address from its control panel or router.
2. Select **Physical printer — direct PDF**, **PostScript**, **PCL 5e**, or
   **plain text** according to its documented raw-port capabilities.
3. Enter the printer IPv4 address. Port 9100 is fixed.
4. Choose **Run Tests**, verify the warning, and confirm once.

The Pico joins Wi-Fi and streams one small renderer-generated page. A successful
TCP transfer proves connectivity and that the printer accepted all bytes; the
printed page remains the final visual proof that the selected language matches.
This temporary lab screen uses an explicit language because automatic printer
discovery is a separate production-firmware feature still under development.

## SSH identification probe

1. Select **SSH server — identification probe**.
2. Enter the SSH server's numeric IPv4 address. Port 22 is fixed. Selecting a
   non-local test route clears the fake-printer PC address so it cannot be used
   accidentally.
3. Choose **Run Tests**.

The Pico joins Wi-Fi, connects to TCP port 22, reads one bounded SSH transport
identification line, validates `SSH-2.0-` or `SSH-1.99-` syntax, reports the
printable server string, and closes. It does not perform key exchange, accept a
host key, request a username, or attempt authentication. A pass proves only the
loose Pico's Wi-Fi route and the first server-to-client SSH transport bytes; it
does not prove an SSH client or the W5500/PicoCalc route.

## Results and recovery

The live log is also saved to:

`%LOCALAPPDATA%\PicoOS Lab\Results\picoos-lab-YYYYMMDD-HHMMSS.txt`

Use **Open Results Folder** to find it. Send that text file back for diagnosis;
it contains no Wi-Fi password. **Cancel** is cooperative and can interrupt TCP
connection/transfer waits, though the Wi-Fi association call may take up to 30
seconds to return.

To remove the lab image, hold BOOTSEL during USB connection and copy any other
valid standard-Pico-2-W UF2. No onboard configuration file needs removal.

## Developer commands

From the repository root:

```powershell
.\scripts\lab-firmware.ps1
.\scripts\package-lab.ps1
.\scripts\smb-firmware-proof.ps1 -Target pico2w -BareRuntimeLab
```

The first command cross-builds `build\lab-pico2w\picoos-lab.uf2`. The second
builds the statically linked Windows x64 tester and creates
`outputs\PicoOS Lab Kit.zip` with hashes and instructions.

The third command builds a separate recoverable FreeRTOS/CYW43 resource lab.
It deliberately skips every PicoCalc-only peripheral, reports shell-task stack
headroom plus current/minimum FreeRTOS heap over USB, and automatically enters
BOOTSEL after 90 seconds. It measures scheduler/radio plumbing only: it does not
mount SD, authenticate to SMB, run the PicoCalc shell, or validate a transfer.
Do not flash the full experimental shell onto a bare Pico as a substitute; that
image follows PicoCalc peripheral startup and may not enumerate USB there.
