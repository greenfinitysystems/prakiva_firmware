"""Run the real acquisition/Lua/scheduler pipeline with deterministic hardware substitutes."""
from pathlib import Path
import concurrent.futures
import subprocess
from host_tools import host_compiler
from host_transports import prepare_transports
from check_functions import CORE, SOURCE

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / '.pio/host-control'

def main():
    BUILD.mkdir(parents=True, exist_ok=True)
    compiler = host_compiler()
    generated,contracts=prepare_transports(BUILD)
    common = [str(compiler), 'c++', '-O2', '-DARDUINOJSON_ENABLE_ARDUINO_STRING=1', '-I'+str(ROOT/'tools/tests/runtime-stubs'), '-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'), '-I'+str(SOURCE), '-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src')]
    common += ['-I'+str(generated)]
    files = [
        'src/core/prakiva_debug.cpp', 'src/core/prakiva_data_acquisition.cpp', 'src/scripting/prakiva_functions.cpp',
        'src/scripting/prakiva_lua_engine.cpp', 'src/scripting/prakiva_procedures.cpp', 'src/components/core/prakiva_component_registry.cpp',
        'src/scheduler/prakiva_scheduler.cpp', 'src/scheduler/prakiva_evaluator_registry.cpp',
        'src/scheduler/prakiva_policy_state_store.cpp', 'src/scheduler/prakiva_curve_evaluators.cpp',
        'src/scheduler/prakiva_threshold_evaluator.cpp', 'src/core/prakiva_curve_engine.cpp',
        'src/product/prakiva_actuator_dispatcher.cpp', 'src/product/prakiva_endpoint_contract.cpp',
        'tools/tests/control_pipeline_test.cpp',
    ]
    files += [str(path.relative_to(ROOT)) for path in contracts]
    def compile_one(name):
        obj=BUILD/(Path(name).stem+'.o')
        flags=['-DPRAKIVA_HOST_TEST'] if name.endswith('prakiva_endpoint_contract.cpp') else []
        completed=subprocess.run([*common,*flags,'-c',str(ROOT/name),'-o',str(obj)],capture_output=True,text=True)
        if completed.returncode: raise RuntimeError(name+'\n'+completed.stderr)
        return obj
    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
        objects=list(pool.map(compile_one,files))
    objects += [ROOT/'.pio/host-functions'/(name+'.o') for name in CORE]
    executable=BUILD/'control.exe'
    subprocess.run([str(compiler),'c++',*map(str,objects),'-o',str(executable)],check=True)
    subprocess.run([str(executable)],check=True,cwd=ROOT,timeout=30)
    sensor=BUILD/'sensor-service.exe'
    subprocess.run([*common,'-I'+str(ROOT/'tools/tests/sensor-stubs'),str(ROOT/'src/components/drivers/prakiva_ds18b20_sensor_driver.cpp'),str(ROOT/'tools/tests/sensor_service_test.cpp'),'-o',str(sensor)],check=True)
    subprocess.run([str(sensor)],check=True,timeout=20)
    dht=BUILD/'dht-failures.exe'
    subprocess.run([*common,'-include',str(ROOT/'tools/tests/sensor-stubs/dht_test_io.h'),str(ROOT/'src/components/drivers/prakiva_dht11_sensor_driver.cpp'),str(ROOT/'tools/tests/dht_failure_test.cpp'),'-o',str(dht)],check=True)
    subprocess.run([str(dht)],check=True,timeout=20)

if __name__=='__main__': main()
