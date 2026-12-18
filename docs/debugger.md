# Controller debugger contract v1

The debugger is an authenticated, volatile owner-loop service. It uses a separate
PSRAM Lua runtime, frozen baseline, working image, overrides and shadow event/policy
state. It never persists configuration, publishes debug sensor readings into the
production image, dispatches test commands or starts procedures.

## Admission and lifecycle

`enter_debug` requires a completed production image, active topology (no pending reboot),
normal OTA phase, idle procedures and all OUT queues/workers idle. ResourceManager checks
quiescence while holding its outgoing reservation gate. If busy, admission fails and
normal operation continues. Entry copies the last completed image and prepares isolated
functions/events from controller configuration. Existing physical outputs HOLD; this is
explicit on the app entry screen. No hidden safe-state commands are sent on entry.

The main loop suppresses actuator updates, procedure servicing, automatic acquisition,
history recording and scheduler/calendar stepping. App HTTP/discovery, indicator, network
monitor, buffered history flushing and OTA health continue. Purple indicates debugging;
latched faults keep priority. Apply, calibration/timing/time/Wi-Fi mutations, ordinary
actuation, procedure start and OTA begin are rejected with DEBUG_ACTIVE.

IN admission and receive return HTTP 423 / DEBUG_ACTIVE without touching caches, pacing,
request counters or accepted-call event identity. OUT submission and automatic acquisition
are blocked. No in-flight OUT request is present at successful entry.

`debug_acquire` transitions to ACQUIRING and queues only due periodic OUT endpoints using
existing flood control. The owner loop remains responsive while workers complete. It then
reads local drivers once, runs the normal dependency-ordered acquisition pipeline in the
isolated runtime, and freezes the completed image. Failed OUT exchanges remain explicit
invalid/unavailable inputs. This does not invoke manual/action-only endpoints, nor bypass
request arguments/cooldowns. Native drivers retain their own conversion/cache constraints.

`exit_debug` cancels queued debug acquisition work, drains running work asynchronously,
discards all debug state and forces a fresh normal acquisition before normal scheduling.
It resets scheduler minute observation to avoid legacy calendar replay. Valid heartbeats
renew a 300000 ms lease; ordinary status reads do not. Expiry requests the same draining
exit. Do not free state or resume scheduling before the worker barrier is quiescent.

## API

All operations use the normal POST /api/v1 envelope and owner session_token. Discovery
advertises each operation and debug_contract_version:1. No debug secret is persisted.

| Operation | Additional fields |
| --- | --- |
| enter_debug | none |
| get_debug | none; does not renew lease |
| debug_heartbeat | none |
| debug_acquire | revision |
| debug_override | revision, collection, id, field, value |
| debug_reset | revision; clears all overrides |
| debug_evaluate | revision, kind: function/event/actuator/all, id; actuator also channel_id |
| exit_debug | none; remains EXITING until work drains |

Success data contains contract_version:1, active, state (IDLE/FROZEN/ACQUIRING/EXITING),
physical_dispatch:false and lease_ms. Active responses additionally contain cycle,
revision, remaining_ms, error, baseline, image, overrides and traces. baseline/image
follow the existing Lua process-image namespaces. Every mutation checks the current
uint32 revision and rejects DEBUG_REVISION_CONFLICT rather than applying stale edits.
Acquire and overrides advance revision. Traces correspond to the latest evaluation at
that revision; changing overrides invalidates them. No activity flag is stored in NVS.

Collections/fields: sensors value/valid; actuators value/valid; resources declared typed
endpoint returns (or local aliases value/valid); endpoint_status valid/received; events
flag. Values must match scalar type/range and existing declarations. Up to 128 overrides.
Invalid sensors/actuators have no business value; invalid endpoint status removes usable
cached business fields. Event forcing marks its debug flag valid and remains visible in
the override list. A forced flag does not directly alter the event rearm condition.

## Evaluation

Direct function dependencies recurse in topological order and evaluate once per request.
Sensor readings and endpoint caches are terminal frozen inputs; source functions of
function-backed sensors are not followed across this boundary. Their original sensor
reading is not silently replaced by an exploratory function result. Lua records actual
scalar reads, named outputs, validity/errors and evaluation time in function:<id> traces.

Events evaluate against the debug image and cycle-start rearm/counter state. Flags forced
by users are reapplied after condition evaluation. Policy previews use production curve/
threshold evaluators, command normalization and destination scaling with caller-owned
shadow state. They report settings, selected inputs, outcome/fallback, normalized command,
destination-unit value and destination metadata, always with PREVIEW_ONLY delivery.
Debug event/policy transitions are carried to the next explicit acquisition, not committed
to production. Repeated evaluation does not advance a cycle. Clearing/changing overrides
invalidates pending transitions for the prior input revision.

Procedures are inspectable declarations/connections, not executable debug targets in v1.
There is no procedure wait simulation, native callback simulation, physical dispatch,
virtual clock or line-by-line Lua stepping. Legacy calendar actuator previews explicitly
report unsupported; schedule events provide the supported event-control route. Clock
values represent actual acquisition time. Random built-ins are intentionally not replay-
deterministic. No new acquisition API is exposed to scripts.

