"""Public trust-anchor validation shared by the build and release signer."""
import base64
import shutil
from pathlib import Path

P256_SPKI_PREFIX=bytes.fromhex('3059301306072a8648ce3d020106082a8648ce3d03010703420004')

def openssl_executable(requested='openssl'):
    found=shutil.which(str(requested))
    if found:return found
    if requested=='openssl':
        bundled=Path('C:/Program Files/Git/usr/bin/openssl.exe')
        if bundled.is_file():return str(bundled)
    raise ValueError('OpenSSL not found; install it or pass --openssl with its executable path')

def load_public_key(path):
    text=Path(path).read_text(encoding='ascii').strip()
    lines=text.splitlines()
    if len(lines)<3 or lines[0]!='-----BEGIN PUBLIC KEY-----' or lines[-1]!='-----END PUBLIC KEY-----':
        raise ValueError('Expected an EC P-256 PUBLIC KEY PEM, not a private key or certificate: '+str(path))
    try:der=base64.b64decode(''.join(lines[1:-1]),validate=True)
    except ValueError as exc:raise ValueError('Invalid public-key PEM: '+str(path)) from exc
    if len(der)!=91 or not der.startswith(P256_SPKI_PREFIX):
        raise ValueError('OTA requires an uncompressed EC P-256 public key: '+str(path))
    body=base64.b64encode(der).decode('ascii')
    pem='-----BEGIN PUBLIC KEY-----\n'+'\n'.join(body[i:i+64] for i in range(0,len(body),64))+'\n-----END PUBLIC KEY-----\n'
    return pem,der
