# PRAKIVA Lua functions

Functions are independent saved Lua definitions with named scalar returns. They can remain unused (DORMANT); only functions required by a function-backed sensor execute, directly or through declared dependencies. Functions never acquire data, send commands, modify configuration or change other snapshot values. Procedures remain a future feature.

## Configuration and access

```json
{
  "functions": {
    "adjusted": {
      "source": "local value=0 if sensors.water_temperature_sensor_driver.valid then value=math.round(sensors.water_temperature_sensor_driver.value+1.5,2) end return {value=value}",
      "returns": {"value":"float"},
      "dependencies": [],
      "sensor_dependencies": ["water_temperature_sensor_driver"],
      "actuator_dependencies": [],
      "resource_dependencies": []
    }
  },
  "sensor_sources": {
    "derived_temperature": {"resource_id":"function:adjusted","return_field":"value"}
  }
}
```

Declare every sensor, actuator, information-source endpoint and function accessed by a script. IDs refer to proposed configuration declarations, never to a worker that merely remains loaded pending reboot. Dependencies also prevent deleting a referenced object. Functions and function-backed sensor dependencies share cycle validation and topological execution order. Declare upstream function IDs in dependencies, sensor IDs in sensor_dependencies, actuator IDs in actuator_dependencies, information-source endpoint IDs in resource_dependencies. Local resource aliases need no endpoint dependency. Dependency declarations are not lists of consumers.

Sensor validity remains readable even when its value is unavailable, so scripts can choose their own fallback. Declared function dependencies must have valid same-image results. Missing, invalid, undeclared values cause an error when accessed; they never silently turn into zero. Read-only userdata protects both namespace objects and the global environment. No os, io, package, load, debug, coroutine or standard random state is exposed.

Function/return IDs use [A-Za-z_][A-Za-z0-9_]{0,63}. Limits: 16 functions, 4096 UTF-8 source bytes each, 1-16 named fields, 128 bytes per returned string. Allowed return types: float (finite double), int (signed 32-bit integral), bool and string. Return exactly the declared fields in a plain flat table. Zero and false are valid; nil/missing/extra/nested/nonfinite outputs fail. Numeric sensor bindings accept float/int/bool, mapping booleans to 0/1. String returns can be consumed by other scripts.

## Frozen process image

| Input | Meaning |
| --- | --- |
| sensors.<component_id>.value | Calibrated value, present only when valid |
| sensors.<component_id>.valid / timestamp / unit | Validity, acquisition UTC Unix seconds (zero unknown), unit |
| actuators.<component_id>.value / state / valid | Captured numeric readback, nonzero boolean state, readback validity |
| resources.<endpoint_id>.<field> | Cached valid endpoint scalar |
| status.endpoints.<endpoint_id>.received / valid / busy / state | Frozen endpoint runtime status, even without usable business data |
| resources["local:<component_id>"].value / valid / timestamp | Raw native acquisition alias |
| functions.<id>.<field> | Validated declared upstream result from this image |
| clock.valid | Whether controller time is valid |
| clock.unix | Process-image capture time, UTC Unix seconds |
| clock.year / month / day / hour / minute / second | Captured fields in the controller scheduling offset |
| clock.weekday | Monday=1 through Sunday=7 |

### Endpoint status

The read-only `status` namespace starts with `status.endpoints`. Sensor and actuator
status already exposed in their existing views remains unchanged; no other `status`
collections are implemented yet. Declare each endpoint under `resource_dependencies`.
This authorizes both its status and its available business fields, and prevents deleting
it while referenced. Action-only endpoints may be declared for status access, but cannot
be selected as numeric data sources. Existing declarations and scripts need no migration.

| Field | Meaning |
| --- | --- |
| `received` | At least one validated business-data sample received by this endpoint runtime since boot; remains true after expiry, failures or retirement |
| `valid` | Business values are present and usable in this same process image, including freshness |
| `busy` | An endpoint operation is pending/in progress; a previous fresh sample may still be valid |
| `state` | Diagnostic runtime state, such as `NOT_STARTED`, `STALE` or `RETIRED`; use `valid` for control decisions |

Status and business fields are copied under the same endpoint lock. Lua reads only the
frozen copy; checking status never performs HTTP, acquisition or script execution. Before
the first valid sample, `received` and `valid` are false. Invalid requests do not count as
received samples. Action-only calls never produce business samples, so those two flags
remain false even after successful calls; inspect `state`/`busy` for operation diagnostics.
An unavailable runtime or a contended nonblocking snapshot read reports `UNAVAILABLE`
with all flags false for that image. No credentials, headers or request bodies are exposed.

```lua
-- Endpoint dependency: heater_1. Named return: command (float).
if not status.endpoints.heater_1.valid then
    return { command = 0.0 }
end
return { command = resources.heater_1.value and 1.0 or 0.0 }
```

This example assumes a boolean business field named `value`. Unlike a nil check on
`resources.heater_1`, checking status is supported before the first sample and after
expiry. Directly reading missing/invalid/undeclared business fields still raises an error.

Use bracket notation for IDs that are Lua keywords. Clock fields other than valid are absent when the clock is invalid. A sensor's acquisition timestamp may precede clock.unix because the image can contain cached readings. All functions in one image see the same frozen clock and input copies. Local resource staging reuses JSON nodes; cached sensor/actuator IDs and units are owned copies, not pointers into a temporary manifest. Each Lua image still receives its own frozen copy. Endpoint workers continue independently; frozen copies do not imply simultaneous remote sampling. Reading any input never triggers acquisition.

## Built-in library

get_capabilities.function_capabilities.builtins is the installed firmware's catalogue of collection, name, signature and description. The app renders that catalogue as its reference. Collections are read-only.

