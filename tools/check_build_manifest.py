"""Exercise product build selection without a device or toolchain mutation."""
from pathlib import Path
import json
import sys
import tempfile
import shutil
from copy import deepcopy
ROOT=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'scripts'))
from build_manifest import load_build,validate_build_product,registration_header,CORE_DRIVERS
from product_spec import expand_product

def main():
    bare=load_build(ROOT,ROOT/'products/bare')
    aquarium=load_build(ROOT,ROOT/'products/aquarium')
    http=load_build(ROOT,ROOT/'products/bare','build-http.json')
    assert 'h2zero/NimBLE-Arduino@2.3.9' in bare['libraries'] and not http['libraries']
    assert 'milesburton/DallasTemperature@4.0.6' in aquarium['libraries'] and not any('Dallas' in v for v in bare['libraries'])
    assert 'new PhSensorDriver()' in registration_header(aquarium)
    assert 'PhSensorDriver' not in registration_header(bare)
    product=validate_build_product(expand_product(ROOT/'products/bare/product.json'),http)
    assert 'ble-json' not in product['user_resource_capabilities']['supported_protocols']
    assert {d['id'] for d in product['hardware_capabilities']['drivers']}=={'DigitalInputDriver','BinaryActuatorDriver'}
    code=registration_header(http)
    assert 'new BinaryActuatorDriver()' in code and 'PwmActuatorDriver' not in code
    bad=deepcopy(product);bad['components']=[{'id':'bad','driver':'Ds18b20SensorDriver'}]
    try:validate_build_product(bad,http)
    except ValueError as e:assert 'bad' in str(e) and 'build.json' in str(e)
    else:raise AssertionError('Excluded component driver accepted')
    with tempfile.TemporaryDirectory() as folder:
        p=Path(folder);manifest=p/'build.json'
        def check(data,ok=False):
            manifest.write_text(json.dumps(data),encoding='utf-8')
            try:result=load_build(ROOT,p)
            except (ValueError,FileNotFoundError):assert not ok;return None
            assert ok;return result
        good={'schema_version':2,'transports':{'ble':False},'drivers':{'platform':[],'product':[]}}
        def chosen(platform=None,product=None):
            return dict(good,drivers={'platform':platform or [],'product':product or []})
        assert check(good,True)['compiled']==CORE_DRIVERS
        for bad in [chosen(platform=['missing']),chosen(platform=['DigitalInputDriver']*2),dict(good,drivers=[]),dict(good,schema_version=1),chosen(product=['BinaryActuatorDriver']),dict(good,transports={'ble':1}),dict(good,transports={'unknown_transport':True}),dict(good,http=False),dict(good,schema_version=True)]:check(bad)
        drivers=p/'drivers';drivers.mkdir();(drivers/'a.cpp').write_text('// source');(drivers/'b.cpp').write_text('// source');(drivers/'a.h').write_text('// header');(drivers/'b.h').write_text('// header')
        catalogue={'A':{'header':'drivers/a.h','factory':'new A()','sources':['drivers/a.cpp'],'requires':['product:B'],'libraries':['vendor/lib@1.0']},'B':{'header':'drivers/b.h','factory':'new B()','sources':['drivers/b.cpp'],'libraries':['vendor/lib@1.0']}}
        (drivers/'catalog.json').write_text(json.dumps(catalogue))
        resolved=check(chosen(product=['A']),True);assert resolved['selected']==['product:B','product:A'] and resolved['libraries']==['vendor/lib@1.0']
        catalogue['B']['requires']=['product:A'];(drivers/'catalog.json').write_text(json.dumps(catalogue));check(chosen(product=['A']))
        catalogue['B'].pop('requires');catalogue['B']['libraries']=['vendor/lib@2.0'];(drivers/'catalog.json').write_text(json.dumps(catalogue));check(chosen(product=['A']))
        catalogue['B']['libraries']=[]
        catalogue['B']['requires']=['BinaryActuatorDriver'];(drivers/'catalog.json').write_text(json.dumps(catalogue));check(chosen(product=['A']))
        catalogue['B']['requires']=['platform:BinaryActuatorDriver'];(drivers/'catalog.json').write_text(json.dumps(catalogue))
        assert 'BinaryActuatorDriver' in check(chosen(product=['A']),True)['compiled']
        # The two scopes may advertise the same ID; only selecting both is a conflict.
        catalogue['BinaryActuatorDriver']={'header':'drivers/b.h','factory':'new LocalBinary()','sources':['drivers/b.cpp']}
        catalogue['B']['requires']=[];(drivers/'catalog.json').write_text(json.dumps(catalogue))
        local=check(chosen(product=['BinaryActuatorDriver']),True)
        assert 'new LocalBinary()' in registration_header(local)
        assert 'components/drivers/prakiva_binary_actuator_driver.h' not in registration_header(local)
        check(chosen(platform=['BinaryActuatorDriver'],product=['BinaryActuatorDriver']))
        catalogue['A']['requires']=['platform:BinaryActuatorDriver','product:BinaryActuatorDriver'];(drivers/'catalog.json').write_text(json.dumps(catalogue));check(chosen(product=['A']))
        # Wrong source/header ownership cannot fall back to another catalogue.
        catalogue['A']['requires']=[]
        catalogue['A']['header']='../a.h';(drivers/'catalog.json').write_text(json.dumps(catalogue));check(chosen(product=['A']))
        catalogue['A']['header']='drivers/a.h'
        catalogue['A']['sources']=['../outside.cpp'];(drivers/'catalog.json').write_text(json.dumps(catalogue));check(chosen(product=['A']))
    with tempfile.TemporaryDirectory() as folder:
        fixture=Path(folder);platform=fixture/'platform';product=fixture/'product'
        shutil.copytree(ROOT/'src/transports',platform/'src/transports')
        shutil.copytree(ROOT/'include/transports',platform/'include/transports')
        source=platform/'src/components/drivers';headers=platform/'include/components/drivers';custom=product/'drivers'
        for directory in [source,headers,custom]:directory.mkdir(parents=True)
        (source/'catalog.json').write_text('{}')
        (custom/'Promoted.cpp').write_text('// custom')
        (custom/'Promoted.h').write_text('// header')
        entry={'header':'drivers/Promoted.h','factory':'new Promoted()','sources':['drivers/Promoted.cpp']}
        (custom/'catalog.json').write_text(json.dumps({'Promoted':entry}))
        manifest={'schema_version':2,'transports':{'ble':False},'drivers':{'platform':[],'product':['Promoted']}}
        (product/'build.json').write_text(json.dumps(manifest))
        before=load_build(platform,product)
        (custom/'Promoted.cpp').rename(source/'Promoted.cpp');(custom/'Promoted.h').rename(headers/'Promoted.h')
        entry.update(header='components/drivers/Promoted.h',sources=['src/components/drivers/Promoted.cpp'])
        (source/'catalog.json').write_text(json.dumps({'Promoted':entry}));(custom/'catalog.json').write_text('{}')
        try:load_build(platform,product)
        except ValueError as error:assert 'product:Promoted' in str(error)
        else:raise AssertionError('Implicit promotion fallback accepted')
        manifest['drivers']={'platform':['Promoted'],'product':[]};(product/'build.json').write_text(json.dumps(manifest))
        after=load_build(platform,product)
        assert before['compiled']==after['compiled'] and before['libraries']==after['libraries']
        assert 'registerFactory("Promoted"' in registration_header(after)
        # Library size is unbounded by the registry; one image has 13 optional slots.
        entries={'Driver'+str(i):entry for i in range(14)}
        (source/'catalog.json').write_text(json.dumps(entries))
        manifest['drivers']['platform']=list(entries)[:13]
        (product/'build.json').write_text(json.dumps(manifest))
        assert len(load_build(platform,product)['compiled'])==16
        manifest['drivers']['platform']=list(entries)
        (product/'build.json').write_text(json.dumps(manifest))
        try:load_build(platform,product)
        except ValueError as error:assert 'capacity' in str(error)
        else:raise AssertionError('Registry capacity exceeded')

    print('Build manifests passed: schema v2, explicit source resolution, promotion, selected ID collisions, capacity, mandatory core, dependency cycles, pinned-library conflicts, generated factories, product references and HTTP-only capability ceiling.')
if __name__=='__main__':main()
