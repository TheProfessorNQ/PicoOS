"""Build-only clean 4 MiB Pico 2 W install; never accesses a connected device.

Keep the SDK's RP2350 family-selection prefix, validate every ARM flash block,
then emit the whole flash with unused bytes erased. Old journals, app pins and
bonds cannot survive the intentional development layout change. SD is untouched.
"""
import argparse
from pathlib import Path
import struct

BASE = 0x10000000
FLASH = 4 * 1024 * 1024
CODE_LIMIT = 0x160000
FAMILY = 0xE48BFF59
MAGIC = (0x0A324655, 0x9E5D5157)
END = 0x0AB16F30


def clean(source: bytes) -> bytes:
    if not source or len(source) % 512:
        raise ValueError("invalid UF2 length")
    image = bytearray(b"\xff" * FLASH)
    prefix = bytearray()
    seen = set()
    addresses = set()
    count = None
    for offset in range(0, len(source), 512):
        block = source[offset:offset+512]
        m0, m1, flags, address, size, number, total, family = struct.unpack_from("<8I", block)
        if (m0, m1) != MAGIC or struct.unpack_from("<I", block, 508)[0] != END:
            raise ValueError("invalid UF2 magic")
        if family == 0xE48BFF57 and flags == 0xA000 and address == 0x10FFFF00 and size == 256 and number == 0 and total == 2:
            if prefix or seen:
                raise ValueError("unexpected SDK family prefix")
            prefix.extend(block)
            continue
        if family != FAMILY or flags != 0x2000 or size != 256:
            raise ValueError("not a standard RP2350 ARM flash image")
        if address < BASE or address % 256 or address + size > BASE + CODE_LIMIT:
            raise ValueError("firmware exceeds executable reservation")
        if count is None:
            count = total
        if not total or total != count or number >= total or number in seen or address in addresses:
            raise ValueError("inconsistent/duplicate UF2 block")
        seen.add(number)
        addresses.add(address)
        image[address-BASE:address-BASE+size] = block[32:32+size]
    if not count or len(seen) != count or BASE not in addresses:
        raise ValueError("incomplete firmware image")
    result = prefix
    count = FLASH // 256
    for number in range(count):
        payload = image[number*256:(number+1)*256]
        result.extend(struct.pack("<8I", *MAGIC, 0x2000, BASE+number*256, 256, number, count, FAMILY))
        result.extend(payload)
        result.extend(bytes(220))
        result.extend(struct.pack("<I", END))
    return bytes(result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    data = clean(args.source.read_bytes())
    # Refuse accidental replacement of a previously prepared installation.
    with args.destination.open("xb") as output:
        output.write(data)
    print(f"Prepared {len(data)} bytes; resets all Pico flash, never SD or STM32")