| API | Contract |
| --- | --- |
| math.abs(x), floor(x), ceil(x), sqrt(x) | Finite scalar; sqrt requires x >= 0 |
| math.min(x,...), max(x,...) | 1-64 finite numeric arguments |
| math.round(x,places) | Required integral places from -9 through 9; ties away from zero |
| math.clamp(x,lower,upper) | Inclusive ordered limits |
| math.lerp(start,end,fraction) | Linear interpolation, with extrapolation outside 0-1 |
| math.log(x), exp(x) | Natural logarithm/exponential; log requires x > 0 |
| math.pi | Numeric constant, not a call |
| stats.sum(x,...), mean(x,...), median(x,...), stddev(x,...) | 1-64 finite numeric arguments; no implicit skipping of missing/invalid inputs |
| util.random(minimum,maximum,seed) | Deterministic inclusive signed-32-bit integer bounds; integral seed in +/-9007199254740991; no shared state; not cryptographic |
| util.map(x,inputMin,inputMax,outputMin,outputMax) | Input bounds must differ; reversed bounds and extrapolation allowed; no implicit clamp |
| util.inTimeWindow(hour,minute,startHour,startMinute,endHour,endMinute) | Boolean daily window, including midnight crossings; start inclusive, end exclusive; equal bounds empty |

Median averages the middle two values for an even count. Standard deviation is population standard deviation (divide by N); one input returns zero. Inputs must be actual Lua numbers, not numeric strings or booleans. Wrong arity/domain, overflow or a nonfinite result raises a bounded script error. Operators +, -, *, /, %, ^ provide normal Lua arithmetic. Statistical helpers combine explicitly supplied values; they do not read history or implement running/moving statistics.

Example seeded variation:

```lua
local value = 0
if clock.valid then
    value = util.random(10, 100, clock.unix)
end
return {value=value}
```

The same arguments always return the same result, across functions and invocations. Different variations can use deliberately different seeds. No math.randomseed or os.time is needed or exposed.

For a midnight window, util.inTimeWindow(clock.hour,clock.minute,22,0,6,0) covers 22:00 through 05:59 when clock.valid is true.

### Developer extensions

The immutable BUILTINS registry in src/scripting/prakiva_lua_engine.cpp is the single catalogue exposed to Lua and discovery. A ScriptBuiltin entry can supply an invoke(lua_State*) callback written in C++; register it under util with its signature/description. It is then automatically discoverable by the app and callable through the read-only collection. Reject invalid arguments, keep memory/loops bounded, and consume explicit scalar inputs (or read-only snapshot proxies passed as arguments). Never introduce live acquisition, network, actuator/configuration writes, mutable shared state, additional Lua environments or blocking waits. Unimplemented entries fail rather than silently falling back to another operation. Existing callbacks must retain documented behavior across updates.

## Budgets and lifecycle

Production Lua 5.5.1 is SHA-256-pinned by scripts/prepare_lua.py; core and auxiliary sources compile without standard-library loading. A persistent VM is limited to 128 KiB (PSRAM preferred), 10,000 instructions/10 ms per function, and 30,000 instructions/30 ms per image, with cooperative hooks every 128 instructions. Parser/native recursion is bounded by LUAI_MAXCCALLS=40 and Lua call depth by 24 frames. GC runs after each invocation. Bounded C++ helpers still count toward the wall-clock budget.

Manage scripts in Settings > Resources > Functions. Accept Changes updates the page, Save stages the per-controller draft, Apply sends it and verifies persisted declarations. Dashboard dialogs are read-only, fetch status on demand, and show a body Refresh button beneath the fetched-snapshot subtitle. Sensor sources and resource_value channel policies are execution roots. Their function/sensor dependencies run from the same frozen image; unused functions stay DORMANT; get_functions never executes a script. Status includes image_id, snapshot_timestamp, reboot_required, memory metrics and per-function state/error/duration/validated values.

Topology changes are explicitly reboot-owned; see user-components.md. Pending topology skips live source/function/policy activation, except safe retirement of old actuator destinations. With unchanged topology, source/function/policy changes apply live without reboot or owner-session loss. Failed Apply retains local drafts. prepare_configuration canonicalizes migrations and validates candidates without persistence or side effects. Legacy function access is migrated conservatively into explicit dependencies; review and narrow them in the editor when needed.

## Device acceptance

Build/flash normal firmware and update/sync the app. Reconnect to refresh discovery. Create an unused constant function and expect DORMANT. Create a user sensor, bind it to the function return, select a widget, Save/Apply, then reboot separately for the new component. Expect the value and OK status after a cycle. Edit only the function and Apply: expect live change. Check dependency chaining, invalid-input fallback, deletion rejection and restored IDs/history after reboot. Run tools/check_functions.py and the sibling app's tools/check-resource-bindings.mjs before deployment; compilation and host checks do not replace device acceptance.

## Channel command consumers

See [actuator-channels.md](actuator-channels.md). A declared float return can supply a channel command (normalized 0-1). Binary positive means ON; analog maps to the driver range. Use an explicit Lua conversion for bool/int sources, and declare all endpoint and other input dependencies. Functions remain read-only and cannot send commands or perform acquisition. A function used only by a channel policy is active; status refresh alone never executes an unused function.

See [stabilization.md](stabilization.md) for the shared control image, dependency-path errors and last-success diagnostics. Historical last_valid_values never replace invalid current function results.

The canonical helper collection is `util`; procedure actions use `ctrl`.
The former `platform` and `procedure` names remain read-only compatibility aliases
for saved scripts. New scripts and discovery use the canonical names; script source
is never automatically rewritten. Functions cannot access `ctrl` actions.
