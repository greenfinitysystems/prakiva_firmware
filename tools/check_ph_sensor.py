"""Exercise the real pH driver with deterministic ADC millivolts."""
from pathlib import Path
import subprocess
from host_tools import host_compiler

ROOT = Path(__file__).resolve().parent.parent

def main():
    output = ROOT / '.pio/host-ph'
    output.mkdir(parents=True, exist_ok=True)
    executable = output / 'ph.exe'
    subprocess.run([str(host_compiler()), 'c++', '-O2',
        '-I' + str(ROOT / 'tools/tests/runtime-stubs'),
        '-I' + str(ROOT / 'include'),
        '-I' + str(ROOT / '.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),
        '-include', str(ROOT / 'tools/tests/sensor-stubs/ph_test_io.h'),
        str(ROOT / 'src/components/drivers/prakiva_ph_sensor_driver.cpp'),
        str(ROOT / 'tools/tests/ph_sensor_test.cpp'), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True, timeout=15)

if __name__ == '__main__':
    main()
