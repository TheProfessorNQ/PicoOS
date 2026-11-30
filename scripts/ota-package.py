"""Build a sparse one-time Pico 2 W USB bootstrap and its signed OTA payload."""
from pathlib import Path
import argparse
import json
import hashlib
import struct
import subprocess
import tomllib
import uuid
import zipfile

BASE = 0x10000000
OS = 0x10000
END = 0x160000
RECEIPT = 0x172000
M0, M1, ARM, TAIL = 0x0a324655, 0x9e5d5157, 0xe48bff59, 0x0ab16f30


def read_image(directory, name, origin, limit):
    binary = (directory / (name+'.bin')).read_bytes()
    raw = (directory / (name+'.uf2')).read_bytes()
    if not 4096 <= len(binary) <= limit-origin or len(raw) % 512:
        raise ValueError(f'{name}: invalid size')
    blocks = {}
    prefix = b''
    for i in range(0, len(raw), 512):
        block = raw[i:i+512]
        m0,m1,flags,addr,size,number,total,family = struct.unpack_from('<8I', block)
        if (m0,m1) != (M0,M1) or struct.unpack_from('<I',block,508)[0] != TAIL:
            raise ValueError('invalid UF2')
        if (flags,addr,size,number,total,family)==(0xa000,0x10ffff00,256,0,2,0xe48bff57) and i==0:
            prefix=block
            continue
        if (flags,size,family)!=(0x2000,256,ARM) or addr in blocks or addr%256 or not BASE+origin<=addr<BASE+limit:
            raise ValueError(f'{name}: incompatible UF2 target or address')
        blocks[addr]=block[32:288]
    expected=(len(binary)+255)//256
    if len(blocks)!=expected or b''.join(blocks[BASE+origin+n*256] for n in range(expected))[:len(binary)]!=binary:
        raise ValueError(f'{name}: binary and UF2 disagree')
    return binary, prefix


def app_archive(root):
    records=[]
    ids=set()
    validator=root/'build/host-release/tools/capp-pack/capp-pack.exe'
    for manifest in sorted((root/'apps').glob('*/app.toml')):
        slug=manifest.parent.name
        package=root/'build/apps-pico2w/packages'/(slug+'.capp')
        subprocess.run([str(validator),'validate',str(package)],check=True,stdout=subprocess.DEVNULL)
        info=tomllib.loads(manifest.read_text(encoding='utf-8-sig'))
        identity=uuid.UUID(info['id']).bytes
        data=package.read_bytes()
        if len(slug)>32 or not slug.isascii() or not all(c.islower() or c.isdigit() or c=='-' for c in slug):
            raise ValueError('invalid app slug')
        if identity in ids or data[:4]!=b'CAPP' or data[28:44]!=identity:
            raise ValueError(f'{slug}: mismatched or duplicate app ID')
        ids.add(identity)
        diagnostic=slug in {'accessory-conformance', 'audio', 'ble-data-check', 'buffered-memory', 'c-api', 'controls', 'display-input', 'files', 'hello', 'lifecycle', 'network-export', 'pdf-maker', 'resource-check', 'settings', 'shared-memory-network', 'time'}
        records.append(struct.pack('<BBI',int(diagnostic),len(slug),len(data))+identity+
                       hashlib.sha256(data).digest()+slug.encode('ascii')+data)
    if not 1<=len(records)<=128: raise ValueError('invalid app inventory')
    return struct.pack('<H',len(records))+b''.join(records)

def third_party_notices(root):
    deps=json.loads((root/'dependencies.lock.json').read_text())['local_dependencies']
    sdk=root/deps['pico_sdk']['install_directory']
    files={
        'Pico SDK':sdk/'LICENSE.TXT',
        'BTstack on Pico 2 W':sdk/'src/rp2_common/pico_btstack/LICENSE.RP',
        'CYW43 driver on Pico 2 W':sdk/'lib/cyw43-driver/LICENSE.RP',
        'micro-ecc':sdk/'lib/btstack/3rd-party/micro-ecc/LICENSE.txt',
        'TinyUSB':sdk/'lib/tinyusb/LICENSE',
        'lwIP':sdk/'lib/lwip/COPYING',
        'Mbed TLS':sdk/'lib/mbedtls/LICENSE',
        'FreeRTOS':next((root/'.deps').glob('FreeRTOS-Kernel-*/LICENSE.md')),
        'libssh2':root/deps['libssh2']['install_directory']/'COPYING',
        'Newlib':root/'apps/calculator/licenses/newlib.txt',
    }
    notices=['PicoOS standard Pico 2 W binary distribution.']
    for name,path in files.items():
        notices.append(name+'\n'+path.read_text(encoding='utf-8-sig'))
    fat=(sdk/'lib/tinyusb/lib/fatfs/source/ff.c').read_text().partition('#include')[0]
    notices.append(fat)
    return '\n\n'.join(notices)+'\n'

def verify_app_zip(directory, apps):
    count=struct.unpack_from('<H',apps)[0]
    at=2
    paths=set()
    with zipfile.ZipFile(directory/'sd-apps.zip') as z:
        for _ in range(count):
            diag,n,size=struct.unpack_from('<BBI',apps,at)
            digest=apps[at+22:at+54]
            slug=apps[at+54:at+54+n].decode('ascii')
            if not (1<=n<=32 and diag<=1 and all(c.islower() or c.isdigit() or c=='-' for c in slug)):
                raise ValueError('invalid SD entry')
            at+=54+n
            data=apps[at:at+size]
            path='apps/'+('Diagnostics/' if diag else '')+slug+'.capp'
            if path in paths or data[:4]!=b'CAPP' or hashlib.sha256(data).digest()!=digest or z.read(path)!=data:
                raise ValueError('SD package differs from release')
            paths.add(path)
            at+=size
        if at!=len(apps) or paths!=set(z.namelist()) or count!=len(z.namelist()) or 'apps/system-updater.capp' in paths:
            raise ValueError('unexpected SD content')
    return count

