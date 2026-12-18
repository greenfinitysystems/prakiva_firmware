# Endpoint transport providers

HTTP, BLE and optional MQTT implement one transport-provider contract. They remain ordinary IN/OUT
endpoints: direction identifies the initiator, while returns identify cached business
values. Sensors, functions, procedures and policies consume the same completed image.
This is firmware infrastructure; existing endpoint JSON, BLE UUIDs, API operations and
the endpoint v2 model is retained. MQTT-JSON adds broker/topic settings; see [MQTT endpoints](mqtt-endpoints.md).

## Boundaries

| Layer | Responsibility |
| --- | --- |
| `src/transports/catalog.json` | Protocol ownership, selected source units, pinned libraries, validation hooks, configuration keys and connectivity API operations |
| `include/transports/prakiva_transport_contract.h` | Pure schema/configuration contract; no networking or live-state acquisition |
| `include/transports/prakiva_endpoint_transport.h` | Static provider lifecycle, worker exchange, owner API operations and capability publication |
| `src/transports/http/` | HTTP declaration validation, outgoing adapter and HTTP payload/request implementation |
| `src/transports/mqtt/` | MQTT broker/topic validation, bounded callback inboxes and ESP-IDF client provider |
| `src/transports/ble/` | BLE declaration/connection validation, provider adapter and existing bounded NimBLE backend |
| `src/product/prakiva_resource_manager.cpp` | Shared queues, one outstanding exchange, fair global/per-endpoint cooldowns, cache publication, validity/freshness, sequences and retirement |
| Scheduler/debug/OTA | Existing snapshot boundaries, frozen debug inputs, explicit debug fetch and admission interlocks |

Providers are static objects, not component instances. No dynamic provider registry,
per-endpoint provider allocation is used. MQTT adds one IDF network task per configured broker. The existing OUT workers
call `exchange`; the existing BLE radio worker/callback queues are unchanged. HTTP
management, discovery and OTA routing remain mandatory core services, not an optional
provider-owned replacement web server.

HTTP and BLE share `buildEndpointPayload` and the internal `EndpointBackendResult`
with a transport-neutral `statusCode`. Adapters translate that low-level result into
`EndpointExchangeResult`. Core endpoint processing
uses `succeeded` and `timedOut`, not HTTP status ranges. `statusCode` is diagnostic;
existing API fields such as `last_http_code` remain unchanged for the current app.
A successful future transport may return status zero. Error-state strings must have
static lifetime; request declarations and string references are borrowed only for the
exchange call. Response bodies must obey the shared bounded JSON/business-field contract.

## Build selection

Continue using the existing product manifest:

```json
"transports": { "ble": true, "mqtt": true }
```

Set both optional flags false for an HTTP-only image. HTTP cannot be excluded. Optional keys are validated
against the transport catalogue; an unknown provider is a build error. A provider's
`mandatory` flag determines whether selection is implicit. Optional omitted flags mean
false. The selected source files/libraries, protocol ceiling and feature macros are
generated from the same catalogue. Unselected source units are filtered before PlatformIO dependency discovery, so cached
libraries are not pulled in by excluded implementations. A shared library can still be
used legitimately by another selected feature, including through transitive dependencies.

Each transport descriptor declares `protocols`, unique connectivity `operations`, its
`configuration_key`, the endpoint-specific `connection_field`, and `http_routes`.
`contract_header`, `endpoint_validator` and optional `configuration_validator` describe
pure validation. `provider` names an externally linked const `EndpointTransportProvider`.
`sources.contract` and `sources.runtime` list their translation units; `libraries` pins
external dependencies. Public contract headers stay in `include/transports/`, source
units in `src/transports/`. Unknown fields, path escapes and duplicate protocol/API/
configuration/provider ownership fail compilation preparation.

Generated contracts retain small disabled-provider descriptors so firmware can reject
stored configurations clearly and return FEATURE_NOT_COMPILED for known unavailable
connectivity operations. Their implementation units and libraries are excluded. Product
protocol advertisements are intersected with the compiled set. Invalid stored references
enter normal Recovery Mode, preserving owner HTTP access and explicit repair/reboot.
Authoring build schema remains v2 and runtime build/recovery metadata remains v1.

## Lifecycle and safety

1. Startup validates provider identities and required hooks before starting any provider.
   A mismatched registry or failed begin enters normal recovery before automation runs.
2. `begin` runs once in the owner loop. BLE still starts the radio lazily, according to
   saved connections/endpoints or an explicit connectivity operation.
3. `service` runs only in the owner loop outside Recovery Mode. Callbacks must enqueue
   bounded messages; they must never directly alter endpoint caches or run automation.
4. `exchange` runs on the existing OUT endpoint worker after shared flood-control,
   debug and OTA admission. Work must be bounded. Providers do not create acquisition
   cycles or bypass snapshot mappings.
5. Disconnects call `invalidateTransportConnection(providerId, connectionId)` from the
   owner loop. The descriptor's connection field identifies matching endpoints. Queued
   work is cancelled and old-generation completions cannot restore caches/acknowledgements.
6. Connectivity operations route through the common owner-session guard. Capability
   callbacks add provider-specific details; operations are advertised only when compiled.
7. Transport connection declarations participate in boot-topology comparison through
   `configuration_key`. Structural changes still need explicit reboot. There is no
   hot reload or generic provider teardown in this version.

HTTP/BLE incoming messages continue to use the shared route/key/JSON envelope and
ResourceManager admission. Both debug freeze and OTA refusal remain authoritative.
Providers must honor this common endpoint contract; a new protocol with different
incoming semantics may need an adapter rather than exposing its raw callback payload.

## Adding another transport later

1. Implement pure endpoint/connection validation and a provider under `src/transports/`.
   Use the existing HTTP and BLE providers as working references. Keep protocol-specific
   settings under its declared connection field; do not add switches in ResourceManager.
2. Add its catalogue entry, unique protocols, namespaced connectivity operations, sources
   and pinned libraries. Never reuse or shadow a core API operation. Select it in the
   product's `build.json`; define product protocol options within that compiled ceiling.
3. Implement bounded exchange, reconnect/backoff, incoming message admission and loss
   invalidation appropriate to the protocol. Keep transport state out of Lua/functions.
4. Add matching app protocol/configuration screens, types, backup validation, capability
   parsing and discovery UI. The app does not generate arbitrary transport forms from
   the C++ catalogue. A new build flag also needs corresponding app build-metadata support.
5. Run `tools/validate.py --with-app`, all affected builds, symbol/library exclusion checks
   and real-device coexistence/reconnect/debug/OTA checks.

A synthetic additional transport test proves registration, custom settings/validators,
non-HTTP success, lifecycle, connectivity APIs and capability routing without modifying
core dispatch. It is generated only under ignored `.pio/`; no fake protocol is shipped.

Transport providers and sensor/actuator drivers are separate extension points:
`drivers.platform` / `drivers.product` select IComponent factories; `transports` selects
shared connectivity providers. Both use selective sources/dependencies, but a transport
must not masquerade as an actuator/sensor merely to obtain a connection.

MQTT IN is admitted by endpoint ID through receiveTransport after broker/topic authentication,
not a fabricated HTTP route/key. Both paths share receiveEntry/admitEntry cache, flood,
debug and OTA checks. OUT MQTT publication has no synchronous business returns.
