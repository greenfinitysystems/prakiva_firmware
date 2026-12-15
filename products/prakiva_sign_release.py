#!/usr/bin/env python3
"""Sign a built PRAKIVA application using an external EC P-256 private key."""
import argparse, hashlib, json, subprocess, struct, re, zipfile
import os
import sys
import tempfile
from pathlib import Path

ROOT=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'scripts'))
from ota_keys import load_public_key,openssl_executable
from product_spec import expand_product

MAGIC = b'PRKV-ID-V1-2026\0'
RECORD = struct.Struct('<16s64s32s32s32s64sI32s')
KEYS = ('product_id','hardware_revision','hardware_family','firmware_version','firmware_build','product_version')

def extract_identity(image):
    pos = image.find(MAGIC)
    if pos < 0 or image.find(MAGIC, pos+1) >= 0:
        raise ValueError('Firmware identity missing or ambiguous')
    if pos+RECORD.size > len(image):
        raise ValueError('Truncated firmware identity')
    _, *fields, sequence, product_version = RECORD.unpack_from(image,pos)
    fields.append(product_version)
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

def sign_release(firmware,key,public_key=None,output=None,force=False,openssl='openssl',image_public_key=None,product_dir=None):
    openssl=openssl_executable(openssl)
    firmware=Path(firmware).resolve();key=Path(key).resolve()
    if not firmware.is_file() or not key.is_file():raise ValueError('Firmware and external private-key files must exist')
    product_dir=Path(product_dir) if product_dir is not None else ROOT/'products/aquarium'
    public_key=Path(public_key) if public_key is not None else product_dir/'ota_public.pem'
    pem,expected=load_public_key(public_key)
    image_pem,_=load_public_key(image_public_key or public_key)
    image=firmware.read_bytes();identity=extract_identity(image)
    spec=expand_product(product_dir/'product.json')['specification']
    for field in ('product_id','hardware_revision'):
        if identity[field]!=spec[field]:raise ValueError('Firmware does not match selected product.json: '+field)
    # The running device trusts the public key compiled into its image. Do not
    # sign an image built with an unrelated key or silently rotate its identity.
    if image_pem.encode('ascii') not in image:raise ValueError('Firmware does not contain the selected image public key; rebuild with the selected product ota_public.pem')
    manifest=dict(manifest_version=1,**identity,size_bytes=len(image),sha256=hashlib.sha256(image).hexdigest())
    payload=json.dumps(manifest,separators=(',',':'),ensure_ascii=True).encode('ascii')
    destination=Path(output).resolve() if output else firmware.parent/f"prakiva-{identity['product_id']}-{identity['release_sequence']}.prkfw"
    if destination.suffix.lower()!='.prkfw':raise ValueError('Release output must use the .prkfw extension')
    sidecars=[destination.parent/'manifest.json',destination.parent/'manifest.sig']
    targets=[*sidecars,destination]
    if len(set(targets+[firmware,key,Path(public_key).resolve()]))!=len(targets)+3:raise ValueError('Output paths must not overwrite firmware or key files')
    if not force and any(path.exists() for path in targets):raise ValueError('Release outputs already exist; choose another output directory or pass --force')
    destination.parent.mkdir(parents=True,exist_ok=True)
    # Existing artifacts survive all validation/signature failures. The package
    # is published last and is the authoritative self-contained release artifact.
    with tempfile.TemporaryDirectory(prefix='.prakiva-sign-',dir=destination.parent) as directory:
        temporary=Path(directory);public=temporary/'public.pem';public.write_text(pem,encoding='ascii')
        actual=subprocess.run([openssl,'pkey','-in',str(key),'-pubout','-outform','DER'],stdout=subprocess.PIPE,check=True).stdout
        if actual!=expected:raise ValueError('Private signing key does not match the selected public key')
        m=temporary/'manifest.json';signature=temporary/'manifest.sig';m.write_bytes(payload)
        subprocess.run([openssl,'dgst','-sha256','-sign',str(key),'-out',str(signature),str(m)],check=True)
        if not 8<=signature.stat().st_size<=72:raise ValueError('Unexpected EC P-256 signature length')
        subprocess.run([openssl,'dgst','-sha256','-verify',str(public),'-signature',str(signature),str(m)],check=True,stdout=subprocess.PIPE)
        package=temporary/'release.prkfw'
        with zipfile.ZipFile(package,'w',compression=zipfile.ZIP_STORED) as archive:
            archive.writestr('firmware.bin',image);archive.writestr('manifest.json',payload);archive.write(signature,'manifest.sig')
        os.replace(m,sidecars[0]);os.replace(signature,sidecars[1]);os.replace(package,destination)
    return identity,destination

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('firmware',type=Path)
    p.add_argument('--key',required=True,type=Path)
    p.add_argument('--product-dir',type=Path,default=ROOT/'products/aquarium',help='Product directory to validate against (default: products/aquarium)')
    p.add_argument('--sequence',type=int)
    p.add_argument('--build')
    p.add_argument('--version')
    p.add_argument('--product')
    p.add_argument('--product-version')
    p.add_argument('--hardware-revision')
    p.add_argument('--public-key',type=Path,help='Expected signing public key (default: selected product ota_public.pem); override for key rotation')
    p.add_argument('--image-public-key',type=Path,help='Explicit key rotation: public key embedded in the new image; signing still uses --public-key')
    p.add_argument('--output',type=Path,help='Destination .prkfw file; sidecars are written beside it')
    p.add_argument('--force',action='store_true',help='Explicitly replace existing release outputs')
    p.add_argument('--openssl',default='openssl',help='OpenSSL executable path')
    a=p.parse_args()
    try: identity=extract_identity(a.firmware.read_bytes())
    except (ValueError,OSError) as exc: p.error(str(exc))
    for arg,key in [('sequence','release_sequence'),('build','firmware_build'),('version','firmware_version'),('product','product_id'),('product_version','product_version'),('hardware_revision','hardware_revision')]:
        supplied=getattr(a,arg)
        if supplied is not None and supplied!=identity[key]:
            p.error(f'{arg} does not match embedded firmware identity')
    try:
        identity,package=sign_release(a.firmware,a.key,a.public_key,a.output,a.force,a.openssl,a.image_public_key,a.product_dir)
    except (ValueError,OSError,subprocess.CalledProcessError) as exc:p.error(str(exc))
    print(json.dumps(identity,indent=2));print('Signed package:',package)

if __name__=='__main__': main()
