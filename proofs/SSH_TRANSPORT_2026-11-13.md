# SSH Transport Reachability Proof — 2026-11-13

This record covers a controlled Raspberry Pi/Linux OpenSSH host reached from
Windows and from an isolated loose standard Raspberry Pi Pico 2 W laboratory
image. It establishes a real future interoperability target and proves the
production Wi-Fi app stream, RP2350 secure entropy, and selected SSH dependency
can complete an authenticated PTY session. It does not claim that the SSH
Terminal app or PicoCalc hardware is complete.

## Controlled host

- Numeric IPv4 address: `192.168.2.58`.
- Server identification: `SSH-2.0-OpenSSH_10.0p2 Debian-7`.
- Public host-key fingerprint observed by Windows OpenSSH:
  `SHA256:rhorCvK8ZixX4h4Ay7++RKmidrgqeR2bb7Cjzeu4FjA`.
- ECDSA P-256 host-key fingerprint independently observed by a forced Windows
  handshake and pinned by the Pico laboratory:
  `SHA256:ZCtVuI8aF2nwEhxd8dYuO9OUNLW7fE/eFVxi/CdzhUk`.
- Advertised authentication methods: public key and password.

The fingerprint is recorded as evidence, not silently trusted as a future
known-host entry. It must be verified independently again when the SSH app is
implemented.

## Windows no-credential negotiation

Windows reached TCP port 22 over interface `Wi-Fi 4` from `192.168.2.6`. A
batch-mode probe requesting no authentication completed SSH transport
negotiation with:

- key exchange: `curve25519-sha256`;
- server host key: `ssh-ed25519`;
- cipher: `chacha20-poly1305@openssh.com`; and
- compression: none.

It then stopped at the expected `Permission denied (publickey,password)`
boundary. No usable username credential, password, key authentication, PTY,
shell, or remote command was supplied. A separate Windows `ssh-keyscan`
invocation did not interoperate with the server's preferred
`sntrup761x25519-sha512@openssh.com` path, while ordinary OpenSSH successfully
fell back to the mutually supported Curve25519 suite. This is useful library
selection evidence: the Pico client need not implement every advertised KEX,
but must negotiate a modern mutually supported suite correctly.

## Loose Pico 2 W identification probe

The isolated `picoos-lab` firmware was extended with an `ssh` test route. It
uses a fixed TCP port 22, receives at most 255 identification bytes, accepts
only printable `SSH-2.0-` or `SSH-1.99-` lines, and rejects malformed or
overlong input. It does not send credentials and stops before key exchange.

On the user's loose standard Pico 2 W on `COM10`, the tester recorded:

```text
PICOOS-LAB|1|WIFI|PASS
PICOOS-LAB|1|SSH_BANNER|BEGIN|port=22
PICOOS-LAB|1|SSH_BANNER|PASS|server=SSH-2.0-OpenSSH_10.0p2 Debian-7
PICOOS-LAB|1|RUN|PASS
```

The laboratory UF2 SHA-256 was:

`12FF4582F8BEE6D33D770EE3AB2E5211D967904B296C6831E8189D922FA0D5C1`

The full saved result remains under the tester's LocalAppData results folder;
Wi-Fi credentials are never written to that log.

## Production stream and authenticated SSH proof

The lab then switched from its banner-only socket to the production
`WifiTcpStreamBackend` and ABI-shaped `CalcTcpStreamApi`. It linked official
libssh2 commit `e75fa9a539d21e82d4920c126662e36984e97d61` through its mbedTLS
backend and supplied entropy only through ABI 0.20's RP2350 TRNG provider. The
official source archive SHA-256 is
`01A1BD088EE9C9EE6461F0AA5CAEDABE270F381B9AC6867799EFF6943AF226DC`.

The algorithm allowlist was limited to ECDH P-256, ECDSA P-256, AES-GCM/CTR,
and HMAC-SHA2. The loose Pico verified the pinned ECDSA fingerprint before
authentication, used a test password without emitting it, opened an xterm PTY,
executed a harmless fixed command, verified the exact marker, and disconnected:

```text
PICOOS-LAB|1|WIFI|PASS
PICOOS-LAB|1|SSH_AUTH|BEGIN|port=22 host-key=ecdsa-p256
PICOOS-LAB|1|SSH_AUTH|PASS|result=0 lib=0 verified=yes auth=yes pty=yes command=yes kex=ecdh-sha2-nistp256 hostkey=ecdsa-sha2-nistp256 cipher=aes256-gcm@openssh.com
PICOOS-LAB|1|RUN|PASS
```

The entire configuration, Wi-Fi connection, handshake, verification,
authentication, channel, command, and cleanup sequence then passed ten
consecutive reconnect cycles. The test harness reads local credential sources
without printing them. Firmware erases the decoded SSH password immediately
after the attempt and clears the serial command buffer after dispatch.

The final authenticated lab UF2 SHA-256 was
`12B5EDC9FD8A51AF05B6B019225DE91589A2B943817870323ADE4234209AFAF7`.
The normal lab measured 393,856 text / 63,980 BSS bytes; the SSH lab measured
695,648 text / 74,472 BSS bytes, a delta of 301,792 flash and 10,492 static RAM
bytes. This supports app-linked managed-XIP placement instead of resident SSH.

## Verification

- Debug host/simulator suite: 91/91 tests passed.
- Standard Pico 2 W laboratory firmware: configured and cross-built.
- UF2 load/verify/reboot on the attached loose Pico 2 W: passed.
- USB handshake after flashing: `HELLO|PASS|board=pico2w`.
- Live CYW43/TCP connection to `192.168.2.58:22`: passed.
- Bounded server-identification validation: passed against the controlled host.
- Production Wi-Fi `CalcTcpStreamApi` route: passed.
- RP2350 hardware entropy through the mbedTLS bridge: passed.
- Pinned ECDSA host-key verification: passed.
- Password authentication, xterm PTY allocation, remote marker verification,
  cleanup, and ten consecutive reconnect cycles: passed. The final image with
  nonblocking channel/session-free retries then passed three additional cycles.
- Packaged laboratory kit 0.3 SHA-256:
  `090D77DC68792548D2EB4DD0F0C4B9D4FD87D724BB16A17314EE57D3DB2BA419`.
- Packaged Windows tester SHA-256:
  `496719FD1B37A901240DEA7BB3834830B83AAB023CA74D276D036339DC01C306`.

## What remains

This proof does **not** close:

- the user-facing SSH Terminal app, terminal emulation, profile/known-host UI,
  or interactive shell workflow;
- public-key authentication, rekey, keepalive, or long-session stress;
- W5500/J703/PicoCalc transport activation or resilience;
- password or private-key storage policy; or
- PicoCalc runtime SRAM/XIP high-water measurement for the final app.

The production capability gates remain unchanged.
