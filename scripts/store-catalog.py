"""Prepare and merge independently signed .capp releases in a binary-feed checkout."""
import argparse
import hashlib
import re
import struct
import subprocess
import zipfile
from urllib.request import urlopen
from pathlib import Path

REF = b"PCASREF1"
MAGIC = b"PCASDB01"
ROOT = Path(__file__).resolve().parents[1]
VERSION = re.compile(r"(?:0|[1-9][0-9]*)(?:[.](?:0|[1-9][0-9]*)){2}$")


def version(text):
    if not VERSION.fullmatch(text) or max(map(int, text.split("."))) > 0xffffffff:
        raise ValueError(f"Expected a numeric major.minor.patch version: {text!r}")
    return tuple(map(int, text.split(".")))


def load(feed):
    ref = feed / "catalog.ref"
    if not ref.exists():
        return [], {}
    pointer = ref.read_bytes()
    if len(pointer) != 44 or pointer[:8] != REF:
        raise ValueError("Invalid catalog reference")
    data = (feed / "catalogs" / (pointer[12:].hex()+".bin")).read_bytes()
    return decode(pointer, data)


def decode(pointer, data):
    if len(pointer) != 44 or pointer[:8] != REF:
        raise ValueError("Invalid catalog reference")
    count, keys = struct.unpack_from("<HH", data, 8)
    if (data[:8] != MAGIC or hashlib.sha256(data).digest() != pointer[12:]
            or len(data) != struct.unpack_from("<I", pointer, 8)[0]
            or len(data) != 12 + keys*128 + count*168 or keys > 8 or count > 128):
        raise ValueError("Invalid catalog snapshot")
    pubs = [data[12+i*128:12+(i+1)*128] for i in range(keys)]
    off = 12+keys*128
    records = {data[i:i+16]:data[i:i+168] for i in range(off,len(data),168)}
    if len(records)!=count or any(r[103]>=keys for r in records.values()):
        raise ValueError("Invalid catalog identity or publisher")
    return pubs, records


def describe(package, diagnostic):
    subprocess.run([str(ROOT/"build/host-release/tools/capp-pack/capp-pack.exe"),
                    "validate", str(package)],check=True,stdout=subprocess.DEVNULL)
    return descriptor(package.read_bytes(), diagnostic)


def descriptor(data, diagnostic):
    if len(data)>4*1024*1024:
        raise ValueError("Package exceeds the resident install limit of 4 MiB")
    offset=struct.unpack_from("<I",data,44)[0]
    count=struct.unpack_from("<H",data,offset+12)[0]
    fields={}
    at=offset+16
    for _ in range(count):
        key,_,length=struct.unpack_from("<HHI",data,at)
        at+=8
        fields[key]=data[at:at+length]
        at+=(length+3)&~3
    name,ver=fields[1],fields[2]
    if len(name)>32 or len(ver)>16:
        raise ValueError("Name or version too long")
    version(ver.decode("ascii"))
    return data[28:44]+hashlib.sha256(data).digest()+struct.pack("<IB33s17s",len(data),diagnostic,name,ver)


def immutable(path,data):
    path.parent.mkdir(parents=True,exist_ok=True)
    if path.exists():
        if path.read_bytes()!=data:
            raise ValueError(f"Immutable file differs: {path}")
    else:
        path.write_bytes(data)


