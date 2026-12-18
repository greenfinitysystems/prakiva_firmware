# Platform driver library

All products can select these implementations; none of these optional drivers enters an
image merely because its files are present. Public interfaces live in
`include/components/drivers/`. `catalog.json` owns the IDs, factories, translation units
and pinned dependencies. Select IDs in `drivers.platform` in a product's `build.json`.

| Driver ID | Purpose | Notes |
| --- | --- | --- |
| `DigitalInputDriver` | GPIO binary measurement | Developer-advertised pins/settings only |
| `AdcInputDriver` | ADC measurement | Developer supplies permitted ADC pins |
| `PhSensorDriver` | Analogue pH module | Filtered ADC millivolts; requires two-buffer calibration; see [guide](../../../products/aquarium/PH_SENSOR.md) |
| `BinaryActuatorDriver` | GPIO on/off output | Initialized to declared safe state |
| `PwmActuatorDriver` | PWM output | Developer-advertised PWM pins/settings |
| `Dht11TemperatureDriver` | DHT11 temperature | Shares one bounded reader/cache with humidity |
| `Dht11HumidityDriver` | DHT11 humidity | One physical DHT11 supported, not multiple probes |
| `Ds18b20SensorDriver` | DS18B20 temperature | Nonblocking conversion; selects OneWire/Dallas libraries |
| `DummySensorDriver` | Simulated measurement | Development/demo only; no physical measurement |
| `DummyActuatorDriver` | Simulated output | Records state; no GPIO output |

`ResourceSensorDriver`, `RemoteHttpActuatorDriver` and `ProcedureActuatorDriver` are
mandatory internal adapters, registered by the platform. They are not optional catalogue
entries. Do not duplicate their IDs.

Driver settings, resource roles and exposed capabilities are defined by `product.json`.
Selecting a factory neither creates components nor makes arbitrary pins available in the
app. The existing component lifecycle, safe states and bounded hardware work still apply.

Custom drivers belong in `products/<name>/drivers/`. A reusable custom implementation can
be promoted here without changing its runtime ID. Follow the descriptor, dependency and
promotion instructions in [BUILD_AND_RECOVERY](../../../products/BUILD_AND_RECOVERY.md).
There is currently capacity for 16 registered factories, including three mandatory ones;
the library itself may contain many more entries than one build selects.

Endpoint protocols use the separate [transport provider library](../../transports/README.md),
not IComponent driver factories.
