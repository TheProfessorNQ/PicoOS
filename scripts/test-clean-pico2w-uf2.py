import importlib.util
from pathlib import Path
import struct
import unittest

spec = importlib.util.spec_from_file_location("clean", Path(__file__).with_name("clean-pico2w-uf2.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


def block(address=m.BASE, number=0, count=1):
    return struct.pack("<8I", *m.MAGIC, 0x2000, address, 256, number, count, m.FAMILY) + bytes(range(256)) + bytes(220) + struct.pack("<I", m.END)


class Tests(unittest.TestCase):
    def test_entire_flash_and_exact_firmware(self):
        output = m.clean(block())
        self.assertEqual(len(output), m.FLASH * 2)
        for i in range(m.FLASH // 256):
            part = output[i*512:(i+1)*512]
            self.assertEqual(struct.unpack_from("<8I", part), (*m.MAGIC, 0x2000, m.BASE+i*256, 256, i, m.FLASH//256, m.FAMILY))
            self.assertEqual(part[32:288], bytes(range(256)) if i == 0 else b"\xff"*256)
            self.assertEqual(struct.unpack_from("<I", part, 508)[0], m.END)

    def test_refuses_wrong_layout_missing_duplicate_or_truncated(self):
        for source in (b"", block()[:-1], block(count=2), block()+block(), block(m.BASE+m.CODE_LIMIT), block(m.BASE+1)):
            with self.assertRaises(ValueError):
                m.clean(source)

    def test_sdk_prefix_is_preserved(self):
        prefix = bytearray(block(0x10FFFF00))
        struct.pack_into("<I", prefix, 8, 0xA000)
        struct.pack_into("<II", prefix, 24, 2, 0xE48BFF57)
        self.assertEqual(m.clean(bytes(prefix)+block())[:512], prefix)


unittest.main()