def run(args):
    feed=args.checkout/"store"
    publishers, records=load(feed)
    cert=args.certificate.read_bytes()
    if len(cert)!=128:raise ValueError("Expected enrolled publisher certificate")
    existing = next((p for p in publishers if p[:64] == cert[:64]), None)
    if existing is not None:
        cert = existing
    if cert not in publishers:
        if len(publishers)>=8:raise ValueError("Publisher limit reached")
        publishers.append(cert)
    idx=publishers.index(cert)
    args.work.mkdir(parents=True,exist_ok=True)
    seen=set()
    for package in args.package:
        diagnostic=args.diagnostic or (args.seed and package.parent.name=="Diagnostics")
        desc=describe(package,diagnostic)
        app_id=desc[:16]
        if app_id in seen:raise ValueError("Duplicate input app")
        seen.add(app_id)
        old=records.get(app_id)
        if old:
            if publishers[old[103]][:64]!=cert[:64]:raise ValueError("App UUID belongs to another publisher")
            if old[:103]==desc:continue
            read_version=lambda d:version(d[86:103].split(bytes(1))[0].decode("ascii"))
            if read_version(desc)<=read_version(old):raise ValueError(f"Bump the app version before publishing {package.name}")
        request=args.work/(app_id.hex()+".request")
        body=b"PCASAPP1"+desc
        if args.action=="prepare":
            request.write_bytes(body)
            continue
        sig=request.with_suffix(".sig").read_bytes()
        if request.read_bytes()!=body or len(sig)!=64:raise ValueError("Signing inputs changed")
        data=package.read_bytes()
        if hashlib.sha256(data).digest()!=desc[16:48]:raise ValueError("Package changed during signing")
        immutable(feed/"packages"/(desc[16:48].hex()+".capp"),data)
        records[app_id]=desc+bytes([idx])+sig
    if args.action=="prepare":return
    write_catalog(feed, publishers, records)


def write_catalog(feed, publishers, records):
    if not 1<=len(records)<=128:raise ValueError("Catalog capacity exceeded")
    ordered=sorted(records.values(),key=lambda d:(d[53:86].lower(),d[:16]))
    data=MAGIC+struct.pack("<HH",len(records),len(publishers))+b"".join(publishers)+b"".join(ordered)
    digest=hashlib.sha256(data).digest()
    immutable(feed/"catalogs"/(digest.hex()+".bin"),data)
    path=feed/"catalog.ref"
    temp=path.with_suffix(".tmp")
    reference=REF+struct.pack("<I",len(data))+digest
    temp.write_bytes(reference)
    temp.replace(path)
    # Publish the identical pointer and exact snapshot in a single GET.
    # The running App Repo must still be able to find its own upgrade.
    temp.write_bytes(reference+data)
    temp.replace(feed/"catalog.bin")
    print(f"{len(records)} apps in catalog {digest.hex()}")


def check_bundle(archive):
    # Publishing an older OS bundle must not roll back independent app releases.
    url = "https://raw.githubusercontent.com/TheProfessorNQ/PicoOS-Releases/main/store/"
    with urlopen(url+"catalog.ref", timeout=25) as stream:
        pointer = stream.read(45)
    if len(pointer) != 44 or pointer[:8] != REF:
        raise ValueError("Invalid public store reference")
    with urlopen(url+"catalogs/"+pointer[12:].hex()+".bin", timeout=25) as stream:
        _, records = decode(pointer, stream.read(12+8*128+128*168+1))
    with zipfile.ZipFile(archive) as apps:
        for path in apps.namelist():
            desc = descriptor(apps.read(path), "/Diagnostics/" in path)
            old = records.get(desc[:16])
            if old is None:
                continue
            def v(record):
                return version(record[86:103].split(bytes(1))[0].decode("ascii"))
            if v(desc)<v(old) or (v(desc)==v(old) and desc[16:48]!=old[16:48]):
                raise ValueError(f"{path} would replace a published app with an older or conflicting package")
    print("OS app bundle checked against the public store")


if __name__=="__main__":
    import sys
    if len(sys.argv) == 3 and sys.argv[1] == "snapshot":
        feed = Path(sys.argv[2]) / "store"
        if not (feed/"catalog.ref").is_file():
            raise ValueError("No catalog to repack")
        write_catalog(feed,*load(feed))
        sys.exit(0)
    if len(sys.argv) == 3 and sys.argv[1] == "check-bundle":
        check_bundle(Path(sys.argv[2]))
        sys.exit(0)
    if len(sys.argv) == 4 and sys.argv[1] == "retire":
        from uuid import UUID
        feed = Path(sys.argv[2]) / "store"
        pubs, records = load(feed)
        records.pop(UUID(sys.argv[3]).bytes)
        write_catalog(feed, pubs, records)
        sys.exit(0)
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("action",choices=["prepare","assemble"])
    for flag in ("checkout","certificate","work"):
        p.add_argument("--"+flag,type=Path,required=True)
    p.add_argument("--diagnostic",action="store_true")
    p.add_argument("--seed",action="store_true")
    p.add_argument("package",type=Path,nargs="+")
    run(p.parse_args())
