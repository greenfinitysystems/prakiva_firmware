# Developer procedures

An actuator trigger requests a procedure invocation. Lua and native C++ implementations
share admission, invocation IDs, completed snapshots, declared channel ownership, busy
handling, deadlines, cancellation and safe/completion cleanup. The actuator adapter has
no private execution state machine. Readback is 1 while running/cleaning up, 0 after
release. Busy start requests are rejected, not queued.

## Why a native backend

Use Lua for user-defined orchestration and native procedures for developer-defined
operations without an interpreter allocation. Short bounded C++ calculations can still
be exposed through the existing Lua built-in collection. An ordinary C++ call from Lua
is synchronous: Lua's instruction hook cannot interrupt blocking C++. Making it yield
safely would require a continuation/state protocol anyway. Do not introduce a second
operation engine or an unrestricted C++ function-name bridge.

Native callbacks are cooperative, trusted firmware code. The runtime detects a callback
exceeding 2 ms **after it returns**; it cannot preempt a hung C++ callback. Never use
`delay()`, blocking I/O, long loops, spin waits or direct driver writes in callbacks.
Hardware watchdogs remain enabled. This backend is not a C++ sandbox.

## Register the implementation

Keep native implementations under `products/<name>/procedures/`. Each implementation
exposes a named registration helper. Call these helpers from the product's single
`registerProductProcedures()` in `registration.cpp`; driver registration is generated
separately. Products without native procedures keep an empty function returning true.
See `products/START_HERE.md` for the complete pattern.

The aquarium example calls `registerTimedOperation()` from its registration file.
That helper lives in `procedures/operation_test.cpp` and registers `timed_operation`:
wait ten seconds, then finish. Registration entries have static lifetime. Keep runtime
entry IDs stable when reorganizing their C++ files/functions.

For example, blink the heater twice:

```cpp
#include "scripting/prakiva_native_procedure.h"
namespace prakiva {
struct BlinkState { unsigned edge; }; // Zero-initialized by the runtime on each run.

NativeProcedureStep blinkHeater(NativeProcedureContext &ctx, BlinkState &state) {
    if (state.edge == 4) return NativeProcedureStep::complete();
    if (!ctx.set("heater", "output", state.edge % 2 == 0 ? 1.0 : 0.0))
        return NativeProcedureStep::fail("Heater command not accepted");
    ++state.edge;
    return NativeProcedureStep::wait(500);
}

// Call this helper from registerProductProcedures() in registration.cpp.
bool registerBlinkHeater() {
    static const auto blink = nativeProcedure<BlinkState, blinkHeater>("blink_heater");
    return registerNativeProcedure(blink);
}
} // namespace prakiva
```

State must be trivially default-constructible/copyable/destructible, at most 1 KiB,
with ordinary alignment. Use plain fields without constructors, member initializers,
owning heap pointers or retained JSON views. Duplicate registration IDs are rejected;
an unregistered entry point fails preparation/boot explicitly.

## Declare the product object

Alongside `components`, `resources` and `capabilities`, add:

```json
"procedures": {
  "heater_blink": {
    "implementation": "native",
    "entry_point": "blink_heater",
    "max_run_ms": 5000,
    "channels": [
      {"capability_id":"heater","channel_id":"output","safe_value":0,"completion_value":0}
    ],
    "dependencies": [],
    "sensor_dependencies": [],
    "resource_dependencies": [],
    "actuator_dependencies": [],
    "endpoint_actions": []
  }
}
```

The procedure ID identifies the dashboard/resource object; `entry_point` selects
registered code. Product declarations are read-only in the app and cannot be overridden
by user definitions. They are published through canonical discovery, not copied into
configuration/backups. Keep built-in dependencies available in the product's startup
configuration; referencing a missing user function/endpoint rejects preparation.

For a fixed actuator, bind a `ProcedureActuatorDriver` component with
`component_type: "actuator"` and `procedure_id: "heater_blink"` to a trigger channel.
Users can also add a trigger actuator in Controls and select the built-in procedure.
Private driver `inputs`/`actuators` orchestration is retired. The previous test actuator's
permanent IDs remain stable to preserve saved references; its display name is Operation Test.

## Callback context and cancellation

- `ctx.set(capability, channel, value)`: finite normalized command, restricted to
  declared state channels and routed through the shared ownership-aware dispatcher.
- `ctx.read(collection, id)`: borrowed read-only snapshot for `sensors`, `functions`,
  `resources`, `actuators` or `status.endpoints`, authorized by declared dependencies.
  Never retain the view between callbacks; reads never initiate acquisition.
- `ctx.clock()`: the completed image's clock object, including `valid` and `unix`.
- `ctx.invoke(endpoint, argumentsJson)`: declared OUT action; null means queue admission,
  otherwise an error code. Acceptance is not delivery and is not automatically retried.
  Bound actuator destinations must be commanded through their channel instead.
- Return `complete()`, `wait(milliseconds)` or `fail(reason)`. A failure string must
  remain valid until the callback returns; use a literal or suitable stable storage.

For additional asynchronous cancellation, register
`nativeProcedure<State, step, stop>("entry")`. `stop` has the same signature and sees
`ctx.stopping() == true`; it runs on cancellation, timeout or failure, may yield a wait,
and returns Complete when native work has stopped. Without it, native stepping stops
immediately. Common channel cleanup then applies safe values for cancellation/failure,
or optional completion values on success. Ownership remains held until cleanup is
accepted; normal policies resume after release. No unsafe forced release occurs.

## Performance and checks

No new FreeRTOS tasks/stacks are created. Native state and images use PSRAM. Native-only
slots allocate neither a Lua VM nor Lua handle storage. Snapshot copying and dispatch
costs are shared by both backends, so native code removes interpreter overhead, not all
processing costs. The shared service budget is 6 ms and the total running limit is four.

`get_procedures` reports implementation, built-in status, native state bytes and last/max
callback microseconds. `heap_bytes` measures Lua VM usage only (0 for native), not the
total slot/image allocation. Measure actual hardware CPU/heap use; no percentage speedup
is assumed. Waits progress independently of the sensor/controller cycle.

Run `python tools/validate.py --with-app` using the PlatformIO Python interpreter.
Tests cover mixed ownership, refreshed snapshots, safe cancellation retries, overruns,
registration failures, protected declarations, OUT admission and the migrated operation.
Bench-test output timing, concurrent starts, cancellation and unreachable destinations.
Update app and firmware together.
