"""Exercise the actual OTA policy/scanner; crypto is separately tested with OpenSSL."""
from pathlib import Path
import subprocess
from host_tools import host_compiler
ROOT=Path(__file__).resolve().parent.parent
build=ROOT/'.pio/host-ota-identity';build.mkdir(parents=True,exist_ok=True)
command=[str(host_compiler()),'c++','-O2','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1']
for directory in ['tools/tests/ota-stubs','tools/tests/runtime-stubs','.pio/build/esp32-s3-devkitc-1/generated_include','include','.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src']:
    command.append('-I'+str(ROOT/directory))
output=build/'ota-identity.exe'
subprocess.run([*command,str(ROOT/'src/core/prakiva_ota_security.cpp'),str(ROOT/'tools/tests/ota_identity_test.cpp'),'-o',str(output)],check=True)
subprocess.run([str(output)],check=True)
