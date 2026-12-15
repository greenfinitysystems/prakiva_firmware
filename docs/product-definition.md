Product developers: start with [products/START_HERE.md](../products/START_HERE.md).

# Shared product contract v3

The developer product, firmware runtime and authenticated app discovery now share the
same channel/component structure. Contract v3 is a deliberate breaking change: update
firmware and app together. There is no old public projection or legacy-slot catalogue.

## Definition

The selected `products/<name>/product.json` owns identity, resources, service wiring,
driver instances, reusable channel profiles, capabilities and platform limits.
`channel_profiles` are build-time defaults, expanded by `scripts/product_spec.py`.
Channel fields use the same `valueType`, `supportedPolicies`, `command` and `binding`
names in the source, firmware and app. Explicit channel fields override profiles.

Each channel binds once:

```json
{"id":"output","profile":"binary_output","binding":{"component_id":"heater_driver"}}
```

Its driver instance separately binds to a named physical resource:

```json
{"id":"heater_driver","driver":"BinaryActuatorDriver","component_type":"physical_actuator","resources":{"output":"heater_gpio"}}
```

This preserves shared hardware, private driver instances and grouped public equipment.
Resource ownership is exclusive unless an input/bus explicitly declares
`sharing: "shared"`. Driver support is still required for any shared bus. GPIOs remain
product-owned. `services.rtc` generates the pins actually used by the time service.

There are no separate channel mappings or destination copies. State channels accept
normalized 0-1 commands; `valueType` supplies binary/analog interpretation. Trigger
channels request an operation. Procedure-backed triggers use a `ProcedureActuatorDriver`
component with its `procedure_id`; native developer operations remain supported.

## Runtime and app

`ProductDefinition` owns one immutable `JsonDocument` in PSRAM. Startup moves the
validated composed document into it. Registry, initializer, resolver, history,
scheduler and discovery read that document directly, without serialized intermediate
product strings or reparsing. Resolver metadata borrows strings from this owner; never
mutate it after initialization. User topology still activates only on an explicit reboot.

Authenticated `get_capabilities` publishes `product_contract_version: 3`, `components`,
`resources`, `services`, `specification` and capabilities with their bindings, alongside
platform/operation metadata. The app requires v3. `product-definition.ts` provides pure
selectors over the canonical data; derived selector lists are not a second wire format
or persisted projection. Built-in sensor sources are fixed local resources. User state
actuators bind OUT destinations; user trigger actuators select procedures.

`aquarium_controller.legacy.json`, the frozen v1 product fixture, `mappings`, duplicated
`destination` metadata, legacy slot templates and the old dual product projection owner
are retired. Old cached capability snapshots are rejected; reconnect after updating.
Saved controller configuration and its revision/Apply contract are separate concerns.
No automatic reset, reboot or flash is performed.

## Checks

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/validate.py --with-app
```

This checks authoring normalization, malformed declarations, the actual canonical
publisher/resolver (including borrowed-string lifetime), acquisition/control, Lua,
procedures, endpoints, storage and the app contract. Generated canonical JSON under
`.pio/product-spec.expanded.json` and generated C++ headers must not be hand edited.
The app contract checks need Python 3 (`PRAKIVA_PYTHON` can choose its executable).
See `procedures.md` and `memory.md` for runtime limits and device acceptance.

Product `procedures` contains up to eight immutable native procedure declarations. Components referencing them use `ProcedureActuatorDriver`, `component_type: "actuator"` and `procedure_id`; trigger channels bind those components normally. User Lua definitions remain only in configuration. Both implementations share one runtime and UI; see `native-procedures.md`. Driver-level private `inputs`/`actuators` orchestration is retired.
