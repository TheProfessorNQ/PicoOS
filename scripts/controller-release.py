"""Build the public, controller-only corresponding-source archive and signed descriptor body."""
from pathlib import Path
import hashlib
import json
import struct
import sys
import zipfile
import zlib

root = Path(__file__).resolve().parents[1]
dest = Path(sys.argv[1]).resolve()
pcu = (dest / 'controller-update.pcu').read_bytes()
combined = (dest / 'initial-install.bin').read_bytes()
resident = (root / 'build/stm32-resident-updater/resident-NOT-ACCEPTED.bin').read_bytes()
app = (root / 'build/stm32-stock-updatable-proof-output/picocalc_keyboard.ino.bin').read_bytes()
build = int(dest.name, 16)
crc = zlib.crc32(app)
def require(ok, msg):
    if not ok:
        raise SystemExit(msg)
require(build >> 8 == 0x535401 and 256 <= len(app) <= 55 * 1024 and len(app) % 2 == 0,
        'Unsupported controller layout')
require(pcu[40:] == app and struct.unpack_from('<10I', pcu) ==
        (0x46554350, 1, 40, 0x410, 1, 0x08002000, len(app), crc, build, zlib.crc32(pcu[:36])),
        'PCU image or header differs from build')
meta = struct.pack('<6I', 0x31554350, 1, 0x410, len(app), crc, build)
meta += struct.pack('<2I', zlib.crc32(meta), 0xA55A3CC3)
require(combined == resident.ljust(8192, b'\xff') + app.ljust(55 * 1024, b'\xff') +
        meta.ljust(1024, b'\xff'), 'ROM image or manifest differs from PCU')
require(struct.pack('<I', build) in app, 'Application does not contain build identity')
descriptor = b'PCCTRL01' + struct.pack('<II', build, len(pcu)) + hashlib.sha256(pcu).digest()
(dest / 'descriptor-body.bin').write_bytes(descriptor)
lock = json.loads((root / 'dependencies.lock.json').read_text())
local = lock['local_dependencies']
pins = {k: local[k] for k in ('arduino_cli','stm32_arduino_core','stm32_xpowers','stm32flash')}
ref = 'clockworkpi_picocalc_hardware'
entries = {}
def add(name, data):
    if name in entries:
        raise ValueError(name)
    entries[name] = data
def add_file(p, name=None):
    add(name or p.relative_to(root).as_posix(), p.read_bytes())
for p in sorted((root / 'controller').rglob('*')):
    if p.is_file() and p.suffix in {'.h','.hpp','.c','.cpp','.ino','.ld','.json','.properties','.md','.txt'}:
        add_file(p)
for name in ('stm32-firmware.ps1','stm32-updater-build.ps1','stm32-backup-verify.ps1'):
    add_file(root/'scripts'/name)
add_file(root/'docs/CONTROLLER-SOURCE-BUILD.md','BUILD.md')
add_file(root/'docs/CONTROLLER-PUBLIC-INSTALL.md','INSTALL.md')
add('dependencies.lock.json',json.dumps({'local_dependencies': pins, 'reference_dependencies':
    {ref: lock['reference_dependencies'][ref]}}, indent=2).encode())
core = pins['stm32_arduino_core']
tools = {t['name']:t for t in core['transitive_tools']}
for name, digest in [('STM32-'+core['version']+'.tar.bz2',core['archive_sha256']),
                     ('CMSIS-'+tools['CMSIS']['version']+'.tar.bz2',tools['CMSIS']['archive_sha256'])]:
    data=(root/'.downloads/arduino-staging/packages'/name).read_bytes()
    require(hashlib.sha256(data).hexdigest().lower()==digest.lower(), 'Unexpected core/CMSIS archive')
    add('upstream/'+name,data)
xp = root / pins['stm32_xpowers']['install_directory']
for p in sorted(xp.rglob('*')):
    rel = p.relative_to(xp)
    if p.is_file() and (rel.parts[0] == 'src' or (len(rel.parts)==1 and
            (p.name.lower().startswith(('license','copying','readme')) or p.name=='library.properties'))):
        add_file(p,'upstream/XPowersLib/'+rel.as_posix())
require(any(k.lower().startswith('upstream/xpowerslib/license') for k in entries),'XPowers license missing')
original = root / lock['reference_dependencies'][ref]['install_directory'] / 'Code/picocalc_keyboard'
for f in json.loads((root/'controller/stock/upstream.json').read_text())['files']:
    data=(original/f['name']).read_bytes()
    require(hashlib.sha256(data).hexdigest().lower()==f['sha256'].lower(),'Unexpected original keyboard source')
    add('upstream/clockworkpi/'+f['name'],data)
compiler = root / pins['arduino_cli']['data_directory'] / 'packages/STMicroelectronics/tools/xpack-arm-none-eabi-gcc' / tools['xpack-arm-none-eabi-gcc']['version']
license_file=next((compiler/'distro-info/licenses').glob('binutils-*/COPYING3'))
add_file(license_file,'COPYING')
with zipfile.ZipFile(dest/'controller-source.zip','w') as z:
    for name, data in sorted(entries.items()):
        z.writestr(zipfile.ZipInfo(name),data, compress_type=zipfile.ZIP_STORED if name.endswith('.bz2') else zipfile.ZIP_DEFLATED)
print(f'{build:08X}: both images verified, identical {len(app)}-byte application, {len(entries)} public source files/archives.')
