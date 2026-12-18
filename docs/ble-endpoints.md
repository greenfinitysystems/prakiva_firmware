# BLE endpoints: first bench version

BLE is an additional endpoint transport, `ble-json`, alongside HTTP GET/POST. IN/OUT
still identifies the initiator. No new automation object, scheduler or Lua namespace
is introduced. Functions/sensors/policies consume the existing typed endpoint caches.
An IN call updates a cache only; it never directly operates hardware.

## App workflow

1. Install the matching firmware and app and reconnect to refresh capabilities.
2. Gear > **Connectivity** > **Add connection**. Give it a permanent connection ID
   and a display name. Scan (the controller scans, not the phone), select the peer,
   **Test device**, then **Accept connection**.
3. Resources > Endpoints > Add. Select OUT and **BLE-JSON**, select the saved connection,
   enter the remote endpoint path and its key, and declare arguments/return fields as
   for HTTP. Request fixed values, sensor mappings, command arguments and controller
   time remain available. HTTP headers/URLs are not used.
4. Save Resources. Apply Configuration from the dashboard, then reboot separately.
   Saved connections and endpoints reconnect after reboot without the phone.

Connections use at most two saved peers. Multiple endpoints share each connection;
BLE operations are serialized rather than creating one physical link per endpoint.
The current stack supports three simultaneous links (including incoming peers/tests).
Testing an already-connected saved peer reuses its client rather than creating a
duplicate link. A test for another device may fail if all link slots are occupied;
it never disconnects a running peer to make room. Reconnect attempts use a 15-second backoff; endpoint calls also reconnect
on demand. Wi-Fi and BLE share the radio, so bench-test coexistence and heap headroom.
The NimBLE stack starts lazily: configured BLE endpoints/connections or an explicit
Connectivity operation activate it. Ordinary HTTP-only boots do not start BLE tasks.

**Replace a device:** Connectivity > saved connection > Inspect / replace device >
Scan > select replacement > Test > Accept. The connection ID and endpoint declarations
stay unchanged. Apply and reboot activate replacement; caches start empty at boot.
Deletion is rejected while proposed endpoint declarations reference the connection.
When reflashing the same physical board, keep the connection ID and test the existing
selected address; a connected server may not advertise and therefore may not appear
in a fresh scan. Update OUT paths/return declarations to match the new IN endpoints.
Save/Apply and reboot the IN board after declaring its BLE routes before testing.

This version requires a public or static-random identity address, not rotating private
addresses. Prakiva IN servers advertise as `Prakiva-<first 8 device-ID characters>`. The complete
name is in the scan response, separate from the service advertisement, so active scans
can display it without exceeding the BLE packet limit. It persists across ordinary
reboots; a factory reset that regenerates identity changes the suffix. App controller
nicknames are local labels and do not rename the radio. Scan names are display text, never device identity. A replacement must
implement this JSON GATT service and the paths/fields your endpoints require.

## Saved contract

`configuration.ble_connections` is a map of stable IDs (same ASCII identifier rules as
endpoints) to `{name,address,address_type}`. Address is a colon-separated BLE identity
address, type 0 public or 1 static random. Display name is at most 64 UTF-8 bytes.
Connections participate in configuration validation, revisions, backup/restore and
the existing explicit-reboot topology contract. They are not dashboard graph nodes.

```json
{
  "ble_connections": {
    "companion": {"name":"Test board","address":"aa:bb:cc:dd:ee:ff","address_type":0}
  },
  "user_resources": {
    "remote_temperature": {
      "contract_version":2,"direction":"out","protocol":"ble-json",
      "ble":{"connection_id":"companion","path":"/temperature","secret_key":"change-me"},
      "returns":{"temperature":"float","humidity":"float","requests":"int"},
      "request":{"include_controller_time":false},
      "poll_interval_seconds":8,"stale_after_seconds":30
    },
    "remote_led": {
      "contract_version":2,"direction":"out","protocol":"ble-json",
      "ble":{"connection_id":"companion","path":"/led","secret_key":"change-me"},
      "arguments":{"value":"float"},"command_field":"value",
      "request":{"include_controller_time":false},
      "returns":{"value":"float","requests":"int"}
    },
    "received_temperature": {
      "contract_version":2,"direction":"in","protocol":"ble-json",
      "path":"/received_temperature","secret_key":"choose-a-private-key",
      "returns":{"temperature":"float"},"stale_after_seconds":30
    }
  }
}
```

