# Build your product with PRAKIVA

Normal customization happens **only in your selected product subfolder**. The supplied aquarium is a
working product implementation, not special code built into platform startup.
You do not edit `src/main.cpp`, the scheduler, protocol, registry or generated files.

See [BOARD_BUILDER.md](BOARD_BUILDER.md) for the separate blank-board profile and app-created GPIO components. The aquarium definition is `aquarium/product.json`; the bare template is `bare/product.json`.

## What you edit

Paths below are relative to `products/<your-product>/`. Shared guides and the
signing tool stay directly under `products/`. The platform stays in `src/` and
`include/`; no platform implementation is copied into a product.

| Location | Purpose |
| --- | --- |
| `release.json` | Product software version and strictly increasing OTA release sequence |
| `ota_public.pem` | Public OTA verification key; private key stays outside the repository |
| `product.json` | Product ID, hardware resources/pins, components, capabilities, ranges, units, native procedure declarations |
| `drivers/*.h`, `drivers/*.cpp` | Your hardware drivers and driver-specific settings |
| `registration.cpp` | Register your custom driver names and factories |
| `procedures/*.cpp` | Optional native operations; the supplied operation file implements `registerProductProcedures()` |
| `../prakiva_sign_release.py` | Run this tool to sign releases; normally do not edit it |

PlatformIO compiles registration and all `.cpp` files under `drivers/` and
`procedures/`, including subdirectories. Headers can live beside their source files.
Files under `examples/`, Python scripts, keys and documentation are not firmware
sources. Do not leave an unwanted `.cpp` copy in an active product source folder.

The supplied drivers are DS18B20, DHT11 (two logical measurements sharing one wire),
and clearly named simulated sensors/actuators. pH and water distance currently use
simulated readings. Replace those implementations/declarations for real hardware.
The DHT11 implementation supports one physical DHT11, shared by its two channels.

Reusable `BinaryActuatorDriver`, `PwmActuatorDriver`, `ResourceSensorDriver`,
`RemoteHttpActuatorDriver` and `ProcedureActuatorDriver` remain platform-provided.
Use them in JSON directly; do not register or copy them again.

## Build the supplied product first

Open PowerShell in the firmware checkout. Install VS Code PlatformIO and its pinned
project dependencies using the normal PlatformIO build. The local Windows CLI is:

```powershell
$pioPython = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'
& $pioPython -m platformio run -e esp32-s3-devkitc-1
```