def verify_distribution(directory):
    raw=(directory/'stable.pup').read_bytes()
    if raw[:8]!=b'PC2WOTA2' or len(raw)<152:
        raise ValueError('invalid release envelope')
    length=struct.unpack_from('<I',raw,12)[0]
    os_image=raw[152:152+length]
    apps=raw[152+length:]
    if hashlib.sha256(os_image).digest()!=raw[20:52] or hashlib.sha256(apps).digest()!=raw[56:88]:
        raise ValueError('invalid signed payload hashes')
    if len(apps) != struct.unpack_from('<I',raw,52)[0] or len(os_image) != length:
        raise ValueError('release length mismatch')
    count = verify_app_zip(directory, apps) if apps else 0
    if not apps and (directory/'sd-apps.zip').exists():
        raise ValueError('unexpected app bundle for firmware-only release')
    uf2=(directory/'first-install-pico2w.uf2').read_bytes()
    flash={}
    for i in range(0,len(uf2),512):
        block=uf2[i:i+512]
        m0,m1,flags,addr,size,num,total,family=struct.unpack_from('<8I',block)
        if len(block)!=512 or (m0,m1,struct.unpack_from('<I',block,508)[0])!=(M0,M1,TAIL):
            raise ValueError('invalid bootstrap UF2')
        if i==0 and (flags,addr,size,num,total,family)==(0xa000,0x10ffff00,256,0,2,0xe48bff57):
            continue
        off=addr-BASE
        if (flags,family,size)!=(0x2000,ARM,256) or off%256 or off in flash or not (0<=off<OS or OS<=off<OS+length or RECEIPT<=off<RECEIPT+12288):
            raise ValueError('unexpected bootstrap write')
        flash[off]=block[32:288]
    actual=b''.join(flash[OS+n] for n in range(0,length,256))
    receipt=b''.join(flash[RECEIPT+n] for n in range(0,12288,256))
    if 0 not in flash or actual!=os_image.ljust(len(actual),b'\xff') or receipt!=raw[:152].ljust(12288,b'\xff'):
        raise ValueError('bootstrap differs from signed payload')
    print(f'Checked {count} public app binaries, sparse UF2 and signed release payload.')

def main():
    p=argparse.ArgumentParser()
    p.add_argument('action',choices=['prepare','assemble'])
    p.add_argument('directory',type=Path)
    p.add_argument('out',type=Path)
    p.add_argument('sequence',type=int)
    p.add_argument('--include-apps', action='store_true')
    args=p.parse_args()
    os_image,prefix=read_image(args.directory,'picoos',OS,END)
    recovery,_=read_image(args.directory,'picoos-recovery',0,OS)
    if not 0<args.sequence<2**32: raise ValueError('invalid sequence')
    root=Path(__file__).resolve().parents[1]
    archive=app_archive(root) if args.include_apps else b''
    header=b'PC2WOTA2'+struct.pack('<III',args.sequence,len(os_image),OS)+hashlib.sha256(os_image).digest()+struct.pack("<I",len(archive))+hashlib.sha256(archive).digest()
    sp,reset=struct.unpack_from('<II',os_image)
    if sp%8 or not 0x20000000<sp<=0x20082000 or not (reset&1 and BASE+OS<=reset<BASE+OS+len(os_image)):
        raise ValueError('resident executable lacks a valid reset vector')
    signed=args.out/'header.bin'
    if args.action=='prepare':
        args.out.mkdir(parents=True,exist_ok=False)
        signed.write_bytes(header)
        return
    if signed.read_bytes()!=header: raise ValueError('artifacts changed during signing')
    signature=(args.out/'signature.bin').read_bytes()
    if len(signature)!=64: raise ValueError('expected P-256 P1363 signature')
    receipt=header+signature
    (args.out/'stable.pup').write_bytes(receipt+os_image+archive)
    # First-install USB boots directly into this sequence. Supply the identical
    # package set separately for provisioning an empty or older SD card.
    if archive:
        at=2
        with zipfile.ZipFile(args.out/'sd-apps.zip','w',compression=zipfile.ZIP_DEFLATED) as z:
            for _ in range(struct.unpack_from('<H',archive)[0]):
                diagnostic,n,length=struct.unpack_from('<BBI',archive,at)
                at+=54
                slug=archive[at:at+n].decode('ascii')
                at+=n
                entry=zipfile.ZipInfo('apps/'+('Diagnostics/' if diagnostic else '')+slug+'.capp')
                entry.compress_type=zipfile.ZIP_DEFLATED
                z.writestr(entry,archive[at:at+length])
                at+=length
    (args.out/'THIRD-PARTY-NOTICES.txt').write_bytes(third_party_notices(root).encode('utf-8'))
    chunks=[]
    for offset,data in ((0,recovery),(OS,os_image),(RECEIPT,receipt.ljust(12288,b"\xff"))):
        for i in range(0,len(data),256):
            chunks.append((BASE+offset+i,data[i:i+256].ljust(256,b'\xff')))
    with (args.out/'first-install-pico2w.uf2').open('wb') as f:
        f.write(prefix)
        for n,(address,data) in enumerate(chunks):
            f.write(struct.pack('<8I',M0,M1,0x2000,address,256,n,len(chunks),ARM)+data+
                    bytes(220)+struct.pack('<I',TAIL))
if __name__=='__main__':
    import sys
    if len(sys.argv)==3 and sys.argv[1]=='verify':
        verify_distribution(Path(sys.argv[2]))
    else:
        main()
