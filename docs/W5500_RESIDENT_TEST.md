# Restricted W5500 resident SSH test

**2026-11-19 everyday handoff:** the explicit `scripts/everyday-firmware.ps1`
profile now enables W5500 and saved Wi-Fi together. It selects linked Ethernet
or Wi-Fi once per app launch, retaining that provider until exit. Static shop
IP is 192.168.2.237; DHCP and shared PSRAM remain deferred. Installed/readback
and startup checks pass, Wi-Fi SSH app admission is observed; the user's prior
wired SSH/CEC success is accepted without repetition. This supersedes older
statements below that all ordinary wired activation remains locked, but does
not close unrelated release gates. See [Everyday firmware](EVERYDAY_FIRMWARE.md).

This is a standard Pico 2 W test mode, not a general Ethernet release. The
actual PicoCalc aligned wiring has passed isolated SPI/reset and two complete
65,537-byte exchanges. Resident SSH, long-duration operation, supply margin
and concurrent PSRAM remain acceptance work.

Build with `scripts/firmware.ps1 -ValidationFeatures wired` and an exact current
`-Stage2FixtureHeader`. `-RemoteUiTest` is supported for this restricted mode.
The output directory is `build/firmware-pico2w-validation-wired-remote-ui` when
remote UI is selected. Normal builds still leave wired activation disabled.

The test mode:

- Selects the aligned W5500 bus profile: clock GP21, MO GP2, MI GP3, CS GP5,
  reset GP28; PSRAM CS GP20 stays inactive.
- Explicitly resets and identifies W5500 before configuring it at approximately
  1 MHz. The resident owner persists across app sessions and releases sockets
  on app return. It does not wait for link during boot; use Diagnostics to
  check link before connecting.
- Holds the Wi-Fi chip disabled and provides no Wi-Fi TCP fallback. Saved Wi-Fi
  profiles remain untouched. SSH/TCP apps use the existing TCP ABI unchanged.
- Omits the mainboard-memory provider, so apps cannot acquire PSRAM. Sharing is
  a later test, not implicitly enabled by the aligned profile name.
- Retains package/ABI/integrity/recovery gates and exact app admission. This
  mode does not permit persistent pin/defrag mutations or enable printing/SMB.

## Test settings

Only this mode reads `/shared/w5500-test.cfg`, allowing ordinary verified USB
transfer without granting access to protected system configuration. The same
bounded static-IP parser is used; missing/invalid settings leave TCP unavailable
rather than falling back to Wi-Fi. Settings take effect at boot. Ordinary
firmware continues to use protected `/picoos/wired.cfg` with activation locked.

User-selected shop-network configuration for 2026-11-19:

```ini
mode=static
ipv4=192.168.2.237
subnet=255.255.255.0
gateway=192.168.2.1
```

DHCP is not implemented yet. Do not use this shop-network address on the direct
PC cable's 192.168.50.0/24 subnet and expect it to reach the Raspberry Pi.

After the update is finished, disconnect both USB cables before installing
batteries. Connect W5500 to the shop LAN and power on. F1 opens resident
Diagnostics; F2 switches to wired status. Confirm address 192.168.2.237,
MODULE READY and LINK UP (the adapter may need time to negotiate). F1 returns
home. Open SSH Terminal, use the existing Raspberry Pi profile at
192.168.2.58:22, and connect normally. User's intended command is `tv -on`.

Preserve host-key checks and saved credentials. Report exact errors and the
last stage reached; failure is not proof that the wiring is bad. On return to
USB testing, power off/disconnect and remove batteries before using Pico USB.

The original remote storage firmware is retained for rollback. Wired test
success must be recorded separately from ordinary activation and PSRAM sharing.

## Installed checkpoint, 2026-11-19

Final remote wired UF2 SHA256:
`5DB3077252711D3E22AC322D7F37EE78C33D979E9F81FF768041D26AC02B85CA`.
BIN 1,083,820 bytes; libc headroom 84,580 bytes; stack and flash-safety audits
pass. Seven targeted W5500/aligned/expansion host suites pass, including the
new explicit startup-reset path. Full deployment backup/readback confirms app
flash unchanged (FEB16313...F8ED71).

Actual OS boot has display/keyboard/SD ready, radio disabled, fault0 and no
safe mode. Wired diagnostics shows IP192.168.2.237, MODULE READY and LINK UP.
SSH launches from its existing PINNED-XIP package, shows the saved
192.168.2.58:22 profile, and F10 returns status0/app0. Wi-Fi stays down.
No connection was attempted over the mismatched direct-PC subnet.
User subsequently reported successful SSH through the W5500 to the Raspberry
Pi and successfully turning on the TV through CEC. This passes the requested
end-to-end shop-LAN SSH/command checkpoint on the installed wired-only image.
The planned setup was battery power; this result is user-reported, not a USB
trace or an independent supply measurement. No remote input or firmware update
was performed when recording acceptance. DHCP, long-duration/recovery tests,
supply margin and simultaneous PSRAM remain separate work.
Evidence: `build/w5500-resident-20261119/`; test UF2 copied to
`outputs/PicoOS W5500 SSH Test - Pico 2 W.uf2`. Calc was left at root launcher
before handoff; its state after the user's SSH test has not been observed.
