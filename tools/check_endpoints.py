"""Compile and exercise production endpoint code on Windows; no controller writes."""
from pathlib import Path
import subprocess
import sys
from host_tools import host_compiler
from host_transports import prepare_transports

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / ".pio/host-endpoints"


def main():
    BUILD.mkdir(parents=True, exist_ok=True)
    compiler = host_compiler()
    generated,contracts=prepare_transports(BUILD)
    common = [str(compiler), "c++", "-O2", "-DPRAKIVA_HOST_TEST", "-DARDUINOJSON_ENABLE_ARDUINO_STRING=1", "-I" + str(ROOT / "tools/tests/endpoint-stubs"), "-I" + str(ROOT / "include"), "-I" + str(ROOT / ".pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src")]
    common += ["-I"+str(generated)]
    runtime = BUILD / "endpoint-runtime.exe"
    subprocess.run([*common, str(ROOT / "src/product/prakiva_endpoint_contract.cpp"), str(ROOT / "src/product/prakiva_resource_manager.cpp"), *map(str,contracts), str(ROOT / "src/transports/prakiva_endpoint_transport.cpp"), str(ROOT / "src/transports/http/prakiva_http_provider.cpp"), str(ROOT / "src/transports/ble/prakiva_ble_provider.cpp"), str(ROOT / "tools/tests/endpoint_runtime_test.cpp"), "-o", str(runtime)], check=True)
    subprocess.run([str(runtime)], check=True, timeout=20, cwd=ROOT)
    contract = BUILD / "endpoint-contract.exe"
    subprocess.run([str(compiler), "c++", "-O2", "-DPRAKIVA_HOST_TEST", "-I" + str(ROOT / "include"), "-I" + str(ROOT / ".pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src"), str(ROOT / "src/product/prakiva_endpoint_contract.cpp"), *map(str,contracts), "-I"+str(generated), str(ROOT / "tools/tests/endpoint_contract_test.cpp"), "-o", str(contract)], check=True)
    subprocess.run([str(contract)], check=True, timeout=20, cwd=ROOT)


if __name__ == "__main__":
    main()
