"""Exercise PSRAM ownership and real persistent services with allocation/write faults."""
from pathlib import Path
import subprocess
from host_tools import host_compiler

ROOT = Path(__file__).resolve().parent.parent

def main():
    build = ROOT / '.pio/host-memory'
    build.mkdir(parents=True, exist_ok=True)
    executable = build / 'memory.exe'
    sources = ['src/core/prakiva_alerts.cpp', 'src/core/prakiva_boot_log.cpp',
               'src/core/prakiva_calibration_service.cpp', 'src/core/prakiva_calibration_curve.cpp',
               'src/core/prakiva_curve_engine.cpp', 'src/components/core/prakiva_component_registry.cpp',
               'tools/tests/memory_services_test.cpp']
    subprocess.run([str(host_compiler()), 'c++', '-O2', '-DARDUINOJSON_ENABLE_ARDUINO_STRING=1',
                    '-I'+str(ROOT/'tools/tests/runtime-stubs'), '-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'),
                    '-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),
                    *[str(ROOT/source) for source in sources], '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True, timeout=20)

if __name__ == '__main__': main()
