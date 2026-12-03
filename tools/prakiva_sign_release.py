#!/usr/bin/env python3
import argparse, hashlib, json, subprocess, struct, re, zipfile
from pathlib import Path

MAGIC = b'PRKV-ID-V1-2026\0'
RECORD = struct.Struct('<16s64s32s32s32s64sI')
KEYS = ('product_id','hardware_revision','hardware_family','firmware_version','firmware_build')

def extract_identity(image):
    pos = image.find(MAGIC)
    if pos < 0 or image.find(MAGIC, pos+1) >= 0:
        raise ValueError('Firmware identity missing or ambiguous')
    if pos+RECORD.size > len(image):
        raise ValueError('Truncated firmware identity')
    _, *fields, sequence = RECORD.unpack_from(image,pos)
    result = {}
    for key, field in zip(KEYS,fields):
        value, sep, padding = field.partition(b'\0')
        if not sep or any(padding) or not re.fullmatch(rb'[A-Za-z0-9_.+-]+',value):
            raise ValueError('Invalid firmware identity: '+key)
        result[key] = value.decode('ascii')
    if not sequence:
        raise ValueError('Invalid release sequence')
    result['release_sequence'] = sequence
    return result

def main():
    p=argparse.ArgumentParser()
    p.add_argument('firmware',type=Path)
    p.add_argument('--key',required=True,type=Path)
    p.add_argument('--sequence',type=int)
    p.add_argument('--build')
    p.add_argument('--version')
    p.add_argument('--product')
    p.add_argument('--hardware-revision')
    a=p.parse_args()
    image=a.firmware.read_bytes()
    try: identity=extract_identity(image)
    except ValueError as exc: p.error(str(exc))
    for arg,key in [('sequence','release_sequence'),('build','firmware_build'),('version','firmware_version'),('product','product_id'),('hardware_revision','hardware_revision')]:
        supplied=getattr(a,arg)
        if supplied is not None and supplied!=identity[key]:
            p.error(f'{arg} does not match embedded firmware identity')
    manifest=dict(manifest_version=1,**identity,size_bytes=len(image),sha256=hashlib.sha256(image).hexdigest())
    m=a.firmware.parent/'manifest.json'; s=a.firmware.parent/'manifest.sig'
    # Publish only after signing succeeds; old outputs are removed before signing.
    m.unlink(missing_ok=True); s.unlink(missing_ok=True)
    temp=m.with_suffix('.json.tmp'); sigtemp=s.with_suffix('.sig.tmp')
    try:
        temp.write_bytes(json.dumps(manifest,separators=(',',':'),ensure_ascii=True).encode('ascii'))
        subprocess.run(['openssl','dgst','-sha256','-sign',str(a.key),'-out',str(sigtemp),str(temp)],check=True)
        sigtemp.replace(s); temp.replace(m)
    finally:
        temp.unlink(missing_ok=True); sigtemp.unlink(missing_ok=True)
    package = a.firmware.parent / f"prakiva-{identity['product_id']}-{identity['release_sequence']}.prkfw"
    temp_package = package.with_suffix('.prkfw.tmp')
    try:
        with zipfile.ZipFile(temp_package, 'w', compression=zipfile.ZIP_STORED) as archive:
            archive.writestr('firmware.bin', image)
            archive.write(m, 'manifest.json')
            archive.write(s, 'manifest.sig')
        temp_package.replace(package)
    finally:
        temp_package.unlink(missing_ok=True)
    print(json.dumps(identity,indent=2)); print(m,s,package)

if __name__=='__main__': main()
