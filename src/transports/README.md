# Endpoint transport library

`catalog.json` owns the HTTP/BLE provider metadata and dependencies. HTTP is mandatory;
BLE is selected with `transports.ble` in a product build.json. Adding an optional provider
does not include it in existing images.

Public provider interfaces are in `include/transports/`. Validation, runtime routing and
lifecycle use generated static tables. Protocol-specific implementations live in `http/`
and `ble/`; shared endpoint caching/pacing/debug/OTA gates remain outside providers.

See [Endpoint transport providers](../../docs/endpoint-transports.md) for the contract,
adding another provider, the app boundary and required validation. No MQTT provider is
included yet. Custom component drivers continue to use their separate driver catalogues.

## MQTT and current app tools (17 December 2026)

MQTT is independently selectable as `transports.mqtt` in build.json; the supplied full
profiles enable it, while the HTTP-only profile omits it. Broker connections live in
Connectivity; MQTT-JSON IN subscribes into typed caches and OUT publishes arguments.
See the firmware guide `docs/mqtt-endpoints.md` for exact JSON, limits, TLS and bench acceptance.
The app also provides guided creation, Lua completion/highlighting, dependency-aware
debug inspection and a cached read-only Hardware schematic beside Tiles/List/Graph.
These are development additions after the 0.1.0 tag, not a new release declaration.
