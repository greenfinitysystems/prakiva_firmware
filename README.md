# PRAKIVA firmware

Start at [products/START_HERE.md](products/START_HERE.md) to customize hardware, build and sign firmware.

Platform/runtime reference material is under [docs/](docs/); regression and device tooling is under [tools/](tools/README.md).

Browse the [platform driver library](src/components/drivers/README.md), then select shipped
or custom drivers in each product's `build.json`. [Build selection and recovery](products/BUILD_AND_RECOVERY.md)
explains the source namespaces, dependencies and custom-to-platform promotion workflow.

## MQTT and current app tools (17 December 2026)

MQTT is independently selectable as `transports.mqtt` in build.json; the supplied full
profiles enable it, while the HTTP-only profile omits it. Broker connections live in
Connectivity; MQTT-JSON IN subscribes into typed caches and OUT publishes arguments.
See `docs/mqtt-endpoints.md` for exact JSON, limits, TLS and bench acceptance.
The app also provides guided creation, Lua completion/highlighting, dependency-aware
debug inspection and a cached read-only Hardware schematic beside Tiles/List/Graph.
These are development additions after the 0.1.0 tag, not a new release declaration.