The example key is for bench testing only. IN declarations advertise one shared GATT
service; endpoint paths multiplex it. They do not require an outgoing connection record.
An IN response remains the same static optional `response` object as HTTP; it cannot
read hardware or execute a function on demand. To publish a Prakiva sensor to another
Prakiva, map it into the sender's OUT request and declare it in the receiver's IN cache.
Request/response may exchange data, but no distributed clock or scheduler is implied.

## Open GATT contract v1

Vendor-independent BLE GATT, UTF-8 JSON, no ESP-NOW or ESP32-specific business framing:

| Attribute | UUID | Access |
| --- | --- | --- |
| Service | `b7150001-7d61-4a97-8b57-9e4d0ec67b10` | Discovery |
| Request | `b7150002-7d61-4a97-8b57-9e4d0ec67b10` | Encrypted write with response |
| Response | `b7150003-7d61-4a97-8b57-9e4d0ec67b10` | Encrypted read |

One complete JSON value per characteristic transaction; maximum **512 UTF-8 bytes**
including envelope, path and key. ATT long writes/reads handle lower negotiated MTUs;
there is no application-level fragmentation. OUT rejects oversized messages before
writing. IN static response configuration is limited to 320 bytes to leave envelope
space. Return fields retain the existing endpoint scalar schemas. Generic third-party
GATT characteristics/binary codecs/notifications are not implemented by this version.

Write:
```json
{"v":1,"id":42,"path":"/temperature","key":"change-me","data":{}}
```

Poll the response until `id` matches (Prakiva waits up to three seconds after writing):
```json
{"v":1,"id":42,"code":200,"data":{"temperature":24.5,"humidity":50.0,"requests":1}}
```

`code` uses the existing endpoint status vocabulary: 200 accepted, 400 malformed data,
401 wrong key, 404 unknown path, 405 wrong transport, 410 retired, 413 too large,
423 debug paused, 429 flood control, 503 unavailable/OTA. A GATT write acknowledgement
only acknowledges transport receipt: read the correlated business response before
claiming success. One outstanding exchange per link. Retry/recovery of actuator state
commands follows the existing idempotent endpoint semantics; exactly-once remote
physical actions are not promised. Normal endpoint invocation does not retry a lost
business acknowledgement. IN responses are isolated per encrypted connection.

Encryption uses LE Secure Connections Just Works plus an endpoint-specific application
key. Just Works does **not** authenticate the initial pairing against an active MITM;
commission in a trusted environment. Endpoint keys/configuration backups are secrets.
No keys, pairing material or request bodies enter discovery, status or logs.

## Threading, timing and debugger

One lazy `ble_transport` task (core 0, priority 1, 8192-byte internal stack) handles scan,
test and reconnect work. NimBLE creates its own host/controller tasks. Existing endpoint
workers perform OUT exchanges under the shared radio mutex. No blocking radio operation
runs in the main loop. BLE host callbacks only copy bounded frames into PSRAM mailboxes;
the owner loop validates IN messages and publishes caches through ResourceManager.
A saved peer's disconnect callback raises an internal atomic notification. The owner
loop invalidates that peer's OUT caches and delivery acknowledgements, cancels unsent
requests and rejects completions from an older connection generation. State actuators
then use the existing safe-command acknowledgement followed by current-policy reassertion,
even if the desired value did not change. Other peers/HTTP endpoints are unaffected;
standalone actions are not automatically replayed. Debug mode still suppresses actuator
updates. This detects link loss, not arbitrary remote physical output changes.

Existing OUT flood spacing/per-endpoint cooldowns and once-per-CC acquisition apply.
IN uses the existing shared admission limit and accepted-call event counters.

Debug pauses automatic acquisition/dispatch and refuses IN cache updates with 423.
Recompute does not access BLE. The debugger's explicit Real OUT request can perform
one paced BLE exchange; fetched values enter the isolated debug image as for HTTP.
Exit/resume and OTA admission retain their existing rules.

