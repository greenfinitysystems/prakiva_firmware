"""Run actual procedure engine, runtime and dispatcher without controller operations."""
from pathlib import Path
import subprocess
from host_tools import host_compiler
from check_functions import CORE, SOURCE
ROOT=Path(__file__).resolve().parent.parent
def main():
    build=ROOT/'.pio/host-procedures';build.mkdir(parents=True,exist_ok=True)
    executable=build/'procedures.exe'
    sources=['src/scripting/prakiva_procedures.cpp','src/scripting/prakiva_lua_engine.cpp','src/product/prakiva_actuator_dispatcher.cpp','products/aquarium/registration.cpp','products/aquarium/procedures/operation_test.cpp','tools/tests/procedure_runtime_test.cpp']
    subprocess.run([str(host_compiler()),'c++','-O2','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1','-I'+str(ROOT/'tools/tests/runtime-stubs'),'-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'),'-I'+str(SOURCE),'-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),*[str(ROOT/s) for s in sources],*[str(ROOT/'.pio/host-functions'/(n+'.o')) for n in CORE],'-o',str(executable)],check=True)
    subprocess.run([str(executable)],check=True,timeout=20)
if __name__=='__main__':main()
