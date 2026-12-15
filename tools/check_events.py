"""Exercise production sampled events without contacting a controller."""
from pathlib import Path
import subprocess
from host_tools import host_compiler
ROOT=Path(__file__).resolve().parent.parent
def main():
    build=ROOT/'.pio/host-events';build.mkdir(parents=True,exist_ok=True)
    executable=build/'events.exe'
    subprocess.run([str(host_compiler()),'c++','-O2','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1','-I'+str(ROOT/'tools/tests/runtime-stubs'),'-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'),'-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),str(ROOT/'tools/tests/event_runtime_test.cpp'),'-o',str(executable)],check=True)
    subprocess.run([str(executable)],check=True,timeout=20)
if __name__=='__main__':main()