The default board is ESP32-S3 N16R8: 16 MiB flash, 8 MiB OPI PSRAM. Changing board,
library dependencies or serial ports is an advanced setting in root `platformio.ini`.
The default aquarium profile targets COM4. `esp32-s3-board` targets COM3 and uses
`products/bare`, without aquarium drivers or OneWire/DallasTemperature.
`esp32-s3-devkitc-1-dev` targets COM4 with developer logging. See
[BOARD_BUILDER.md](BOARD_BUILDER.md#build-profiles) for the profile commands.
If a new driver uses another library, add it to that file's `lib_deps` list with a
tested version. This also applies to framework libraries used only by product
sources, such as SPI; the product build receives explicitly resolved dependencies.
Build output is `.pio/build/esp32-s3-devkitc-1/firmware.bin`.
The build validates/expands `product.json`, generates embedded headers, includes
product sources and uses the public OTA key in the selected product's `ota_public.pem`.
Never edit `.pio/build/.../generated_include`.

## Create another product

1. Copy `products/bare` to `products/my_product`.
2. Edit its `product.json`, including a distinct product ID and correct hardware resources.
3. Add custom sources under its `drivers/` and `procedures/`, and register them in
   `registration.cpp`. Keep exactly one implementation of each product registration hook.
4. Add an environment to `platformio.ini`:

```ini
[env:my-product]
custom_product_dir = products/my_product
upload_port = COM5
monitor_port = COM5
```

Shared board settings, core dependencies and logging defaults come from `[env]`.
If the new product needs additional libraries, set `lib_deps` to
`${env.lib_deps}` followed by its pinned dependencies. To enable debug logging,
set `custom_developer_logging = 1`. Build with `pio run -e my-product`.
Only this directory's registration, drivers and procedures compile for that profile;
files belonging to other products are excluded. No source-filter option is needed.

## Add a sensor without editing the platform

1. Copy **both** files from repository `examples/sensor/` into your product's `drivers/`. Rename the files,
   class and local include together. The template compiles but returns invalid
   readings until you implement it; it never invents a good zero.
2. Implement `configure()`, `begin()` and `get()`. Use `update()` only if hardware
   conversion needs servicing between controller cycles.
3. Include its header in `registration.cpp` and add its factory. For example:

```cpp
#include "drivers/ExampleSensor.h"
// Inside registerProductDrivers(), before the existing return expression:
if (!registry.registerFactory("ExampleSensor", []() -> IComponent * {
    return new ExampleSensor();
})) return false;
```

4. Add a component and public sensor capability to `product.json`. Merge these
   entries into the existing arrays; do not replace the whole document:

```json
{
  "id": "example_sensor_driver",
  "driver": "ExampleSensor",
  "component_type": "sensor",
  "resources": {"data": "your_input_resource"},
  "source_editable": false
}
```

```json
{
  "id": "example_sensor",
  "name": "Example measurement",
  "kind": "sensor",
  "channels": [{
    "id": "value", "label": "Measurement", "valueType": "analog",
    "unit": "cm", "min": 0, "max": 100, "supportedPolicies": [],
    "binding": {"component_id": "example_sensor_driver"}
  }]
}
```

`your_input_resource` must name a declared GPIO resource with direction `input`.
Choose an electrically suitable **unclaimed** GPIO or reuse/rename an existing
unused resource. Do not declare the same GPIO twice. Shared input/bus ownership
must be explicit; it does not make incompatible physical protocols shareable.
Keep the existing RTC service resource declarations; phone time works without an
RTC, but retaining time over power loss requires the supported battery-backed RTC.

Driver names match registration exactly, including case. Component IDs are stable
identities, not display names; changing/removing them can invalidate saved bindings.
New products should use a distinct `specification.product_id` and appropriate
hardware revision. The JSON schema reference is `../docs/product-definition.md`.

### Driver lifecycle and boundaries

* `configure(const ComponentConfiguration&)` receives read-only declarations and resource
  lookup helpers before `begin()`. Copy settings you need; do not retain borrowed
  JSON views or start hardware here. Return false for missing/invalid configuration.
  `setup.gpio("data", "input", pin)` resolves the named port and rejects reserved
  ESP32-S3 N16R8 pins. Additional device-specific validation belongs in your driver.
* `begin()` initializes hardware. Return false on failure. Actuators must establish
  their safe electrical state before accepting commands; use suitable external
  hardware to maintain safety during reset and before firmware initialization.
* Sensor `get()` publishes a reading once per controller cycle. Set numeric value,
  type, unit, timestamp, validity and status honestly. Acquisition does not belong
  in a Lua function. Invalid/disconnected data must remain invalid.
* `update()` advances bounded, nonblocking work. Do not add long delays, unbounded
  polling loops, interrupt-masked waits or private tasks for routine servicing.
* The platform owns instances returned by factories. Use the platform log macros
  and normal interfaces; do not reach into scheduler/global runtime internals.

For an ordinary GPIO/PWM output, use the built-in driver and declare its output
resource/channel. For a custom actuator, start with repository `examples/actuator/`.
Commands have already been normalized/scaled by the dispatcher: do not scale twice.
Sequences belong to Lua/native procedures, not a second driver-specific scheduler.

## Optional native C++ procedures

The aquarium's `procedures/operation_test.cpp` demonstrates cooperative wait/complete
and implements `registerProductProcedures()`. Keep exactly one implementation of
that registration function. The bare template supplies an empty implementation
in `registration.cpp`; extend that function when using the bare template.
When adding a procedure, copy the commented example
from repository `examples/native_procedure/`, call its registration helper from that existing
function, and declare the matching native `entry_point` in `product.json`.
Declare its helper in the same `prakiva` namespace before calling it, for example
`bool registerExampleProcedure();`. Extend the existing registration function's
return expression with `&& registerExampleProcedure()`; do not create a second
`registerProductProcedures()` definition.
Declare required channels/permissions; use the common runtime for ownership,
waiting, timeout and safe cleanup. Never sleep inside a native callback.
See `../docs/native-procedures.md` and `../docs/procedures.md`.

## Validate, then upload

```powershell
& $pioPython tools/check_product_spec.py
& $pioPython tools/validate.py
# Optional: also check the sibling app checkout
& $pioPython tools/validate.py --skip-build --with-app
# Only when ready to change your attached controller:
& $pioPython -m platformio run -e esp32-s3-devkitc-1 -t upload
& $pioPython -m platformio device monitor
```

Validation never contacts a controller. Product/template checks compile examples
and test signing with temporary test keys, not your real private key. Full checks
require OpenSSL (Git for Windows' bundled OpenSSL is detected automatically).
First builds may download the pinned toolchain/Lua/dependencies; the running product
itself needs neither an internet connection nor an additional server.
Changing the compiled product requires a firmware update and reboot. App Apply
still acknowledges before a separately requested reboot for user topology changes.

## Platform versions, product releases and OTA signing

Read [RELEASING.md](RELEASING.md) for the complete first-USB-installation,
development USB, signed OTA and deliberate key-rotation workflow.

Root `firmware_identity.json` owns shared platform version/build/hardware family.
Each product owns `release.json` (product version and release sequence) and
`ota_public.pem` (its public verification key). Selecting `custom_product_dir`
selects all of them automatically. Private keys remain outside the checkout.

The supplied products retain the original trust key and release sequence 11632.
Their key files are independently editable but currently contain the same key.
No replacement key was generated. Use the original matching private key for existing
controllers; increment the selected product sequence above the installed sequence
before preparing an OTA update. USB uploads do not require a signed package.

## Troubleshooting

* JSON validation error: fix the named ID/resource/binding before building.
* C++ compile/link error: check the class name, header include, implementation and
  factory entry; do not add another definition of a registration function.
* Component creation error at boot: registration name must match JSON, and fixed
  factory/component capacities must not be exceeded. A failed configure()/begin()
  reports its component ID. Investigate before operating the connected hardware.
* Signing mismatch: use the original matching private key; do not disable signature
  verification or regenerate keys to silence the error.
