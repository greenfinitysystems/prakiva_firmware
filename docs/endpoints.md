# Endpoint contract v2

Direction describes the initiator, not which side of an automation consumes data.
OUT calls an external service; IN accepts an external call on this controller.
Both can expose cached business data. Neither directly modifies a sensor or actuator.
`get_capabilities.endpoint_contract_version` is `2`.

## Declarations

Each entry in `configuration.user_resources` must carry `contract_version:2`.
IDs and field names remain ASCII identifiers, at most 64 characters. Existing capacity
is eight user endpoints. Protocols are `http-get`, `http-post`, `ble-json` and optional `mqtt-json`. See [BLE transport](ble-endpoints.md)
for saved connections, the GATT message contract and BLE-specific limits.

```json
{
  "user_resources": {
    "weather": {
      "contract_version": 2,
      "direction": "out",
      "protocol": "http-get",
      "endpoint_uri": "http://192.168.10.2:9000/read",
      "arguments": {},
      "returns": {"temperature":"float","humid":"float"},
      "poll_interval_seconds": 10,
      "flood_control_seconds": 10,
      "stale_after_seconds": 60
    },
    "pump": {
      "contract_version": 2,
      "direction": "out",
      "protocol": "http-post",
      "endpoint_uri": "http://192.168.10.3:9000/write",
      "arguments": {"speed":"float","mode":"string"},
      "command_field": "speed",
      "request": {"include_controller_time":false,"additional_json":{"mode":"auto"}},
      "returns": {"actual_speed":"float"}
    },
    "request": {
      "contract_version": 2,
      "direction": "in",
      "protocol": "http-post",
      "path": "/pump_request",
      "secret_key": "replace-with-a-generated-key",
      "returns": {"requested_speed":"float","enabled":"bool"},
      "response": {"message":"received"},
      "stale_after_seconds": 30
    }
  }
}
```

`returns` is the common **cached business fields** schema. OUT extracts them from the
external response; IN extracts them from the caller's submitted object/query. It may
be absent or empty for interaction-only endpoints. HTTP acknowledgements are not
business fields. Types are finite `float`, signed 64-bit `int`, `bool`, and UTF-8
`string` (maximum 128 bytes); there are at most 16 fields. Sensors and numeric policies
accept numeric/bool fields; Lua can also read strings. Zero and false are valid values.

OUT `arguments` declares required invocation fields with the same scalar types.
Every argument must be supplied by the caller, fixed `request.additional_json`, an
enabled `request.sensor_mappings` field, or the controller-time mapping. Runtime
call arguments cannot override a configured fixed/mapped field. Runtime
sensor/time dependencies are validated again just before sending. Automatic acquisition
is allowed only when the endpoint configuration can supply every argument without a caller.
`command_field` optionally selects the numeric/bool argument a bound actuator supplies;
the endpoint must supply all remaining arguments. A boolean command needs a binary
actuator; an integer command must be able to represent the configured safe value.

`request` retains `include_controller_time`, `sensor_mappings`, `additional_json`, and now
allows `headers`. Request settings are at most 2048 serialized bytes. Headers: at most
eight strings/1024 bytes total, values at most 256 bytes, no control characters or
case-insensitive duplicates. Host, Connection, Content-Length, Content-Type and
Transfer-Encoding are transport-owned. Use `request.headers.X-Endpoint-Key` when an
OUT endpoint calls another PRAKIVA controller's IN endpoint. Credentials are never query arguments.

HTTP/BLE IN has a unique root path `/<identifier>` (not `/health` or `/api`) and a nonempty
key, at most 128 bytes. It has no external URL, outgoing arguments, polling or request
mappings. An optional flat `response` object (2048 bytes) is returned with transport
acknowledgement fields `accepted` and `sample_sequence`; those two names are reserved.
Response settings are static data, not script execution or actuator commands.

## Incoming HTTP

