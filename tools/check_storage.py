"""Fault-inject filesystem operations around the production configuration writer."""
from pathlib import Path
import subprocess
from host_tools import host_compiler
ROOT=Path(__file__).resolve().parent.parent
def main():
    build=ROOT/'.pio/host-storage';build.mkdir(parents=True,exist_ok=True)
    executable=build/'storage.exe'
    subprocess.run([str(host_compiler()),'c++','-O2','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1','-I'+str(ROOT/'tools/tests/runtime-stubs'),'-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'),'-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),str(ROOT/'src/core/prakiva_storage.cpp'),str(ROOT/'tools/tests/storage_transaction_test.cpp'),'-o',str(executable)],check=True)
    for mode in ['new','legacy','recover','bypass','bad-marker']: subprocess.run([str(executable),mode],check=True,timeout=20)
    timing=build/'timing.exe'
    subprocess.run([str(host_compiler()),'c++','-O2','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1','-I'+str(ROOT/'tools/tests/runtime-stubs'),'-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'),'-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),str(ROOT/'src/core/prakiva_cycle_settings.cpp'),str(ROOT/'tools/tests/timing_failure_test.cpp'),'-o',str(timing)],check=True)
    subprocess.run([str(timing)],check=True,timeout=20)
if __name__=='__main__': main()
