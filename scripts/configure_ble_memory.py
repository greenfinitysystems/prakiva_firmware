"""Select NimBLE host memory without modifying SDK files or compiler defaults."""
from pathlib import Path
Import("env")

value = str(env.GetProjectOption("custom_ble_host_psram", "1")).strip()
if value not in ("0", "1"):
    raise RuntimeError("custom_ble_host_psram must be 0 or 1")
project = Path(env.subst("$PROJECT_DIR"))
output = Path(env.subst("$BUILD_DIR")) / "ble_memory"

def shim(build_env, filename, text):
    # Return a source node, not an early env.Object with captured build flags.
    # PlatformIO applies its normal release/debug/SDK flags to the final object.
    path = output / filename
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        path.write_text(text, encoding="utf-8")
    return build_env.File(str(path))

def configure_allocator(build_env, node):
    source = Path(node.srcnode().get_abspath())
    if value != "1" or not source.as_posix().endswith("/nimble/esp_port/port/src/exp_nimble_mem.c"):
        return node
    header = project / "include/core/prakiva_nimble_memory.h"
    return shim(build_env, "exp_nimble_mem.c",
        '// Generated NimBLE allocator translation unit. Do not edit.\n'
        + '#include "' + header.as_posix() + '"\n'
        + '#include "' + source.as_posix() + '"\n')

def configure_transport(build_env, node):
    source = Path(node.srcnode().get_abspath())
    if not source.as_posix().endswith("/src/transports/ble/prakiva_ble.cpp"):
        return node
    return shim(build_env, "prakiva_ble.cpp",
        '// Generated BLE policy guard translation unit. Do not edit.\n'
        + '#define PRAKIVA_BLE_HOST_PSRAM ' + value + '\n'
        + '#include "' + source.as_posix() + '"\n')

env.AddBuildMiddleware(configure_allocator, "*exp_nimble_mem.c")
env.AddBuildMiddleware(configure_transport, "*prakiva_ble.cpp")
