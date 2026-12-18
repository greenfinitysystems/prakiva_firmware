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
    from product_workspace import selected_product
    for product in ('bare', 'aquarium'):
        folder=selected_product(ROOT, 'products/'+product)
        assert folder.name==product
        assert (folder/'product.json').is_file()
    for invalid in ('src', '../prakiva_app', 'products/missing'):
        try:selected_product(ROOT,invalid)
        except ValueError:pass
        else:raise AssertionError('Invalid product directory accepted: '+invalid)
    openssl=openssl_executable()
    spec=importlib.util.spec_from_file_location('sign_release',ROOT/'products/prakiva_sign_release.py')
    signer=importlib.util.module_from_spec(spec);spec.loader.exec_module(signer)
    build=ROOT/'.pio/host-product';build.mkdir(parents=True,exist_ok=True)
    common=[str(host_compiler()),'c++','-O2','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1',
        '-I'+str(ROOT/'tools/tests/runtime-stubs'),'-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'),
        '-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src')]
    for relative in ['examples/sensor/ExampleSensor.cpp','examples/actuator/ExampleActuator.cpp','examples/native_procedure/ExampleProcedure.cpp','src/product/prakiva_component_initializer.cpp']:
        subprocess.run([*common,'-c',str(ROOT/relative),'-o',str(build/(Path(relative).stem+'.o'))],check=True)
    # A product-local sensor and a platform actuator share generated registration.
    from build_manifest import load_build,registration_header
    with tempfile.TemporaryDirectory(dir=build) as directory:
        custom=Path(directory);drivers=custom/'drivers';drivers.mkdir()
        for name in ['ExampleSensor.h','ExampleSensor.cpp']:
            (drivers/name).write_bytes((ROOT/'examples/sensor'/name).read_bytes())
        (drivers/'catalog.json').write_text(json.dumps({'ExampleSensor':{
            'header':'drivers/ExampleSensor.h','factory':'new ExampleSensor()',
            'sources':['drivers/ExampleSensor.cpp']}}),encoding='utf-8')
        (custom/'build.json').write_text(json.dumps({'schema_version':2,
            'transports':{'ble':False},'drivers':{'platform':['BinaryActuatorDriver'],
            'product':['ExampleSensor']}}),encoding='utf-8')
        selected=load_build(ROOT,custom)
        (custom/'selected.h').write_text(registration_header(selected),encoding='utf-8')
        probe=custom/'probe.cpp'
        probe.write_text('#include "components/core/prakiva_component_registry.h"\n#include "selected.h"\n'
            'bool probe(prakiva::ComponentRegistry &registry) {return prakiva::selected_build::registerDrivers(registry);}',encoding='utf-8')
        subprocess.run([*common,'-c',str(probe),'-o',str(custom/'probe.o')],check=True)
        subprocess.run([*common,'-c',str(drivers/'ExampleSensor.cpp'),'-o',str(custom/'sensor.o')],check=True)
    gpio=build/'gpio-drivers.exe'
    subprocess.run([*common,'-include',str(ROOT/'tools/tests/sensor-stubs/gpio_test_io.h'),
        *[str(ROOT/name) for name in ['src/components/drivers/prakiva_binary_actuator_driver.cpp','src/components/drivers/prakiva_pwm_actuator_driver.cpp','src/components/drivers/prakiva_gpio_sensor_driver.cpp','tools/tests/gpio_drivers_test.cpp']],'-o',str(gpio)],check=True)
    subprocess.run([str(gpio)],check=True,timeout=20)
    initializer=(ROOT/'src/product/prakiva_component_initializer.cpp').read_text(encoding='utf-8')
    assert not any(name in initializer for name in ('Dht11','Ds18b20','DummySensorDriver'))
    from release_metadata import release_metadata
    metadata=release_metadata(ROOT,ROOT/'products/aquarium')
    pem,_=load_public_key(ROOT/'products/aquarium/ota_public.pem')
    image=(ROOT/'.pio/build/esp32-s3-devkitc-1/firmware.bin').read_bytes()
    assert pem.encode('ascii') in image
    assert signer.extract_identity(image)['product_version']==metadata['product_version']
    assert signer.extract_identity(image)['release_sequence']==metadata['release_sequence']
    assert signer.extract_identity(image)['product_id']==json.loads((ROOT/'products/aquarium/product.json').read_text(encoding='utf-8'))['specification']['product_id']
    with tempfile.TemporaryDirectory(dir=build) as directory:
        temporary=Path(directory)
        def keypair(name,curve='P-256'):
            private=temporary/(name+'_private.pem');public=temporary/(name+'_public.pem')
            subprocess.run([openssl,'genpkey','-algorithm','EC','-pkeyopt','ec_paramgen_curve:'+curve,'-out',str(private)],check=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
            subprocess.run([openssl,'pkey','-in',str(private),'-pubout','-out',str(public)],check=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
            return private,public
        # Product releases evolve independently; shared platform metadata stays fixed.
        sandbox=temporary/'workspace';sandbox.mkdir()
        (sandbox/'firmware_identity.json').write_bytes((ROOT/'firmware_identity.json').read_bytes())
        for name,version,sequence in [('one','1.2.0',42),('two','2.1.0',7)]:
            folder=sandbox/name;folder.mkdir()
            (folder/'release.json').write_text(json.dumps({'product_version':version,'release_sequence':sequence}))
            data=release_metadata(sandbox,folder)
            assert data['firmware_version']==metadata['firmware_version']
            assert (data['product_version'],data['release_sequence'])==(version,sequence)
        for invalid in [0,-1,True,2**32,'42']:
            (sandbox/'one/release.json').write_text(json.dumps({'product_version':'1.0.0','release_sequence':invalid}))
            try:release_metadata(sandbox,sandbox/'one')
            except ValueError:pass
            else:raise AssertionError('Invalid product sequence accepted')
        private,public=keypair('correct');wrong,_=keypair('wrong');_,new_public=keypair('rotation')
        # Run the real pre-build generator with distinct product keys and releases.
        import runpy
        class BuildEnvironment:
            def __init__(self,name):self.name=name
            def __getitem__(self,key):
                from build_manifest import load_build
                assert key=='PRAKIVA_BUILD_SELECTION'
                return load_build(ROOT,ROOT/'products'/('aquarium' if self.name=='one' else 'bare'))
            def subst(self,value):return str(sandbox if value=='$PROJECT_DIR' else sandbox/('build-'+self.name))
            def GetProjectOption(self,name):
                assert name=='custom_product_dir'
                return 'products/'+self.name
            def Prepend(self,**kwargs):pass
            def Append(self,**kwargs):pass
        for name,source,pub,version,sequence in [('one','aquarium',public,'1.2.0',42),('two','bare',new_public,'2.1.0',7)]:
            folder=sandbox/'products'/name;folder.mkdir(parents=True)
            (folder/'product.json').write_bytes((ROOT/'products'/source/'product.json').read_bytes())
            (folder/'registration.cpp').write_text('// generator fixture')
            (folder/'build.json').write_bytes((ROOT/'products'/source/'build.json').read_bytes())
            (folder/'release.json').write_text(json.dumps({'product_version':version,'release_sequence':sequence}))
            (folder/'ota_public.pem').write_bytes(pub.read_bytes())
            runpy.run_path(str(ROOT/'scripts/embed_product_spec.py'),init_globals={'env':BuildEnvironment(name),'Import':lambda name:None})
            generated=sandbox/('build-'+name)/'generated_include/core'
            assert load_public_key(pub)[0] in (generated/'prakiva_ota_trust.h').read_text()
            initializer=(generated/'prakiva_identity_generated.h').read_text()
            assert json.dumps(version) in initializer and str(sequence)+'u' in initializer
            assert (sandbox/('build-'+name)/'product-spec.expanded.json').is_file()
        _,bad_public=keypair('wrong_curve','P-384')
        try:load_public_key(bad_public)
        except ValueError:pass
        else:raise AssertionError('Wrong curve accepted')
        def fixture(pub, product_dir='aquarium'):
            product=json.loads((ROOT/'products'/product_dir/'product.json').read_text(encoding='utf-8'))['specification']
            fields=[product['product_id'],product['hardware_revision'],'ESP32-S3','0.1.0','host-signing-test']
            return b'APP'+signer.RECORD.pack(signer.MAGIC,*[value.encode().ljust(size,b'\0') for value,size in zip(fields,[64,32,32,32,64])],11633,b'0.1.0'.ljust(32,b'\0'))+load_public_key(pub)[0].encode('ascii')
        # Product-directory key lookup must use the selected product, never a shared fallback.
        for name,pub in [('aquarium',public),('bare',new_public)]:
            directory=temporary/name;directory.mkdir()
            (directory/'product.json').write_bytes((ROOT/'products'/name/'product.json').read_bytes())
            (directory/'ota_public.pem').write_bytes(pub.read_bytes())
        encoded=fixture(public)
        legacy=__import__('struct').Struct('<16s64s32s32s32s64sI')
        assert legacy.unpack_from(encoded,3)[-1]==11633
        assert signer.extract_identity(encoded)['product_version']=='0.1.0'
        firmware=temporary/'firmware.bin';firmware.write_bytes(fixture(public));output=temporary/'release/update.prkfw'
        identity,package=signer.sign_release(firmware,private,public,output,openssl=openssl)
        with zipfile.ZipFile(package) as archive:
            assert set(archive.namelist())=={'firmware.bin','manifest.json','manifest.sig'}
            manifest=json.loads(archive.read('manifest.json'))
            assert manifest['sha256']==hashlib.sha256(firmware.read_bytes()).hexdigest()
            assert manifest['release_sequence']==identity['release_sequence']==11633
            assert manifest['product_version']==identity['product_version']=='0.1.0'
            assert archive.read('firmware.bin')==firmware.read_bytes()
        signer.sign_release(firmware,private,output=temporary/'default-key/update.prkfw',openssl=openssl,product_dir=temporary/'aquarium')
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
        firmware.write_bytes(fixture(public,'bare'))
        try:signer.sign_release(firmware,private,public,output,force=True,openssl=openssl)
        except ValueError:pass
        else:raise AssertionError('Bare firmware accepted for aquarium product')
        signer.sign_release(firmware,private,public,output,force=True,openssl=openssl,product_dir=ROOT/'products/bare')
        firmware.write_bytes(b'not firmware')
        try:signer.sign_release(firmware,private,public,output,force=True,openssl=openssl)
        except ValueError:pass
        else:raise AssertionError('Missing identity accepted')
    print('Product workspace passed: templates/initializer compile, extension boundary, embedded trust anchor, real P-256 signing, tamper rejection, key mismatch/overwrite preservation and explicit rotation.')

if __name__=='__main__':main()