## Verification

`tools/validate.py` includes production debugger/Lua/scheduler tests in the control pipeline
and real endpoint-worker pause tests. Coverage includes recursive reads, immutable baseline
and production image, no writes, frozen derived sensors, forced flags, state stepping,
revision guards, explicit acquisition, idle admission, queued cancellation and lease expiry.
The sibling app has parser/authentication tests and optional real-router browser checks.
These do not replace bench acceptance of RGB, real HTTP requests, conversion timing,
network disconnection/lease expiry and uninterrupted normal control after exit.

## Downstream recalculation and explicit OUT calls (2026-12-11)

Discovery debug_capabilities.recalculate/call_endpoint advertise the extensions. Existing
single-object evaluation retains its frozen-sensor boundary. debug_evaluate kind:pipeline
is a separate explicit action: it rebuilds functions and derived sensor readings in the
combined topological order, then evaluates events/policy previews from the updated working
image. Manually overridden sensor readings remain pinned. It never reads hardware, fetches
endpoints, writes production readings or changes the captured baseline. Calibration is
applied once to recalculated raw source values. Observer raw_value metadata in debug sensor
responses is not a new Lua input. Function and sensor traces describe the recomputed chain.

Authenticated debug_fetch takes revision, id and an optional arguments object. It is an
explicit real OUT request, not part of recalculation. Fixed/mapped fields are resolved and
validated before submission; existing raw mapped readings are used unless the user has
overridden that sensor value. Mapping dependencies and controller time are frozen at click
time. The worker receives fixed request settings with live mappings/time expansion disabled,
preserving headers privately and normal global/per-endpoint flood control. No other endpoint
is queued. physical_dispatch:false refers to actuator previews; it does not claim this
explicit OUT request has no external effects. IN requests remain blocked.

calling_endpoint identifies pending work during ACQUIRING. Completion updates separate
fetched inputs and last_call (business inputs/outputs and status, no headers/keys), advances
revision and invalidates old calculations without acquiring hardware or changing baseline.
Manual overrides on the fetched endpoint are replaced; unrelated overrides remain. The user
then recalculates from these new inputs. New acquisition clears fetched-input overlays and
reads the normal caches. Cancellation/lease expiry still drains real work before resuming.

## Explicit input/control phases (2026-12-11)

Discovery debug_capabilities.phased_workflow and workflow_version:1 identify this extension.
Active responses include inputs_ready, input_revision, policies_ready, control_revision
(null before first evaluation), control_traces (always an object), and optional inspection.
Readiness is authoritative: inputs_ready requires input_revision == revision; policies_ready
also requires control_revision == revision. Prepared means evaluation completed; individual
inputs can still be invalid and policies may intentionally calculate safe fallback.

* debug_evaluate kind:inputs rebuilds functions and derived sensors only, without evaluating
  events/policies. It advances revision, marks input_revision current and invalidates pending
  control transitions. The baseline remains immutable; pins are preserved.
* kind:policies requires prepared current inputs or returns DEBUG_INPUTS_STALE. It evaluates
  events and policies directly against that exact working image, without rerunning Lua
  functions or sensor computation. Control traces are stored separately to avoid duplicating
  them in the response. It updates control_revision/readiness and debug shadow transitions.
* kind:inspect_function tests one declared function/dependency chain against a temporary copy.
  Its separate inspection result never replaces working inputs, readiness or control records.

Input overrides and completed explicit OUT calls invalidate prepared inputs. Event-flag-only
edits preserve prepared functions/sensors while invalidating control results. All previous
control records remain in control_traces with their old revision, so the app can show them
as Outdated rather than silently discard them. Fresh acquisition produces prepared input
values and leaves prior control results outdated. Clearing pins restores captured inputs;
if fetched endpoint overlays remain, recomputation is required.

Legacy single-object/all/pipeline operations remain available for an older app. The new UI
uses the explicit modes above. No configuration schema or production scheduling changes are
introduced by this workflow metadata. Tests verify policy evaluation leaves the prepared
function image byte-for-byte unchanged, stale-input rejection and retained old results.

## Guided app inspector (2026-12-17)

The app now projects the existing traces and frozen image into an object inspector:
recorded reads versus declared connections, decision explanations, outputs, source/back
navigation and captured/working comparisons. No additional firmware API, trace buffer,
controller task or production evaluation is introduced for this extension.

Control-source inspection is channel-specific. Actuator command comparisons use previous
previews kept in the app session, not captured physical state. Isolated function tests stay
separate from prepared inputs/control records. Procedures expose declarations only: the
idle-at-entry requirement and prohibition on simulated execution remain unchanged.
Unavailable values on declared paths are diagnostic leads, not proof of arbitrary Lua
causation. Endpoint caches and actuator state remain frozen terminal boundaries.

See sibling app docs/debugger.md for presentation, privacy, test coverage and limitations.