Authenticated API additions: `start_ble_scan`, `test_ble_connection` with
`connection:{name,address,address_type}`, and `get_ble_status`. Scan/test return
`job_id`; status contains `contract_version:1`, `enabled`, `initialized`, saved connection
states and the latest bounded `job:{job_id,kind,done,success,error?,devices?}`. The app
polls only while its view/request remains active. Scans take four seconds, at most
20 devices. Configuration stays on the existing prepare/apply path; these operations
never save/replace peers themselves. Capabilities advertise these operations plus
`ble_capabilities` limits and `ble-json` among supported endpoint protocols.

An action endpoint with polling disabled may show an expired cache after its configured
freshness interval even while the remote LED remains ON. Cached return freshness is not
continuous physical feedback; do not enable periodic command writes just to keep it green.

## Bench acceptance

See [companion instructions](../examples/ble-companion/README.md). Build/host checks
do not establish radio compatibility or electrical behavior. Test acquisition, LED
commands, debugger real calls, reboot reconnect, peer power loss/recovery, stale values,
replacement, shared-endpoint pacing, Wi-Fi API responsiveness, heap minimum/largest
block and a signed OTA trial with BLE active. Then test two complete Prakiva controllers.
I2C and the separate lean Runtime build profile remain deferred.

## Host allocation policy (ESP32-S3-N16R8)

`custom_ble_host_psram = 1` in the base PlatformIO environment enables the
supported PSRAM branch in NimBLE-Arduino 2.3.9's host allocator. Both product
profiles inherit it. `pre:scripts/configure_ble_memory.py` changes compilation
of only `exp_nimble_mem.c` and the platform BLE transport's policy guard.
It does not patch installed SDK files or the dependency cache's source files.

The SDK defines INTERNAL allocation, and the upstream allocator tests that first.
An EXTERNAL flag alone therefore leaves allocations internal. A generated source shim includes a scoped header which
loads the upstream configuration, removes conflicting allocation choices, and
selects EXTERNAL in that allocator translation unit only. Other SDK/NimBLE files
retain their defaults, including controller/NPL allocations and FreeRTOS stacks.
Eligible host allocations use PSRAM with no silent internal-memory fallback;
ordinary C++/Arduino allocations are not globally redirected.

Before starting the radio, Prakiva probes the real linked host allocator and
checks the returned pointer. A failed allocation or unexpected internal pointer
leaves BLE unavailable with a clear serial error. On successful initialization,
normal logging includes:

```text
[I][BLE] Host allocator=PSRAM; controller/NPL and task stacks remain internal
```

Set `custom_ble_host_psram = 0` and rebuild to return to the pinned SDK's internal
host allocator. This is a build choice, not a user endpoint setting. The application
model, BLE protocol, pairing, worker stacks, radio serialization and OTA admission
rules remain unchanged.

`tools/check_ble_memory.py` compiles and executes the actual pinned allocator:
SDK default, ineffective EXTERNAL flag alone, and the scoped PSRAM policy. It tests
malloc/calloc/free, failure without fallback, rollback and middleware isolation.
The complete firmware validation includes this check. After both PSRAM-profile builds,
run `python tools/check_ble_memory.py --images` to inspect the actual linked Xtensa
allocators for SPIRAM capabilities. Runtime gains still need device readings.

For comparison, restore the same BLE peers/endpoints and control configuration,
reboot, connect both boards and authenticate from the app. At comparable uptime,
record internal free/minimum/largest block and PSRAM free. Exercise read feeds,
LED commands, disconnect/reconnect, scan/test, debug entry/exit and OTA. Removing
BLE declarations and rebooting prevents stack startup, so an empty configuration
cannot demonstrate savings for active BLE. Use firmware-only uploads; existing
files and saved configuration need no reset or migration.

## Transport-provider integration

BLE now implements the shared [endpoint transport provider contract](endpoint-transports.md).
Its NimBLE backend and memory-policy shim are under `src/transports/ble/`; source/library
selection comes from `src/transports/catalog.json`. Existing BLE JSON, UUIDs, lazy startup,
PSRAM policy and callback/owner-loop boundaries are unchanged. HTTP-only builds omit its
backend, schema implementation and NimBLE dependency.
