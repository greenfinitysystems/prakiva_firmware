# ESP32-S3-N16R8: build the second controller from the app

The original product is preserved as `aquarium/product.json`. Its environment remains
`esp32-s3-devkitc-1`. The separate `bare/product.json` is selected by
`esp32-s3-board` (upload/monitor COM3); it starts with no sensors or actuators and requires no DS3231.
Product identity is different, so adopt this board as a separate controller.

## Build and first installation (Windows PowerShell)

From the firmware folder:

```powershell
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe"
& $pio run -e esp32-s3-board
& $pio run -e esp32-s3-board -t buildfs
# COM3 is configured for this profile. Close its serial monitor first.
& $pio run -e esp32-s3-board -t upload
# First installation only: creates LittleFS. This replaces existing filesystem data.
& $pio run -e esp32-s3-board -t uploadfs
& $pio device monitor --port COM3 --baud 115200
```

Do not upload the filesystem image to an existing configured controller unless
you intend to replace its files. Normal firmware upgrades do not require uploadfs.
Adopt the board, configure Wi-Fi, and synchronize its time from the app. Without
an RTC, synchronize after a power loss. Install the updated app too.

## Available physical resources

The developer-approved catalogue exposes GPIO 1, 2, 4?18, 21, 39?42 and 47.
All advertise digital input/output and PWM output; exposed GPIO 1, 2 and 4?18
also advertise ADC input. Up to eight distinct PWM output pins are permitted.
Strapping, native USB, serial console, module memory pins and common onboard RGB
pins are omitted. Verify your specific board's wiring before changing this list.
The platform trusts this catalogue; it does not infer pin capability.

Compiled generic drivers: binary output (optional active-low), PWM output
(configurable frequency), digital input (optional pull and inversion), and raw
12-bit ADC input (scale and offset). ADC readings are counts, not calibrated volts.
Resources may be shared only with the same driver and settings; inputs cannot
share an output pin. Shared outputs are explicitly permitted here and use the
last accepted command. Procedure ownership is shared by aliases of one output.
The user must coordinate conflicting policies.

## 1. Temperature/humidity response function

On the new board open Settings ? Resources ? Functions. Add `remote_environment`
with two named returns, `temperature: float` and `humidity: float`:

```lua
local seed = clock.valid and clock.unix or 0
return {
  temperature = util.random(200, 350, seed) / 10.0,
  humidity = util.random(350, 750, seed + 97) / 10.0
}
```

No dependencies are needed. This is a simulated feed, not a hardware measurement.
The IN endpoint below makes this function run once per controller-cycle snapshot,
even if no local sensor consumes it. Requests read that result; they never run Lua.

## 2. BLE IN feed

Resources ? Endpoints: add `temperature_feed`, direction IN, protocol BLE-JSON,
path `/temperature`, and a secret key agreed with the caller. Set **Reply with
function values** to `remote_environment`. Leave cached business fields empty:
this endpoint receives no measurements; it sends the prepared function fields.
Until a valid snapshot exists, calls receive `503 RESPONSE_UNAVAILABLE`.

## 3. BLE IN LED command

Add `led_input`, IN, BLE-JSON, path `/led`, the agreed secret key, and one cached
business field `value: float`. Leave response function unset. The external caller
sends `{"value":1.0}` or `{"value":0.0}`. The endpoint retains the command and
returns the ordinary acknowledgement; it does not write a pin itself.

## 4. Local LED actuator

Controls ? Actuators ? Add actuator:

- ID `remote_led`, display name `Remote LED`.
- Connection **Local hardware**, driver **Binary GPIO output**.
- Output **GPIO 16 / gpio_16**, active-low unchecked, safe value 0.
- Enable the actuator and choose **Resource value** policy.
- Command source `led_input.value`, unavailable/stale fallback 0.

Wire GPIO16 through a suitable series resistor to the LED anode; cathode to GND.
Save and Apply, then reboot explicitly to activate the new hardware and BLE IN
routes. The BLE server advertises only when an IN BLE endpoint exists at boot.
Commands become policy outputs on the next controller cycle, not inside the BLE
callback. Set cache freshness to the desired command lifetime; stale commands
fall back to the configured safe value.

## 5. Main Prakiva controller

Keep its aquarium build. In Connectivity, scan for and save a connection to this
second Prakiva board, replacing the former companion peer as needed.

- Temperature OUT: BLE-JSON, saved peer, `/temperature`, same secret, no invocation
  arguments, return fields `temperature: float`, `humidity: float`. Remove the
  companion-only `requests` field. Bind sensors to these two cached return fields.
- LED OUT: BLE-JSON, same peer, `/led`, same secret, required invocation argument
  `value: float`, actuator command argument `value`. No cached return fields are
  required: the new board acknowledges acceptance rather than echoing business data.

Bind the main controller's remote actuator destination to the LED OUT. Save,
Apply and reboot separately for topology changes. Test ON/OFF, stale fallback,
and disconnect/reconnect. IN acknowledgement confirms cache acceptance, not
physical LED feedback. Keep the two controller cycles in mind when observing delay.

## Declaration contract

User component declarations add `hardware` with `driver`, `resources` (port ?
resource ID), and typed `settings`. The same boot composition creates ordinary
components before registry initialization. Hardware sensor sources and actuator
destinations are local/read-only in their policy editors; change their physical
assignment in the component editor and reboot. Existing resource-backed components
continue to work unchanged. This feature does not export a merged built-in product
from the app yet.

## Build profiles

| Environment | Product | Upload / monitor | Developer logging |
| --- | --- | --- | --- |
| `esp32-s3-devkitc-1` | Aquarium | COM4 | Off |
| `esp32-s3-devkitc-1-dev` | Aquarium | COM4 | On |
| `esp32-s3-board` (default) | Bare board | COM3 | Off |
| `esp32-s3-board-http` | Bare board, HTTP only | COM3 | Off |

The bare board selects `custom_product_dir = products/bare`; the aquarium selects
`custom_product_dir = products/aquarium`. The bare build excludes OneWire,
DallasTemperature, DHT11 and simulator drivers. Generic GPIO/ADC/PWM, BLE, HTTP, scripting, OTA and diagnostics remain.
RTC support stays available in the platform; the bare product declares no RTC.
Registration and native procedure sources in the selected product directory compile
automatically. Driver sources and pinned libraries compile only when selected through
`build.json`: `drivers.platform` for the shipped library, `drivers.product` for custom
entries in the product's `drivers/catalog.json`. Driver registration is generated;
`registration.cpp` is reserved for native procedure registration.

```powershell
# Build then upload firmware only; no filesystem replacement.
& $pio run -e esp32-s3-board -t upload
& $pio run -e esp32-s3-devkitc-1 -t upload
# Use this instead of the normal aquarium profile when troubleshooting:
& $pio run -e esp32-s3-devkitc-1-dev -t upload
```

Ports can still be overridden with `--upload-port` when Windows assignments change.
For a bare-board debug build, set its `custom_developer_logging = 1` before building.


Build selection now comes from each product build.json; only selected driver sources
compile. Describe custom constructors, sources and pinned libraries in drivers/catalog.json.
Native procedures retain their product registration hook. See [BUILD_AND_RECOVERY.md](BUILD_AND_RECOVERY.md)
for optional BLE/HTTP-only profiles and configuration recovery.
