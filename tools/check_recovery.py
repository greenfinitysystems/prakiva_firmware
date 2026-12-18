"""Compile the real recovery runtime for BLE-enabled and HTTP-only feature headers."""
from pathlib import Path
import subprocess
import json
import sys
from host_tools import host_compiler
from host_transports import prepare_transports
ROOT=Path(__file__).resolve().parent.parent

def main():
    build=ROOT/'.pio/host-recovery';build.mkdir(parents=True,exist_ok=True)
    for profile in ['esp32-s3-board','esp32-s3-board-http']:
        sys.path.insert(0,str(ROOT/'scripts'))
        from build_manifest import load_build
        selection=load_build(ROOT,ROOT/'products/bare','build-http.json' if profile.endswith('-http') else 'build.json')
        generated=build/profile/'include';(generated/'core').mkdir(parents=True,exist_ok=True)
        (generated/'core/prakiva_build_features.h').write_text('#pragma once\n#define PRAKIVA_BLE_ENABLED '+str(int(selection['manifest']['transports']['ble']))+'\n')
        (generated/'core/prakiva_build_manifest.h').write_text('#pragma once\nnamespace prakiva {inline constexpr char BUILD_MANIFEST[]=R"JSON('+json.dumps({'schema_version':1,'mandatory':['http','rtc'],'transports':selection['manifest']['transports'],'drivers':selection['compiled']})+')JSON";}')
        transport_include,contracts=prepare_transports(build/profile,ble=not profile.endswith('-http'))
        executable=build/(profile+'.exe')
        command=[str(host_compiler()),'c++','-O2','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1','-I'+str(ROOT/'tools/tests/runtime-stubs'),'-I'+str(ROOT/'include'),'-I'+str(generated),'-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),'-DPRAKIVA_HOST_TEST','-I'+str(transport_include),str(ROOT/'src/product/prakiva_endpoint_contract.cpp'),*map(str,contracts),str(ROOT/'src/core/prakiva_recovery.cpp'),str(ROOT/'src/components/core/prakiva_component_registry.cpp'),str(ROOT/'tools/tests/recovery_runtime_test.cpp'),'-o',str(executable)]
        subprocess.run(command,check=True);subprocess.run([str(executable)],check=True,timeout=20)
if __name__=='__main__':main()
