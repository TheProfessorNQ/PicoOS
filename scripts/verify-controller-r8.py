"""Verify the private STM32F103R8T6 first-install image without accessing hardware."""
import argparse
import struct
from hashlib import sha256
from pathlib import Path
from zlib import crc32


def check(condition, message):
    if not condition:
        raise SystemExit(message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("resident", type=Path)
    parser.add_argument("pcu", type=Path)
    args = parser.parse_args()
    image, resident, pcu = (path.read_bytes() for path in (args.image, args.resident, args.pcu))
    check(len(image) == 65536, "Expected one 64 KiB image")
    check(8 <= len(resident) <= 8192, "Invalid loader size")
    # Both parts use the same image length and metadata. Pin the actual R8
    # loader for this distribution so even a complete CKS image is rejected.
    check(sha256(resident).hexdigest() ==
          "9b036db2bf6a997553934daa750da5ddf285643f198d592c467d7a41a4362358",
          "Wrong resident for this R8 release")
    check(image[:8192] == resident.ljust(8192, b"\xff"), "Resident or padding mismatch")
    app = pcu[40:]
    check(8 <= len(app) <= 55 * 1024, "Invalid application size")
    build = 0x53540114
    check(struct.unpack_from("<10I", pcu) ==
          (0x46554350, 1, 40, 0x410, 1, 0x08002000, len(app), crc32(app), build, crc32(pcu[:36])),
          "Invalid PU/1 package")
    check(image[8192:64512] == app.ljust(55 * 1024, b"\xff"), "Application or padding mismatch")
    for code, base in ((resident, 0x08000000), (app, 0x08002000)):
        stack, reset = struct.unpack_from("<II", code)
        check(0x20000000 < stack <= 0x20005000 and stack % 8 == 0, "Invalid stack vector")
        check(reset & 1 and base < reset < base + len(code), "Invalid reset vector")
    page = image[64512:]
    check(struct.unpack_from("<8I", page) ==
          (0x31554350, 1, 0x410, len(app), crc32(app), build, crc32(page[:24]), 0xA55A3CC3)
          and page[32:] == b"\xff" * 992, "Invalid commit page")
    print(f"STM32F103R8T6 build {build:08X}, {len(resident)} loader bytes, "
          f"{len(app)} application bytes, SHA256 {sha256(image).hexdigest()}")


if __name__ == "__main__":
    main()
