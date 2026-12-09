"""Product extensions and real OpenSSL release signing; no controller operations."""
from pathlib import Path
import hashlib
import importlib.util
import json
import subprocess
import sys
import tempfile
import zipfile
from host_tools import host_compiler

ROOT=Path(__file__).resolve().parent.parent
sys.dont_write_bytecode=True
sys.path.insert(0,str(ROOT/'scripts'))
from ota_keys import load_public_key,openssl_executable

def main():
    openssl=openssl_executable()
    spec=importlib.util.spec_from_file_location('sign_release',ROOT/'product/prakiva_sign_release.py')
    signer=importlib.util.module_from_spec(spec);spec.loader.exec_module(signer)
    build=ROOT/'.pio/host-product';build.mkdir(parents=True,exist_ok=True)
    common=[str(host_compiler()),'c++','-O2','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1',
        '-I'+str(ROOT/'tools/tests/runtime-stubs'),'-I'+str(ROOT/'include'),'-I'+str(ROOT/'product'),
        '-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src')]
    for relative in ['examples/sensor/ExampleSensor.cpp','examples/actuator/ExampleActuator.cpp','examples/native_procedure/ExampleProcedure.cpp','src/product/prakiva_component_initializer.cpp']:
        subprocess.run([*common,'-c',str(ROOT/relative),'-o',str(build/(Path(relative).stem+'.o'))],check=True)
    initializer=(ROOT/'src/product/prakiva_component_initializer.cpp').read_text(encoding='utf-8')
    assert not any(name in initializer for name in ('Dht11','Ds18b20','DummySensorDriver'))
    pem,_=load_public_key(ROOT/'config/ota_public.pem')
    image=(ROOT/'.pio/build/esp32-s3-devkitc-1/firmware.bin').read_bytes()
    assert pem.encode('ascii') in image
    assert signer.extract_identity(image)['product_id']==json.loads((ROOT/'product/product.json').read_text(encoding='utf-8'))['specification']['product_id']
    with tempfile.TemporaryDirectory(dir=build) as directory:
        temporary=Path(directory)
        def keypair(name,curve='P-256'):
            private=temporary/(name+'_private.pem');public=temporary/(name+'_public.pem')
            subprocess.run([openssl,'genpkey','-algorithm','EC','-pkeyopt','ec_paramgen_curve:'+curve,'-out',str(private)],check=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
            subprocess.run([openssl,'pkey','-in',str(private),'-pubout','-out',str(public)],check=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
            return private,public
        private,public=keypair('correct');wrong,_=keypair('wrong');_,new_public=keypair('rotation')
        _,bad_public=keypair('wrong_curve','P-384')
        try:load_public_key(bad_public)
        except ValueError:pass
        else:raise AssertionError('Wrong curve accepted')
        def fixture(pub):
            product=json.loads((ROOT/'product/product.json').read_text(encoding='utf-8'))['specification']
            fields=[product['product_id'],product['hardware_revision'],'ESP32-S3','0.1.0','host-signing-test']
            return b'APP'+signer.RECORD.pack(signer.MAGIC,*[value.encode().ljust(size,b'\0') for value,size in zip(fields,[64,32,32,32,64])],11633)+load_public_key(pub)[0].encode('ascii')
        firmware=temporary/'firmware.bin';firmware.write_bytes(fixture(public));output=temporary/'release/update.prkfw'
        identity,package=signer.sign_release(firmware,private,public,output,openssl=openssl)
        with zipfile.ZipFile(package) as archive:
            assert set(archive.namelist())=={'firmware.bin','manifest.json','manifest.sig'}
            manifest=json.loads(archive.read('manifest.json'))
            assert manifest['sha256']==hashlib.sha256(firmware.read_bytes()).hexdigest()
            assert manifest['release_sequence']==identity['release_sequence']==11633
            assert archive.read('firmware.bin')==firmware.read_bytes()
        original=package.read_bytes()
        for args in [dict(key=private),dict(key=wrong,force=True)]:
            try:signer.sign_release(firmware,public_key=public,output=output,openssl=openssl,**args)
            except ValueError:pass
            else:raise AssertionError('Overwrite/key mismatch accepted')
            assert package.read_bytes()==original
        m=output.parent/'manifest.json';signature=output.parent/'manifest.sig'
        subprocess.run([openssl,'dgst','-sha256','-verify',str(public),'-signature',str(signature),str(m)],check=True,stdout=subprocess.PIPE)
        m.write_bytes(m.read_bytes()+b' ')
        assert subprocess.run([openssl,'dgst','-sha256','-verify',str(public),'-signature',str(signature),str(m)],stdout=subprocess.PIPE,stderr=subprocess.PIPE).returncode!=0
        firmware.write_bytes(fixture(new_public))
        try:signer.sign_release(firmware,private,public,output,force=True,openssl=openssl)
        except ValueError:pass
        else:raise AssertionError('Implicit key rotation accepted')
        signer.sign_release(firmware,private,public,output,force=True,openssl=openssl,image_public_key=new_public)
        firmware.write_bytes(b'not firmware')
        try:signer.sign_release(firmware,private,public,output,force=True,openssl=openssl)
        except ValueError:pass
        else:raise AssertionError('Missing identity accepted')
    print('Product workspace passed: templates/initializer compile, extension boundary, embedded trust anchor, real P-256 signing, tamper rejection, key mismatch/overwrite preservation and explicit rotation.')

if __name__=='__main__':main()
