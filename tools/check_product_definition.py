"""Exercise canonical product publication and real resolver ownership/lifetime."""
from pathlib import Path
import subprocess
from host_tools import host_compiler
ROOT=Path(__file__).resolve().parent.parent
def main():
    build=ROOT/'.pio/host-product';build.mkdir(parents=True,exist_ok=True)
    executable=build/'product.exe'
    sources=['src/product/prakiva_product_spec_processor.cpp','src/product/prakiva_capability_resolver.cpp','src/components/core/prakiva_component_registry.cpp','tools/tests/product_definition_test.cpp']
    subprocess.run([str(host_compiler()),'c++','-O2','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1','-I'+str(ROOT/'tools/tests/runtime-stubs'),'-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'),'-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),*[str(ROOT/s) for s in sources],'-o',str(executable)],check=True)
    subprocess.run([str(executable)],check=True,timeout=20)
if __name__=='__main__':main()
