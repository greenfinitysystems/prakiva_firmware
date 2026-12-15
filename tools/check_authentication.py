"""Exercise real config + crypto-worker code against Windows' cryptographic reference."""
from pathlib import Path
import subprocess
import sys
from host_tools import host_compiler
ROOT=Path(__file__).resolve().parent.parent
def main():
    subprocess.run([sys.executable,str(ROOT/'tools/tests/auth_client_test.py')],env={**__import__('os').environ,'PYTHONPATH':str(ROOT/'tools')},check=True)
    build=ROOT/'.pio/host-auth';build.mkdir(parents=True,exist_ok=True)
    executable=build/'authentication.exe'
    subprocess.run([str(host_compiler()),'c++','-std=c++17','-O2','-DNOMINMAX','-DPRAKIVA_HOST_REAL_RTOS','-DPRAKIVA_ENABLE_TEST_MASTER_PIN=0','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1','-I'+str(ROOT/'tools/tests/auth-stubs'),'-I'+str(ROOT/'tools/tests/runtime-stubs'),'-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'),'-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),str(ROOT/'src/core/prakiva_config.cpp'),str(ROOT/'src/core/prakiva_auth_worker.cpp'),str(ROOT/'tools/tests/async_auth_test.cpp'),'-lbcrypt','-o',str(executable)],check=True)
    subprocess.run([str(executable)],check=True,timeout=90)
if __name__=='__main__':main()
