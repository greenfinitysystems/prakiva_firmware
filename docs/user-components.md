# User-defined components

This is the current contract for user topology. Read it together with sensor-resources.md and scripting.md.

## Ownership and limits

Developer components remain immutable hardware/service declarations. The six empty custom_remote_* slots are retired from the active Product Specification; their templates exist only for migration. Users create logical sensors and endpoint-backed actuators through Controls, under its existing Sensors and Actuators tabs.

get_capabilities.user_component_capabilities publishes max_sensors=8, max_actuators=8, activation="reboot", actuator_value_types=["binary","analog"], numeric_min=-1000000000 and numeric_max=1000000000. Legacy template maps support migration of binding drafts that existed only on the phone. The total component registry capacity is 32 (16 built-in plus up to 16 user components); calibration supports the resulting maximum 13 current sensors. Endpoint capacity remains independently bounded at eight. Configuration records remain limited to 48 KiB.

## Exact declaration shape

These are configuration sections, not additional HTTP operations:

```json
{
  "user_sensors": {
    "tank_level": {
      "capability_id": "tank_level", "name": "Tank Level", "unit": "%",
      "min": 0, "max": 100
    }
  },
  "user_actuators": {
    "pump": {
      "capability_id": "pump", "name": "Pump", "unit": "",
      "min": 0, "max": 1, "value_type": "binary", "safe_value": 0
    }
  },
  "sensor_sources": {
    "tank_level": {"resource_id": "function:level", "return_field": "percent"}
  },
  "remote_actuators": {"pump": {"resource_id": "pump_endpoint"}}
}
```

IDs use [A-Za-z_][A-Za-z0-9_]{0,63} (excluding __proto__, constructor and prototype), stay permanent, and cannot replace built-in components/capabilities or conflict with another proposed component. The app uses the same ID for a new component and its capability; migration preserves the older distinct IDs. Names are nonempty and at most 80 UTF-8 bytes; units at most 24 bytes. Sensor min/max are finite ordered display/calibration bounds, not clamps. User sensors expose the single channel "value" and are ordinary ResourceSensorDriver instances.

Actuators expose "output" and use RemoteHttpActuatorDriver. Binary declarations require min=0, max=1, safe_value=0 or 1. Numeric actuator bounds must be ordered and within +/-1e9, with a finite safe_value inside them. Unknown declaration fields are rejected. Binary/analog channel policies use normalized float commands; the dispatcher clips and maps once to the declared destination range. Signed destination ranges remain supported. See actuator-channels.md. Native hardware policies remain driven by their existing capability declarations.

Sensor source bindings retain exactly {resource_id,return_field}; actuator bindings exactly {resource_id}. An actuator needs an exclusive OUT endpoint with a command_field. Functions are read-only and cannot be actuator command destinations. Unbound components may exist but have no acquired value/command destination. Choose a sensor widget or actuator policy in Controls to make the corresponding dashboard tile visible.

## Apply, reboot, and retirement

Endpoint contract v2 is defined in [endpoints.md](endpoints.md). Both directions can supply
cached business fields. Analog/binary built-in and user actuator channels advertise the resource_value
policy, selecting a float endpoint/function field with a normalized safe command. Legacy slave policies
migrate to explicit float-returning functions; see actuator-channels.md.
Changed/deleted incoming routes retire immediately after durable Apply and invalidate their cache;
new routes still wait for explicit reboot. HTTP handlers only publish data, never dispatch drivers.

All reference validation uses the complete proposed declarations, not the active registry or resident workers. Reject missing function/sensor/actuator/endpoint dependencies, invalid selected return fields, endpoint request sensor mappings, and policies referring to removed controls. The app blocks Delete with its users listed; firmware repeats declaration validation before persistence. Removing references and their target in one candidate is valid.

Any change to user_sensors, user_actuators, remote_actuators or user_resources requires explicit reboot. set_configuration still saves and acknowledges without scheduling a reboot and reports data.reboot_required. get_configuration and get_functions also report reboot_required. While topology is pending, existing source/function/policy state is retained as a coherent active image. Applying only functions, sensor sources or policies with unchanged boot topology activates them live.

Exception for removed/rebound actuator destinations: after the durable Apply, their existing drivers reject normal commands and attempt their old configured safe value, retrying at most every five seconds. The old worker remains available to deliver that command until reboot. This includes moving a binding or changing its endpoint declaration. Other active components keep running. Startup and failed commands also trigger safe-value attempts. A successful HTTP command records the last accepted command, not independent physical feedback; delivery and safe physical state cannot be guaranteed for an unreachable destination.

On explicit reboot, topology is composed from the compiled built-ins plus committed user declarations. It is never overlaid by an old static projection cache. Added components then join discovery, acquisition, calibration, history, Lua snapshots and scheduler resolution through the same normal paths. Capabilities and source/binding declarations carry user_defined ownership markers; the app preserves developer components by ownership rather than guessing from a driver class. Firmware does not offer user GPIO assignment or expose arbitrary driver factories.

## Migration and data

load_configuration, prepare_configuration and Apply first migrate old sensor sources, then materialize only configured legacy slots as user declarations. Bindings, component/capability/channel IDs and control document keys are preserved. Empty control objects or disabled bindings do not create slots. Existing binary policies migrate to binary actuator declarations, preserving their 0/1 commands; numeric curve policies retain numeric ranges. The user_components_migration=1 marker prevents deleted slots from being resurrected. script_dependencies_version=1 marks the explicit-input migration. These markers are metadata, not a replacement for full validation.

Phone-only legacy source/actuator binding drafts migrate once using advertised templates and are staged as user declarations. Verified Apply/Restore clears user-component drafts alongside resource/function drafts. Backup preparation canonicalizes old declarations before committing and checking readback.

History CSV topology changes remap columns by permanent component ID. Retained sensor history survives, newly added sensors get empty historical cells, and deleted sensor columns are removed. Calibration for retained IDs survives; deleted sensor records are removed at boot so retired IDs do not exhaust the active calibration capacity. The deletion prompt explicitly describes that loss. CSV changes retain the temporary/backup commit path.

## Verification

Windows commands are in AGENTS.md. tools/check_functions.py exercises the production Lua engine, pure production topology/reference/migration helpers, signed target conversion and CSV remapping. The sibling app's node tools/check-resource-bindings.mjs checks candidate composition, dependencies, readback, pending reboot, draft migration and backup restore. Browser checks cover phone/tablet editors and theme changes. Live device acceptance still needs flashing and checking workers, safe commands, reboot activation and retained history/calibration; host/build checks cannot establish physical behavior.
