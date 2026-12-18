# MQTT endpoints (development update, 17 December 2026)

MQTT is an optional transport provider, selected with `"mqtt": true` in the product
`build.json`. HTTP remains mandatory; BLE and MQTT can be selected independently.
The supplied full bare/aquarium builds enable both; `build-http.json` enables neither.
No MQTT client/task is created when no broker connections are configured. MQTT uses
ESP-IDF's MQTT client already supplied by the pinned Arduino framework, not another
Arduino library. Unselected provider source and symbols are excluded from the image.

## Model and setup

1. Run a broker on your LAN (for example Mosquitto), or use an existing broker.
2. In Connectivity, add an MQTT broker with a stable connection ID, host and port.
   Username/password are optional. Plain TCP is unencrypted. TLS requires a trusted
   CA PEM; hostname/certificate checks are never disabled. Correct controller time
   is needed for certificate validity checks. No client-certificate authentication
   or automatic Home Assistant discovery is implemented in this version.
3. In Resources / Endpoints select MQTT-JSON, the broker connection and an exact topic.
4. Save Locally, Apply Configuration, then reboot separately for topology changes.
5. Use IN cached business fields as any other endpoint source; OUT publishes arguments.
   Changing broker settings keeps connection IDs and consuming automation unchanged.

Example configuration (addresses and credentials are placeholders):

```json
{
  "mqtt_connections": {
    "local_broker": {"name":"Workshop", "host":"192.168.1.20", "port":1883, "tls":false}
  },
  "user_resources": {
    "environment": {
      "contract_version":2, "direction":"in", "protocol":"mqtt-json",
      "mqtt":{"connection_id":"local_broker", "topic":"workshop/environment", "accept_retained":false},
      "returns":{"temperature":"float", "humidity":"float"}, "stale_after_seconds":60
    },
    "led_command": {
      "contract_version":2, "direction":"out", "protocol":"mqtt-json",
      "mqtt":{"connection_id":"local_broker", "topic":"workshop/led", "retain":false},
      "arguments":{"value":"float"}, "command_field":"value", "returns":{},
      "request":{"additional_json":{}, "sensor_mappings":[], "include_controller_time":false},
      "poll_interval_seconds":0
    }
  }
}
```

Publish `{"temperature":24.5,"humidity":58.0}` to `workshop/environment`. The JSON must
contain exactly the declared business fields, with matching scalar types. An actuator
bound to `led_command` publishes `{"value":1}` for ON and `{"value":0}` for OFF.
A procedure may instead invoke it with `ctrl.invoke("led_command", {value=1.0})`
when the endpoint is declared in its action permissions. Functions only read caches.
MQTT endpoints do not have HTTP paths or endpoint secret keys; broker authentication
and topic ACLs govern access.

## Deliberate limits and semantics

- MQTT 3.1.1, QoS 0 only, at most two brokers, JSON payloads up to 1024 UTF-8 bytes.
- Topics are exact, 1-128 bytes, with no wildcard subscriptions. One IN endpoint per
  topic/broker; multiple consumers share its cached values.
- IN/OUT describe business-message direction. Both clients connect outward to the
  broker; IN subscribes, OUT publishes. OUT is action-only, not request/reply, so it
  has no business returns or automatic acquisition. Use a separate IN topic for data.
- Publication success means the local MQTT client sent the packet, not broker delivery
  or physical actuation. QoS 0 has no offline outbox or command replay; applications
  should use feedback/status topics and idempotent state commands where needed.
- Retained input is ignored by default. Opt in only for state values, with a suitable
  freshness policy. Its receive timestamp is not proof of when the publisher measured
  it. Include business timestamps/flags when the distinction matters. Retained OUT is
  also opt-in; avoid retaining one-shot actions.
- IN flood control uses existing global/per-endpoint admission. Excess/oversized,
  malformed, frozen-debug and OTA-blocked frames are dropped, never queued for later
  automation. MQTT QoS acknowledgements do not report application admission.
- Broker disconnection invalidates matching endpoint caches/command acknowledgements;
  old connection generations cannot restore validity. Subsequent input is still
  consumed only through the next normal controller snapshot.

## Execution and memory

Each configured broker has one low-priority IDF network task with a 6144-byte stack,
512-byte input buffer, 1280-byte output buffer and bounded library bookkeeping. TLS
adds handshake/session allocations; these costs require measurement on the target.
Static link size is not a runtime heap measurement. No blanket allocator redirect is
used. Broker declarations, partial message assembly, four inbox frames per broker and
owner delivery scratch use PSRAM. Callbacks only copy bounded frames under a
nonblocking lock. The owner loop performs schema validation and shared cache admission;
OUT publication runs on the existing endpoint worker with a 3-second network timeout.
Reconnection is paced at 10 seconds. No MQTT work runs in a function or sensor read.

## Validation and bench acceptance

`tools/check_mqtt.py` compiles the production declaration contract and ResourceManager
admission/cache path, including existing HTTP/BLE regressions. App `check:mqtt` and
`check:mqtt-ui` cover JSON contracts, broker/endpoint editing and draft persistence.
Build the full and HTTP-only profiles and inspect symbols to establish exclusion.
Host and mocked UI checks do not prove radio/TLS behavior. Before deployment verify:

1. Real broker subscription, publication and typed cache values.
2. Broker/Wi-Fi loss, reconnect, stale values and safe output recovery.
3. Retained messages enabled/disabled and input flood behavior.
4. Valid CA/hostname/time and rejected invalid TLS certificates.
5. Debug freeze, explicit OUT action, OTA admission and BLE coexistence.
6. Free internal heap, largest block and task stack margins during TLS/OTA stress.

Controller backups include broker credentials; reports omit username/password/CA.
The debug inspector, hardware schematic and saved topology follow the same endpoint
model. No cloud service is mandatory; a broker is required only for MQTT integrations.
