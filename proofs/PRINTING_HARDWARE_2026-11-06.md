# Loose Pico 2 W Wi-Fi printing and transport proof — 2026-11-06

Scope: a loose standard Raspberry Pi Pico 2 W running the separate PicoOS lab
UF2, communicating over Wi-Fi with one physical raw-port-9100 printer. This is
not integrated PicoCalc or production-firmware validation.

Source log:
`outputs/PicoOS Lab Kit/picoos-lab-20261106-131841.txt`

Source-log SHA-256:
`81252765FE1686AAC105F579A164AF9D0D018CEC78C497C4CFE09D68B5AA0BE5`

Exact-transfer source log:
`outputs/PicoOS Lab Kit/picoos-lab-20261106-135501.txt`

Exact-transfer log SHA-256:
`7ECA25FFE6192EA83AA2B77254439810C46963FEBDE6DCC613430CE331D89D01`

The source log contains no Wi-Fi credentials. The printer model was not
recorded, so this evidence applies to the tested device rather than every
printer implementing these languages.

## Recorded transport results

| Route | Wi-Fi | TCP/render result | Bytes | User-observed page |
|---|---:|---:|---:|---|
| Direct PDF | PASS | PASS | 11,339 | Color graphical report |
| PostScript Level 2 | PASS | PASS | 15,240 | Color graphical report |
| PCL5e | PASS | PASS | 17,196 | Solid-black graphical report |
| Plain text | PASS | PASS | 168 | Plain-text report |

The first Wi-Fi association took about six seconds. Later runs reused the
association and reported Wi-Fi success immediately. PostScript, PCL5e, and
plain text were submitted successively through one serial connection, proving
that changing the route and running again does not require a USB reconnect.

The PCL5e result is expected for the current renderer. It deliberately emits
one-bit monochrome rectangular rules and vector glyphs; non-white semantic
colors become black rather than grayscale. PDF and PostScript preserve the
semantic RGB colors and are therefore preferred when both are advertised.

## Exact PC-listener results

The corrected tester selected the routed Wi-Fi host address `192.168.2.6`, not
the isolated `10.0.0.1` instrument interface. The Pico and Windows listener
independently reported matching sizes and CRCs for all three connections:

| Stage | Bytes | Expected/reported CRC | Pico | PC listener |
|---|---:|---:|---:|---:|
| Small | 4,096 | `F69E59CC` | PASS | PASS |
| Large | 262,144 | `21E30209` | PASS | PASS |
| Reconnect | 16,384 | `9715AF0D` | PASS | PASS |

The large transfer completed in about four seconds. The reconnect job opened
and completed after the large job's connection closed, and the final run status
was PASS. This proves exact payload integrity, bounded 256 KiB streaming, and
successive raw-TCP connection setup on the tested loose Pico/Wi-Fi/PC path.

## What remains unproven

- Automatic discovery and capability inference were not exercised; the user
  explicitly chose each language and entered the target address.
- Disconnect, cancellation during an active job, sleep/wake, larger documents,
  and profile persistence remain production-service gates.
- The printer model, firmware, and advertised service records remain to be
  captured during discovery work.