```powershell
$headers = @{ 'X-Endpoint-Key' = 'replace-with-a-generated-key' }
Invoke-RestMethod -Method Post -Uri 'http://192.168.10.1:8080/pump_request' `
  -Headers $headers -ContentType 'application/json' `
  -Body '{"requested_speed":60,"enabled":true}'
```

POST uses a JSON object with exactly the declared cached fields. GET uses the declared
query fields; numeric/bool values must be JSON scalar text, and string fields use normal
URL encoding. GET paths still require `X-Endpoint-Key`. The path and key are independent
of owner login sessions. Success is HTTP 200 with the configured response plus
`accepted:true,sample_sequence:<number>`. It acknowledges cache publication, not actuation.

Wrong key: 401. Wrong method: 405. Invalid business fields: 400. Body over 4096 bytes:
413. Unsupported POST content type: 415. Flood limit: 429 plus `Retry-After` seconds.
Removed/changed incoming declaration pending reboot: 410. Policy-only Apply keeps
unchanged IN routes/caches active; comparison excludes registry-only id/type/origin metadata. OTA admission/initialization
unavailable: 503. Unknown path: 404. Incoming POST does not support chunked transfer.
Keys are compared without byte-by-byte early exit and are not placed in error bodies.

Incoming admission occurs at route selection, before body buffering. JSON is streamed
into a 4096-byte bounded buffer. Body reads use a 200 ms idle timeout; this is not a hard
whole-request deadline. The existing synchronous WebServer/header-parser limitations
still apply. Multipart input is unsupported; framework form fields are bounded separately.

## Scheduling, caching and flood control

- A cache read never initiates communication or resets a cooldown. Sensors, functions
  and policies consume coherent cached samples. Procedures can use the same boundary
  when their runner is implemented; no procedure engine is added by this change.
- OUT automatic acquisition is explicit: `poll_interval_seconds:0`/absent disables it;
  1-3600 enables scheduling for endpoints with business fields. Interaction-only endpoints
  require explicit invocations. An accepted explicit invocation occupies the endpoint's
  single pending/in-flight slot. A second invocation receives `RESOURCE_BUSY`; it is
  not silently substituted or retried. Invocations can return/cache data too.
- System Timing uses `out_endpoint_flood_control_seconds` and
  `in_endpoint_flood_control_seconds` (1-3600). OUT sets aggregate spacing between
  outgoing attempts and the per-endpoint floor. Ready workers take turns so one polling
  endpoint cannot starve the others. IN sets aggregate admission spacing and its floor.
  Per-endpoint `flood_control_seconds:0`/absent uses the system floor; a larger value is stricter.
- Polling faster than the cooldown does not send more requests. Even failures consume
  an attempt slot. OTA activation/trial prevents new endpoint exchanges.
  Automatic acquisition queues do not count as pending actuator actions for OTA admission;
  explicit queued/in-flight invocations retain the existing OTA interlock.
- Successful business updates atomically replace the complete cache. Sample sequence
  advances only for business data. Failed OUT responses invalidate availability while
  retaining the last values for diagnostics. Invalid/unauthenticated IN submissions do
  not replace or invalidate the last good sample. Timeouts and cache freshness are independent.
- `stale_after_seconds:0`/absent never expires; 1-86400 expires by monotonic elapsed time,
  even if UTC is not valid. Runtime reports validity, sample UTC timestamp, sequence,
  polling/cooldown settings and exchange status. A declaration can be source-eligible
  while its present cache is unavailable. Interaction-only endpoints are never sources.

Authenticated `invoke_resource` accepts `resource_id` plus optional `arguments:{...}`.
The legacy numeric `value` shorthand supplies the declared `command_field`; do not send
both forms. Acceptance returns `accepted:true,command_sequence:<number>`; it is not
physical completion. Refresh `get_resource` for status. There is no ordinary automatic
retry for an explicit action; configured acquisition polls are independent scheduled work.

## Actuator consumers

