"""Offline integrity check of a coordinated standard-board candidate."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zlib


def verify(root: Path):
    metadata = json.loads((root / 'candidate.json').read_text(encoding='utf-8-sig'))
    assert metadata['target'] == 'standard Pico 2 W' and metadata['flash_layout'] == 4
    major, minor = map(int, metadata['abi'].split('.'))
    abi = (major << 16) | minor
    listed = set()
    for line in (root / 'SHA256SUMS').read_text().splitlines():
        digest, name = line.split('  ', 1)
        path = root / name
        assert path.resolve().is_relative_to(root.resolve()), name
        assert name not in listed and hashlib.sha256(path.read_bytes()).hexdigest().upper() == digest, name
        listed.add(name)
    actual = {p.relative_to(root).as_posix() for p in root.rglob('*')
              if p.is_file() and p.name != 'SHA256SUMS'}
    assert actual == listed
    apps = list((root / 'sdcard/apps').rglob('*.capp'))
    assert len(apps) == metadata['apps'] == 27
    for app in apps:
        data = app.read_bytes()
        minimum, maximum = struct.unpack_from('<II', data, 20)
        assert minimum == abi <= maximum, app.name
        offset = struct.unpack_from('<I', data, 92)[0]
        assert offset + 32 == len(data) and hashlib.sha256(data[:offset]).digest() == data[offset:], app.name
    assert not list((root / 'sdcard').rglob('*.pcu'))
    source = (root / 'PicoOS - SAME LAYOUT UPDATE ONLY.uf2').read_bytes()
    clean = (root / 'PicoOS - CLEAN INSTALL - Pico 2 W.uf2').read_bytes()
    assert clean[:512] == source[:512]
    original = {}
    for offset in range(512, len(source), 512):
        block = source[offset:offset+512]
        address = struct.unpack_from('<I', block, 12)[0]
        assert address not in original
        original[address] = block[32:288]
    assert len(clean) == 512 + 16384 * 512
    for i in range(16384):
        block = clean[512+i*512:1024+i*512]
        address = 0x10000000 + i*256
        assert struct.unpack_from('<8I', block) == (0x0A324655, 0x9E5D5157, 0x2000, address, 256, i, 16384, 0xE48BFF59)
        assert struct.unpack_from('<I', block, 508)[0] == 0x0AB16F30
        assert block[32:288] == original.get(address, b'\xff'*256)
    pcu = (root / 'controller/application-NOT-ACCEPTED.pcu').read_bytes()
    header = struct.unpack_from('<10I', pcu)
    assert header[:3] == (0x46554350, 1, 40) and header[5] == 0x08002000
    assert header[8] == int(metadata['controller_build'], 16)
    assert header[6] == len(pcu)-40 and header[7] == zlib.crc32(pcu[40:])
    assert header[9] == zlib.crc32(pcu[:36])
    initial = (root / 'controller/initial-NOT-ACCEPTED.bin').read_bytes()
    assert len(initial) == 65536 and initial[8192:8192+header[6]] == pcu[40:]
    print(f'PASS: {len(listed)} checksummed files, {len(apps)} ABI{metadata["abi"]} apps, complete clean flash, matching controller payload.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    verify(parser.parse_args().directory)
