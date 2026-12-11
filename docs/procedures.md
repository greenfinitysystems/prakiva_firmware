# Procedures

User Lua procedures live under `configuration.procedures`; developer native procedures
live under product `procedures`. Both use one execution runtime. They do not
return business values and cannot be sensor/function value sources. Saving one does not
run it. Start it from its dashboard details or from a procedure-backed trigger actuator;
the existing calendar trigger policy schedules those actuators. Busy events are skipped,
not queued or replayed. `ProcedureActuatorDriver` is the single trigger adapter for both
implementations; there is no separate virtual-actuator execution model. Built-ins appear
read-only in Resources and can be run from tiles or bound to user trigger actuators.
See [native-procedures.md](native-procedures.md) for developer registration/performance.

## Define an ON pulse

In Settings > Resources > Procedures, add a procedure, select `lighting.white`, set
safe value 0 and completion value 0, then enter:

```lua
ctrl.set("lighting", "white", 1.0)
ctrl.wait(1000)
```

Save locally and Apply Configuration. Open its dashboard tile and Run procedure.
An OFF pulse sets 0 first and uses completion 1. A multichannel sequence declares every
channel it will write before starting. Normal policies resume at the next control image
after release, even if their desired value is unchanged. Use a dedicated output or an
appropriate policy if the pulse completion state must persist.

A complete declaration has this shape:

```json
{
  "source":"ctrl.set('lighting','white',1.0); ctrl.wait(1000)",
  "max_run_ms":5000,
  "channels":[{"capability_id":"lighting","channel_id":"white","safe_value":0,"completion_value":0}],
  "dependencies":[],
  "sensor_dependencies":[],
  "resource_dependencies":[],
  "actuator_dependencies":[],
  "endpoint_actions":[]
}
```

Safe values are required normalized floats in [0,1]. Completion values are optional:
without one, successful completion leaves the script's final state until normal policy
control resumes. Errors, timeout and cancellation request safe values instead.
`max_run_ms` is 1-86,400,000; source is at most 4096 UTF-8 bytes. The controller supports
8 user definitions plus 8 built-in definitions, 4 concurrent invocations across both,
and 16 owned channels per definition. Built-ins never enter user drafts/backups;
user definitions cannot override their IDs.

## Script interface

- `ctrl.set(capability_id, channel_id, number)` commands a declared state channel.
  Commands are clipped to [0,1], then scaled once by the shared dispatcher. Binary uses
  zero OFF and any positive value ON. Strings and booleans are not numeric commands.
- `ctrl.wait(milliseconds)` yields; it never sleeps the scheduler task. Duration
  must be an integer numeric value in 0-86,400,000. Resumption occurs on the first service
  loop at/after the deadline; this is not hardware-precision pulse timing.
- `ctrl.fail("reason")` stops with an error and requests safe cleanup.
- `ctrl.invoke(endpoint_id, arguments)` explicitly queues an allowed OUT action and
  returns `accepted, reason`. Declare `endpoint_actions` first. It supports a plain table
  of at most 16 scalar fields, 128-byte strings and 2048 bytes of encoded arguments.
  Endpoint schema validation, single-pending invocation and flood control still apply.
  No automatic retry is performed. Acceptance is queue admission, not HTTP delivery or
  physical feedback. Cancellation cannot retract an accepted external action.

An endpoint used as an actuator destination cannot also be invoked directly by a
procedure: use `ctrl.set` on its channel so ownership cannot be bypassed.

```lua
local accepted, reason = ctrl.invoke("notify", { value = true })
if not accepted then
    ctrl.fail(reason)
end
```

Read-only snapshot globals match Functions: `sensors`, `functions`, `resources`,
`actuators`, `status`, `time`, and the existing math/stats/util methods. Declare
read dependencies. OUT action permission also permits reading that endpoint's cache/status.
Each resume reads a fresh completed process image; even cached Lua object handles resolve
against that image. Reads never initiate acquisition. Function dependencies are included in
normal image evaluation so their results are available when a procedure starts.

```lua
if not status.endpoints.incoming.valid then
    ctrl.fail("No valid incoming sample")
end
```

Do not return values. There is no filesystem, network client, OS, arbitrary standard
library, direct driver pointer or nested procedure invocation exposed to Lua.

## Ownership and cleanup

All declared state channels are acquired together before execution. Logical ownership
also covers aliases of the same driver. The common dispatcher rejects other ordinary
writes while owned; no RTOS mutex remains held across a wait. Bounded resumes have a
2048-instruction / 2 ms limit, with a fair approximately 6 ms service budget per loop.
VMs, images and runtime slots use PSRAM; unused definition slots allocate no runtime.

Completion/cancellation/error cleanup retains ownership until required commands are
accepted. Unavailable destinations produce `SAFE_PENDING` or `CANCELLING` and retry at
100 ms service spacing, still subject to endpoint flood control. This does not prove a
remote physical safe state. Restore the destination or explicitly reboot if cleanup
cannot complete; reboot does not resume a suspended script. GPIO drivers retain their
safe startup behavior. No invocation is persisted or automatically resumed after reboot.

Apply and OTA admission reject while a procedure owns channels. Cancel safely first;
no configuration swap or OTA flash write interrupts a running operation. Startup
procedure failure participates in startup/OTA health checks. New trigger actuator
topology still needs a separate explicit reboot.

## API and checks

Owner-authenticated operations: `get_procedures`, `start_procedure {procedure_id}` and
`cancel_procedure {procedure_id}`. Start acknowledges an invocation ID. Busy requests
return `PROCEDURE_BUSY`/`CHANNEL_BUSY`; pending topology returns `REBOOT_REQUIRED`.
Status includes ID, state, running/ownership flag, invocation ID, elapsed time, heap and
last error. Status refresh belongs to opened details, not dashboard tile polling.

Run `python tools/validate.py --with-app`. Host checks use the actual Lua engine,
procedure runtime, dispatcher and scheduler to cover ownership, snapshot refresh,
nonblocking waits, budgets, timeout while sleeping, reassertion, cancellation retry,
OUT actions, argument escaping and OTA/reboot admission. Android Java compilation and
mocked browser biometric flows are separate from real biometric hardware testing.
Bench acceptance still needs real outputs, Wi-Fi failures and signed OTA after safe
procedure cancellation.

The canonical helper collection is `util`; procedure actions use `ctrl`.
The former `platform` and `procedure` names remain read-only compatibility aliases
for saved scripts. New scripts and discovery use the canonical names; script source
is never automatically rewritten. Functions cannot access `ctrl` actions.
