> User topology and lifecycle: [user-components.md](user-components.md). Empty reserved slots are retired; retained sensor history is remapped by permanent ID.

# Sensor resources

This is the current sensor contract. It supersedes the former virtual-sensor and
parameter-editor model. Update both firmware and app, then reconnect to refresh discovery.

## One sensor, one resource source

Every sensor has the same identity, unit, calibration, validity, history and policy interface.
Its source is selected independently:

| Resource ID | Ownership | Example return |
| --- | --- | --- |
| `local:<component_id>` | Developer-defined local reading or simulator | `value` |
| `function:<function_id>` | Independent user-authored Lua definition | Any declared numeric/bool field |
| `<endpoint_id>` | Existing user endpoint declaration/cache | Any declared numeric/bool field |

The local/function prefixes reserve namespaces that cannot collide with endpoint IDs.
GPIO/bus declarations still configure native drivers; the sensor-source catalogue projects
their acquired values into local data resources. Multiple sensors may consume one data
resource without starting additional acquisition. Function resources are not HTTP workers.

The persisted source contract is exclusively:

```json
{
  "sensor_sources": {
    "water_temperature_sensor_driver": {
      "resource_id": "local:water_temperature_sensor_driver", "return_field": "value"
    },
    "water_distance_sensor_driver": {
      "resource_id": "function:tank_level", "return_field": "level"
    },
    "weather_temperature": {
      "resource_id": "weather_feed", "return_field": "temperature"
    }
  }
}
```

Neither `function_id` nor `parameters` belongs in a new binding. Both resource ID and field
must be strings and no other fields are accepted. An explicit pair of empty strings disables
a source. With no override, a native sensor uses its advertised local default; a user-created logical
resource sensor remains unbound. See [user-components.md](user-components.md) for its declaration. Sensors accept float/int/bool outputs, not strings.

`get_capabilities.sensor_sources` contains every sensor's component/capability/channel IDs,
driver and optional `default_source`. `function_capabilities.local_resources` advertises
native IDs, return fields and `kind:local|simulator`. User functions contribute the
`function:` namespace from `configuration.functions`; endpoints in either direction contribute their declared cached business fields
from `configuration.user_resources`. The app combines these into one source selector.

## Runtime

Local drivers acquire once in the existing acquisition owner. Local data resources expose
those raw values; the consuming sensor applies its own calibration, even when another
sensor uses the same local source. Snapshot publication remains atomic.

Endpoint cache values and sample timestamps are copied under the same resource lock, once
per logical image, and reused by both bound sensors and Lua. No network request is started
by a sensor source or Lua lookup. Invalid, missing or nonfinite values remain invalid.

Function-backed sensors and declared function/sensor dependencies share topological order
and cycle validation. Required functions run once per image; unused definitions remain
DORMANT. Failure invalidates downstream results. Derived samples retain their timestamp
between images, rather than pretending a cached value was newly acquired. Native local
acquisition continues on its existing cadence.

Source-only changes apply live when boot topology is unchanged. Changes to endpoint declarations,
actuator bindings or user-component topology require an explicit reboot; while pending, new
source/function/policy settings wait together. See user-components.md for safe actuator retirement.
Source changes never directly command an actuator. Existing threshold policies consume
the resulting ordinary sensor snapshot as before.

## Retired mechanism and migration

`IVirtualSensorDriver`, driver input/parameter callbacks, `VirtualSensorParameterEditor`,
`DormantVirtualSensorDriver` and discovery's `virtual_sensors` are retired. Product sensor
components now use `component_type:sensor`. `ResourceSensorDriver` supplies user-created logical sensors;
native readers and developer-configured simulators implement ordinary `ISensorDriver`.

pH and Water Level are still simulators in this product, not connected physical probes.
Their developer defaults remain local simulator resources, visibly labelled in the selector.
There is no user-facing simulator parameter editor. User-defined variations are separate
Lua functions with constants in their code, without external arguments or instances.

