# Build your product with PRAKIVA

Normal customization happens **only in this folder**. The supplied aquarium is a
working product implementation, not special code built into platform startup.
You do not edit `src/main.cpp`, the scheduler, protocol, registry or generated files.

## What you edit

| Location | Purpose |
| --- | --- |
| `product.json` | Product ID, hardware resources/pins, components, capabilities, ranges, units, native procedure declarations |
| `drivers/*.h`, `drivers/*.cpp` | Your hardware drivers and driver-specific settings |
| `registration.cpp` | Register your custom driver names and factories |
| `procedures/*.cpp` | Optional native operations; the supplied operation file implements `registerProductProcedures()` |
| `prakiva_sign_release.py` | Run this tool to sign releases; normally do not edit it |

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
If a new driver uses another library, add it to that file's `lib_deps` list with a
tested version. This also applies to framework libraries used only by product
sources, such as SPI; the product build receives explicitly resolved dependencies.
Build output is `.pio/build/esp32-s3-devkitc-1/firmware.bin`.
The build validates/expands `product.json`, generates embedded headers, includes
product sources and uses the public OTA key in `config/ota_public.pem`.
Never edit `.pio/build/.../generated_include`.

## Add a sensor without editing the platform

1. Copy **both** files from `../examples/sensor/` into `drivers/`. Rename the files,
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
resource/channel. For a custom actuator, start with `../examples/actuator/`.
Commands have already been normalized/scaled by the dispatcher: do not scale twice.
Sequences belong to Lua/native procedures, not a second driver-specific scheduler.

## Optional native C++ procedures

The existing `procedures/operation_test.cpp` demonstrates cooperative wait/complete
and implements `registerProductProcedures()`. Keep exactly one implementation of
that registration function. When adding a procedure, copy the commented example
from `../examples/native_procedure/`, call its registration helper from that existing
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

## OTA signing: key pair, not an expiring certificate

PRAKIVA verifies ECDSA P-256/SHA-256 signatures using a **raw public key**, not an
X.509 certificate. No certificate or certificate expiry is involved. The public
key is compiled into firmware; the private key signs a release on your computer.
The app transports the signed package and never needs the private key.

**Existing controllers:** keep the existing `config/ota_public.pem` and use its
matching original private key. Generating another key will not recover a lost key
or make existing controllers trust it. This reorganization preserves the supplied
public key unchanged. Builds never generate or replace keys automatically.

### Generate keys with OpenSSL for your own new product

Do this **before its first USB flash**, not casually on an established controller.
Use OpenSSL on PATH, or Git for Windows' executable:

```powershell
$opensslPath = 'C:\Program Files\Git\usr\bin\openssl.exe'
& $opensslPath version
$keyDirectory = Join-Path $env:USERPROFILE 'prakiva-signing'
New-Item -ItemType Directory -Force -Path $keyDirectory | Out-Null
$privateKey = Join-Path $keyDirectory 'prakiva_ota_private.pem'
if (Test-Path -LiteralPath $privateKey) { throw 'Key already exists. Keep it; do not overwrite it.' }
& $opensslPath genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -aes-256-cbc -out $privateKey
& $opensslPath pkey -in $privateKey -pubout -out config\ota_public.pem
```

OpenSSL prompts for a private-key passphrase. Keep both passphrase and a protected
backup of the private key **outside the repository**. Only the public PEM belongs
in Git. Rebuild and USB-flash your new product so that its firmware trusts this key.
Copying a different public key into the checkout does not change an already running
controller. No self-signed certificate or CSR is required.

### Build and sign an update

Update root `firmware_identity.json` with your version/build and a strictly increasing
`release_sequence`; the controller rejects equal/older OTA sequences. Product identity
and hardware revision must match the target. Then:

```powershell
& $pioPython -m platformio run -e esp32-s3-devkitc-1
& $pioPython product\prakiva_sign_release.py .pio\build\esp32-s3-devkitc-1\firmware.bin --key $privateKey
```

The signer detects OpenSSL on PATH or in Git for Windows. For another installation,
add `--openssl 'C:\your\openssl.exe'`. Encrypted keys can prompt for their passphrase
while checking key identity and signing; do not put the passphrase on the command line.

Outputs beside the image are `manifest.json`, `manifest.sig`, and
`prakiva-<product_id>-<release_sequence>.prkfw`. Select the **`.prkfw`** file in the app's
firmware update screen. It contains the application image, manifest and signature.
The signer checks image identity, selected product, matching signing/public keys and
the image's embedded key, then verifies the generated signature before publication.
It refuses existing outputs unless you explicitly add `--force`. You can instead use
`--output .pio\releases\new-release\update.prkfw` to choose a clean release directory.

### Deliberate key rotation

Keep a copy of the old public key and its private key. Put the new public key in
`config/ota_public.pem`, increase release metadata and build. Sign this transition
image with the **old** key, explicitly identifying the new image key:

```powershell
& $pioPython product\prakiva_sign_release.py .pio\build\esp32-s3-devkitc-1\firmware.bin --key 'C:\keys\old_private.pem' --public-key 'C:\keys\old_public.pem' --image-public-key config\ota_public.pem
```

After the update successfully boots/validates, subsequent releases use the new key.
Account for rollback: devices still running the old firmware still trust the old
key. If the trusted private key is lost, recovery requires a physical reflash with
an appropriate image; a new key alone cannot authorize OTA on the old firmware.

## Troubleshooting

* JSON validation error: fix the named ID/resource/binding before building.
* C++ compile/link error: check the class name, header include, implementation and
  factory entry; do not add another definition of a registration function.
* Component creation error at boot: registration name must match JSON, and fixed
  factory/component capacities must not be exceeded. A failed configure()/begin()
  reports its component ID. Investigate before operating the connected hardware.
* Signing mismatch: use the original matching private key; do not disable signature
  verification or regenerate keys to silence the error.
