#!/usr/bin/env python3
import argparse, hashlib, json, subprocess
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('firmware',type=Path)
p.add_argument('--key',required=True,type=Path)
p.add_argument('--sequence',required=True,type=int)
p.add_argument('--build',required=True)
p.add_argument('--version',default='0.1.0')
p.add_argument('--product',default='prakiva_aquarium_rev1')
p.add_argument('--hardware-revision',default='1.0')
a=p.parse_args()
if not 0<a.sequence<=4294967295: p.error('invalid sequence')
image=a.firmware.read_bytes()
manifest=dict(manifest_version=1,product_id=a.product,hardware_family='ESP32-S3',hardware_revision=a.hardware_revision,firmware_version=a.version,firmware_build=a.build,release_sequence=a.sequence,size_bytes=len(image),sha256=hashlib.sha256(image).hexdigest())
m=a.firmware.parent/'manifest.json'; s=a.firmware.parent/'manifest.sig'
m.write_bytes(json.dumps(manifest,separators=(',',':'),ensure_ascii=True).encode('ascii'))
subprocess.run(['openssl','dgst','-sha256','-sign',str(a.key),'-out',str(s),str(m)],check=True)
print(m,s)