Lua can inspect `status.endpoints.<id>.received`, `.valid`, `.busy` and `.state` from
the frozen process image; see [scripting.md](scripting.md#endpoint-status). The existing
endpoint dependency authorizes both status and business-value access. Status-only
dependencies may reference action-only endpoints; these still cannot supply numeric data.

Channel policies use `resource_value`, described in [actuator-channels.md](actuator-channels.md).
They select a declared float field from either endpoint direction or a function, with a
normalized 0-1 safe command. Finite values are clipped; invalid/stale values use the safe
command. Binary positive is ON. Boolean/integer fields require an explicit float-returning
function. Endpoint credentials never belong to policies. `slave` and direct
`set_slave_actuator` are retired; old policies migrate through editable Lua adapters.

Threshold policies can select their existing `sensorId` or an endpoint
`resource_id,return_field`, alongside thresholds/actions. Invalid endpoint samples produce
no new threshold decision, retaining established hysteresis behaviour. This differs from
resource-value policy's explicit safe fallback. Both directions are source-eligible by field type.

All source, function and policy references are checked against proposed declarations.
Changing/deleting a referenced endpoint is rejected unless consumers are changed too.
Declarations remain boot-owned: Apply saves/acknowledges and reports `reboot_required`;
it never reboots automatically. Removed or changed IN routes retire immediately and their
caches become unavailable until a matching route is restored or reboot activates the new
declaration. OUT retirement keeps the existing safe-command behaviour described in user-components.md.

## Migration and verification

Unversioned old IN polling resources become OUT with their returns and acquisition
schedule preserved; old OUT command resources remain OUT and gain their command argument
declaration. All gain `contract_version:2`. Old slave keys move to deterministic
`/incoming_<FNV1a(capability.channel)>` endpoints; policy settings become cache bindings.
Recognized PRAKIVA `set_slave_actuator` senders targeting `/api/v1` with a `value` command
or fixed value migrate to that path and `X-Endpoint-Key`. External clients must update
their URL/header/body. Other legacy sender shapes require explicit review.

Load and `prepare_configuration` migrate in memory; successful Apply persists atomically.
Migration is idempotent. Pre-v2 phone drafts preserve newly generated IN routes on reconnect;
modern intentional deletions stay deletions. Verified Apply also updates migrated local
policy settings so a second Apply does not recreate routes. Backups include endpoint keys
and authentication headers as configuration data, but not owner passwords/session tokens.

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/check_endpoints.py
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/check_functions.py
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e esp32-s3-devkitc-1
# In the sibling app:
npm.cmd run check:endpoints
node tools/check-resource-bindings.mjs
npm.cmd run check:dashboard
npm.cmd run build
npm.cmd run lint
```

Host tests execute the actual ResourceManager with deterministic network/RTOS/clock
substitutes; app and firmware share migration/schema fixtures. Device acceptance must
still cover HTTP routing/authentication, 429/Retry-After, cache freshness, explicit reboot,
outbound pacing with multiple endpoints, sensor/function consumption, and actuator safe fallback.

## Controller-cycle acquisition

Periodic OUT acquisition is now queued only at controller-cycle boundaries; workers
no longer poll on independent timers. A configured interval can slow acquisition,
but cannot make it faster than CC. Busy/flood-control constraints can delay it.
Explicit action calls and IN admission keep their independent pacing. See [events.md](events.md).

## MQTT and current app tools (17 December 2026)

MQTT is independently selectable as `transports.mqtt` in build.json; the supplied full
profiles enable it, while the HTTP-only profile omits it. Broker connections live in
Connectivity; MQTT-JSON IN subscribes into typed caches and OUT publishes arguments.
See the firmware guide `docs/mqtt-endpoints.md` for exact JSON, limits, TLS and bench acceptance.
The app also provides guided creation, Lua completion/highlighting, dependency-aware
debug inspection and a cached read-only Hardware schematic beside Tiles/List/Graph.
These are development additions after the 0.1.0 tag, not a new release declaration.

MQTT IN uses broker/topic authentication rather than a local route/key. MQTT OUT
is publication-only with no business returns or automatic polling; see mqtt-endpoints.md.
