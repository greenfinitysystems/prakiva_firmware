"""Check the production diagnostics service with deterministic SDK substitutes."""
from pathlib import Path
import subprocess
from host_tools import host_compiler
ROOT=Path(__file__).resolve().parent.parent
def main():
    build=ROOT/'.pio/host-diagnostics';build.mkdir(parents=True,exist_ok=True)
    executable=build/'diagnostics.exe'
    subprocess.run([str(host_compiler()),'c++','-O2','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1','-I'+str(ROOT/'tools/tests/diagnostics-stubs'),'-I'+str(ROOT/'tools/tests/runtime-stubs'),'-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'),'-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),str(ROOT/'src/core/prakiva_system_diagnostics.cpp'),str(ROOT/'tools/tests/system_diagnostics_test.cpp'),'-o',str(executable)],check=True)
    subprocess.run([str(executable)],check=True,timeout=20)
if __name__=='__main__':main()