Saved legacy `virtual_sensors` configurations are upgraded in memory at load and on
configuration preparation/Apply:

- Endpoint bindings become `sensor_sources` entries unchanged.
- Former `{function_id,return_field}` entries become resource IDs `function:<id>`.
- Saved pH/Water Level parameter settings become named `migrated_<component_id>` functions.
  Constant settings become constant-return scripts. Random range settings become scripts
  scaling the corresponding local simulator sample into the former configured range.
  Constants are editable in the generated source. Existing units/calibration/history IDs
  remain unchanged. Colliding function names get a suffix; existing code is not overwritten.
- Unknown legacy calculation drivers, conflicting old/new entries or invalid settings
  fail explicitly. A failed migration does not write to storage. The next successful Apply
  persists the canonical configuration using the existing atomic save path.

The function count limit is now 16, providing room for migrated definitions; source size,
128 KiB per-VM payload cap and total 48 KiB persisted-configuration limit still apply.
Migration can still fail admission if the candidate exceeds those bounds.

Legacy local binding drafts are converted by the app. Parameter drafts are retained separately
and shown in Controls for review against migrated functions; they do not silently replace
saved controller values. Explicit Restore from Controller discards them.

Authenticated `prepare_configuration` accepts `{configuration:{...}}` alongside the normal
envelope, migrates and validates a candidate, and returns `data.configuration` without
persisting, activating scripts, acquiring inputs or issuing commands. Backup restore uses
that prepared payload for its write and read-back comparison, retaining recovery behavior.

## Device acceptance check

1. Install the updated normal firmware and app. Reconnect; confirm native measurements and
   any migrated functions still work. Review retained parameter drafts if Controls shows them.
2. Open Functions: the icon-only heading and tiles must show ƒ(x). Tap a tile: Refresh/Edit
   are at the top, section headings are compact, and status is requested only on opening.
3. In Controls, inspect native sensors: their local source should be selected by default.
   Choose an existing IN endpoint field, Save and Apply; verify value and invalidity.
4. Create a function returning `{value=42,available=false}` with float/bool fields. It stays
   DORMANT until a sensor consumes it. Bind Water Level or a custom slot to its `value`:
   expect 42 after the next image. The sensor keeps its existing identity/history.
5. Verify a function-backed sensor dependency chain, cycle rejection, invalid output,
   explicit unbinding and reboot persistence. Check that one sensor's calibration does not
   change another sensor using the same source.
6. Restore a legacy backup on a test controller and verify canonical read-back. Keep a
   recovery backup; existing product/firmware/hardware compatibility checks still apply.

Automated evidence: production ESP32 compile; `tools/check_functions.py` tests the real Lua
engine and migration core; app `node tools/check-resource-bindings.mjs` tests real app modules
with mocked HTTP, including preparation and verified restore. Browser checks cover phone
and tablet layouts and inline SVG visibility in default, instrument and digital themes.
Integrated hardware migration/source behavior still requires the checks above. No board
was flashed by this development task.

## Apply acknowledgement and reboot troubleshooting

Apply validates, persists, activates sources/functions and reloads policies before returning
its success acknowledgement. It never schedules a reboot or clears an owner session.
Endpoint declaration changes wait for an explicit reboot in Maintenance.

Configuration migration works directly on the request-owned subtree. Do not reintroduce a
recursive copy of the complete nested app configuration on the HTTP task stack. Preparation
responses also serialize that subtree directly instead of copying it into another document.

`[APPLY MEMORY]` logs include each stage, uptime, minimum free task stack and heap figures.
On an unexpected restart, capture these lines and the following boot/reset reason/backtrace.
`[SYSTEM] Reboot requested; restarting` indicates the explicit scheduled-reboot path; a
panic, stack-canary or watchdog report needs separate diagnosis. A successful compile or
host regression test alone does not establish that a reported hardware reset is resolved.
