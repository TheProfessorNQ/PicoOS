# USB recognition follow-up — 2026-11-24

Final acceptance PASS: after the corrected firmware/package installation, user
reported mouse operation on the development PC as "looking real good" and typed
that report from Calc, then reported "Confirmed to be working on suspect PC!".
Close the reported Code43 invalid-configuration/Keyboard Enable issue. No new
device operation or driver installation was performed during this acceptance
recording. This validates the delivered correction on those PCs; it does not
establish a universal explanation for all USB driver/host differences. Prior
pending observations below document the investigation, not current blockers.

User retested the installed keyboard-suspend correction on the affected offline
computer: Keyboard still cannot enable and Windows says unrecognized device.
User subsequently supplied Code43: "The USB device returned an invalid USB
configuration descriptor." Windows version is still unknown. This strongly
supports investigating our descriptor defect, but is not proof that interface
ordering is its sole cause. Do not blame the host or dismiss driver differences
between PCs; no HID driver download is normally needed for standard input.
The previous suspend correction did not resolve this reported failure.

Windows supplies HID keyboard/mouse drivers; no vendor driver download is
normally required for those interfaces. PicoOS is a composite device with CDC
and vendor-reset interfaces as well; a driver problem on one function must be
distinguished from failure to enumerate the device at all.

Source inspection found an independent descriptor defect: HID interfaces were
emitted before lower-numbered CDC/reset interfaces. Installed keyboard-only
firmware used3,0,1,2; the initial mouse candidate used3,4,0,1,2. Windows documents
interface descriptors in interface-number/alternate-setting order. Corrected
order is0,1,2,3,4. Interface numbers/endpoints and reset MS OS descriptor mapping
remain unchanged; HID class instances are still keyboard0 and mouse1. The pinned
SDK reset driver consumes only its own9-byte interface, so it does not hide the
following HID descriptors. Device revision advances0222 to0223.

Added `scripts/check-usb-descriptors.ps1` to normal firmware build checks. It
reads descriptor symbols from the linked ELF and bytes from the binary, checking
chain bounds, lengths, interface order/count, IAD placement and unique endpoints.
It rejects the preceding candidate with `expected 0, got 3`; corrected binary
passes with five ordered interfaces/five endpoints/134-byte configuration.

Standard Pico2W everyday build/stack/flash/libc gates PASS, resident1312244B,
libc49176B. No ABI/app/controller/dependency change beyond the already-built
Mouse Mode candidate. No device or host USB settings accessed. No hardware
enumeration acceptance claimed. Build log: build/usb-enumeration-order-build.log.
Corrected UF2 SHA256:
`72C8B76DAC3ABE55C0C2B60470A7634611EAA1C6DA1F1F0B55D80C03FB44838A`.

Current staged candidate: `outputs/PicoOS Mouse Mode + USB Fix - 2026-11-24`.
The user returned the device and authorized pending updates. Next: install the
corrected matching Pico/apps and combine
recognition/typing/mouse check. A host Code43 descriptor failure and Code28 missing
driver imply different investigations; avoid speculative driver installation.

Primary references:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/hid/keyboard-and-mouse-hid-client-drivers
- https://learn.microsoft.com/en-us/windows-hardware/drivers/usbcon/usb-configuration-descriptors
- https://learn.microsoft.com/windows-hardware/drivers/usbcon/case-study--troubleshooting-an-unknown-usb-device-by-using-etw-and-netmon

## Installation after return

User explicitly returned the Calc and authorized pending updates. Screenshot
confirmed launcher, no foreground app. Initial package upload was rejected by
the installed ABI0.27 package validator (VALIDATION_OR_IO); Stat confirmed the
old107984-byte BOOTP package/hash intact. Switched to firmware-first installation.

Corrected UF2 above flashed and readback verified. Startup: display/keyboard/
radio/storage ready, watchdog_reboot=no, boot_fault=0, safe_mode=no; controller
53540111 unchanged. Windows PnP reports Composite, serialCOM11, resetMI02,
keyboardMI03 and mouseMI04 all OK/error0 on the development computer. This does
not establish acceptance on the affected computer.

All28 coordinated packages uploaded/commit-hash-verified, then their transfer
evidence matched staged byte lengths/hashes. Keyboard0.3.0 is91488B,
SHA507BD925FDD46910AFA610509CE6D993874ED55ECF83C9E1090D142EA928C675.
Final screenshot shows ordinary launcher icons; no active transfer/capture left.
Logs: build/mouse-install-firmware.log, mouse-install-startup.log,
mouse-install-packages.log, mouse-install-pnp.txt, mouse-install-verification.txt;
screenshots build/mouse-install-before.png and mouse-install-after.png.
No controller reflash, host input injection or user-data/settings replacement.

Next is one grouped affected-PC recognition/typing/mouse/click/drag/pause retry.
Internet availability alone is not a diagnosis; the user correctly noted that
different PCs may have different installed drivers. The exact Code43 identifies
configuration rejection, and ordering is corrected, but retry is still required.
