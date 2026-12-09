# Actuator channel commands

`channel_command_version: 1` identifies the normalized command contract. Keep app types,
selectors, firmware admission/dispatch, migration, backup preparation and shared tests in sync.

An actuator has a display name and one or more channels. Each channel has its own policy
and destination. The capability's `valueType` (`analog` or `binary`) defines behavior;
there is no separate command-interpretation setting. Trigger operations retain their
existing integer start/stop protocol and calendar policies.

## Command domain and destination boundary

Every non-trigger policy produces a finite float command. Clamp to `[0,1]`:
analog 0 means zero proportion and 1 means full proportion; binary 0 is OFF and **any
positive** value is ON. Negative values become zero, values above one become one.
Do not coerce boolean, integer or string **source declarations** to float automatically.
Resource-value policies require declared float fields; a user Lua function can perform
an intentional conversion. A Lua numeric literal is accepted for a declared float return.

The common dispatcher maps the normalized command exactly once to the physical driver
range: `minimum + command * (maximum - minimum)`. Native lighting remains 0-100 percent
at its driver; user OUT destinations retain their declared units/ranges. Driver readback
and script `actuators.<id>.value` remain in destination units, not normalized commands.
User actuator `min`, `max` and startup/failure `safe_value` are destination-unit settings.
The resource-value policy's `safe_value` is separately a normalized command.

Authenticated `set_capability` also accepts normalized `float32`/`float64` for binary and
analog channels. Its applied value is normalized/clipped; its current readback is in driver
units. Drivers retain their own transport/range checks. Normalized commands do not bypass
OUT argument admission, endpoint flood control, OTA interlocks or destination retirement.

## Resource-value policy

```json
{
  "channel_command_version": 1,
  "app_configuration": {
    "controls": {
      "heater": {
        "channelPolicies": { "output": "resource_value" },
        "inlineConfigurations": {
          "output": {
            "source": { "resource_id": "function:heater_command", "return_field": "command" },
            "safe_value": 0
          }
        }
      }
    }
  }
}
```

A source is exactly `{resource_id,return_field}` and selects an endpoint with business
data (either IN or OUT) or `function:<id>`. The field must be declared `float`. The
scheduler consumes cached values without acquisition. Missing, invalid, stale, non-finite
or failed function output uses the finite configured safe command in `[0,1]`.
A finite out-of-range source is clipped rather than replaced with the safe command.
Direct endpoint control is allowed; the editor advises using a function to evaluate
business data and flags together. This advisory requires no confirmation.

Functions used by these policies become execution roots even without sensor consumers;
their declared dependencies join the existing snapshot ordering. Unused functions stay
dormant. Deleting/retyping a referenced field, endpoint or function is rejected against the
proposed declarations. The dashboard graph shows source-to-actuator policy edges.

## Published sources and destinations

Sensor discovery adds `source_editable` and `fixed_source`. Built-in sensor sources are
fixed, with native `default_source`. Existing applied overrides are retained as locked
legacy sources so an upgrade does not silently change readings; Controls can restore the
native default. Unapplied overrides of fixed sources are not sent. Firmware rejects a
candidate fixed-source rebind independently of the UI.

Actuator channel discovery adds:

```json
{"destination":{"editable":false,"kind":"local","component_id":"heater_driver","resource_id":"heater_gpio"}}
```

User actuator channels publish `editable:true`, `kind:"endpoint"`, their component ID
and `allowed_kinds:["endpoint"]`. Their binding remains
`remote_actuators[component_id]={resource_id}` because that component is explicitly mapped
to this capability/channel. Built-in destinations are read-only Local / Built-in.
Procedures are displayed as a future, disabled destination until a procedure runner exists.
Binding/topology changes retain the separate reboot and old-destination safe-retirement rules.

## Legacy migration and validation

The old `slave` policy is retired. After endpoint-v2 migration moves credentials to IN
routes, channel migration creates an editable `migration_command_<FNV1a(capability.channel)>`
Lua function and changes the policy to `resource_value`. The adapter preserves former
physical-unit conversion, bool handling and old out-of-range safe fallback. It declares
its endpoint dependency and a float `command` return. New policies use clipping semantics.
Collision suffixes preserve existing user functions; migration is idempotent and shares
fixtures with the app. Each migrated channel requires one available function slot unless
its generated adapter already exists. A full 16-function library returns an explicit
migration error; free a slot before upgrading a configuration that still has old follow
policies. Automatic migration never overwrites user code.

Run firmware `tools/check_functions.py`, `tools/check_endpoints.py`, PlatformIO build,
and app `node tools/check-resource-bindings.mjs`, `npm.cmd run check:dashboard`, build and
lint. Tests cover the actual Lua adapter/dispatcher, clipping and binary boundaries,
source-type admission, fixed-source validation, reference/deletion guards and repeated Apply.
Hardware acceptance still needs checking real loads, stale-data safe fallback, reboot-owned
destination changes and retained native/source readings.

The [stabilization contract](stabilization.md) adds prepared policy activation, explicit threshold failure handling, remote delivery recovery/reassertion and deferred safe commands when a policy is removed while a command is outstanding.
