PicoOS Screenshots

Open PicoOS Screenshots.exe on Windows 10/11 (.NET Framework 4.8).
Connect the Pico's own USB data port using the project's safe power arrangement.
Close other serial logging, Lab Kit and file-transfer clients using that port.
Select the Calc's COM port, then Capture. Capture pauses foreground drawing for
several seconds. The image appears only after its checksum is verified.
Save PNG saves the original 320 x 320 pixels. Copy puts the image on the clipboard.
Cancel or failure retains the previous image. No keystrokes, uploads, printing,
firmware changes or network connections are performed by this application.

Everyday firmware must include the screenshot service. Capture is not video and
cannot measure flicker, tearing, brightness or physical-panel appearance.
If another tool owns the port, close it before retrying. If a capture is cancelled,
allow the device to complete/expire its session before starting another capture.
Source: tools/screenshot-viewer/PicoScreen.cs. Build: scripts/screenshot-viewer.ps1.
