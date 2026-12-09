"""Exercise the production C++ Lua engine on Windows without flashing hardware."""
from pathlib import Path
import concurrent.futures
import subprocess
import sys
from host_tools import host_compiler

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / ".pio/host-functions"
SOURCE = ROOT / ".pio/runtime-sources/lua-5.5.1/src"
CORE = "lapi lauxlib lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring ltable ltm lundump lvm lzio".split()


def main():
    BUILD.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, str(ROOT / "scripts/product_spec.py"), str(ROOT / "tools/tests/fixtures/aquarium-product.json"), "--output", str(ROOT / ".pio/test-product-spec.expanded.json")], check=True)
    zig = host_compiler()
    if not SOURCE.exists():
        raise RuntimeError("Run the production PlatformIO build once to prepare pinned Lua sources")
    sources = [SOURCE / (name + ".c") for name in CORE]
    sources += [ROOT / "src/scripting/prakiva_lua_engine.cpp", ROOT / "src/scripting/prakiva_sensor_source_migration.cpp", ROOT / "src/product/prakiva_user_components.cpp", ROOT / "src/product/prakiva_channel_contract.cpp", ROOT / "tools/tests/function_engine_test.cpp"]
    def compile_one(source):
        obj = BUILD / (source.stem + ".o")
        cmd = [str(zig), "c++" if source.suffix == ".cpp" else "cc", "-O2", "-DPRAKIVA_HOST_TEST", "-DLUAI_MAXCCALLS=40", "-I" + str(ROOT / ".pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src"), "-I" + str(SOURCE), "-I" + str(ROOT / "include"), "-c", str(source), "-o", str(obj)]
        completed = subprocess.run(cmd, capture_output=True, text=True)
        if completed.returncode:
            raise RuntimeError(f"{source.name}:\n{completed.stderr}")
        return obj
    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
        objects = list(pool.map(compile_one, sources))
    executable = BUILD / "functions.exe"
    subprocess.run([str(zig), "c++", *map(str,objects), "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True, timeout=20, cwd=ROOT)
    dispatcher = BUILD / "channel-dispatch.exe"
    subprocess.run([str(zig), "c++", "-O2", "-I" + str(ROOT / "tools/tests/stubs"), "-I" + str(ROOT / "include"), str(ROOT / "src/product/prakiva_actuator_dispatcher.cpp"), str(ROOT / "tools/tests/channel_dispatch_test.cpp"), "-o", str(dispatcher)], check=True)
    subprocess.run([str(dispatcher)], check=True, timeout=20, cwd=ROOT)
    # Compile the actual asynchronous actuator driver with deterministic fake transport/time.
    actuator = BUILD / "actuator.exe"
    subprocess.run([str(zig), "c++", "-O2", "-I" + str(ROOT / "tools/tests/stubs"), "-I" + str(ROOT / "include"), "-I" + str(ROOT / ".pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src"), str(ROOT / "src/components/drivers/prakiva_remote_http_actuator_driver.cpp"), str(ROOT / "tools/tests/remote_actuator_test.cpp"), "-o", str(actuator)], check=True)
    subprocess.run([str(actuator)], check=True, timeout=20, cwd=ROOT)



if __name__ == "__main__": main()
