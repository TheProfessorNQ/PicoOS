# Isolated PicoCalc W5500 probe

This separate Pico 2 W USB firmware exercises the actual `AlignedW5500Spi`
driver. It temporarily replaces the launcher. It does not enable ordinary
PicoOS Ethernet, use the SD card, or test PSRAM coexistence. Explicit `TCP`
also exercises the existing W5500 Device/TcpStream on a direct PC connection.

Wiring: W5500 V to J703 3.3 V, G to GND, SCK to GP21, MO to GP2,
MI to GP3, CS to GP5, RST to GP28; INT unconnected. GP20 keeps the
mainboard PSRAM deselected. Do not use the RP2040 lab firmware's different
mapping. Check wiring unpowered before attaching; keep Ethernet disconnected
for these initial tests. Remove batteries before the established dual-USB
development setup.

Build from the repository root in PowerShell:

```powershell
.\scripts\w5500-picocalc-probe.ps1 -Action Build
```

Artifact: `build/w5500-picocalc-probe/picoos-w5500-picocalc.uf2`.
Deployment is deliberately separate: back up flash, verify the load, and compare
the app-storage region before reboot. Preserve a known-good launcher UF2 for
restoration. The script does not flash automatically.

```powershell
.\scripts\w5500-picocalc-probe.ps1 -Action Info -Port COM11
.\scripts\w5500-picocalc-probe.ps1 -Action Probe100K -Port COM11
# Only after the first probe passes:
.\scripts\w5500-picocalc-probe.ps1 -Action Probe1M -Port COM11
```

No probing occurs at boot. Each explicit probe performs GP28 reset, requires
VERSIONR=04 before writing registers, repeats identification 256 times, writes
and reads a four-byte volatile gateway pattern, then verifies hardware reset
clears it. PHY status is read without configuring networking or opening a
socket. Cleanup releases the bus/profile. Success is exactly
`W5500P DONE result=0 close=0 revoke=0`.

A failure or timeout stops the host script; preserve its log and investigate
instead of automatically retrying or changing pin assignments. Restore the
launcher after testing. Passing this probe establishes only isolated low-speed
SPI/register/reset operation, not Ethernet traffic, power under link load,
shared PSRAM operation, or general OS activation.

## Direct Ethernet test after identification/reset passes

Connect W5500 to a PC USB Ethernet adapter. The PC test interface must already
have 192.168.50.1/24; this helper does not change adapter or firewall settings.
It binds TCP 19000 only on that address and accepts only peer 192.168.50.2.
Permit that narrowly scoped inbound connection if the local firewall blocks it.
Do not repurpose the PC's work/instrument network interfaces.

```powershell
.\scripts\w5500-picocalc-network-test.ps1 -Port COM11
```

The explicit USB TCP request resets/probes the chip, sets test IP 192.168.50.2
with no gateway, waits for link, then connects to the PC. It sends 65,537 bytes
of a deterministic pattern. The PC independently checks every byte and returns
each XOR 0xA5; the Pico checks every returned byte. Device chunks (512), PC
chunks (127) and device receive capacity (73) differ deliberately. The total
crosses the 16 KiB socket-buffer and 16-bit pointer boundaries. No stream
operation relies on packet boundaries. Every driver call takes/releases a bus
operation; polling sleeps occur outside ownership. Transfer and host waits are
bounded, watchdog remains serviced, and socket/bus cleanup is reported.

Normal firmware remains locked after a successful diagnostic. This proof alone
does not validate rail voltage under load, signal margins, PSRAM coexistence,
full resident scheduling, or long-duration operation.

Where Windows filters the PowerShell listener, the existing dedicated listener
also supports `--pattern` (default remains the older PING/PONG test). Build the
`picoos-w5500-listener` host target, start it with `--pattern`, then run the
network script with `-ExternalListener`. Require BOTH the script's Pico PASS
and native listener `W5500 PATTERN PASS host_verified=65537 expected=65537`
with exit zero. The external-listener script cannot establish host verification
by itself. The native listener uses the same bound address and checks the peer;
it has bounded network waits and exits after one exchange.

The TCP diagnostic retains its Device/TcpStream objects across commands to
preserve the driver's source-port sequence, matching the resident owner. It
also waits for two seconds of continuously reported PHY link after reset.
An earlier diagnostic recreated the stream per command and immediately reused
the same TCP four-tuple; its failed repeat is not conclusive hardware evidence.
