# Copyable Lua examples

Create each definition in **Resources**, using the declarations below. The files are
script bodies, not complete controller configuration JSON. IDs are case-sensitive;
replace aquarium IDs with your own advertised component/capability/channel IDs.

| File | Kind / declared returns | Inputs and permissions |
| --- | --- | --- |
| constant.lua | Function: `value: float` | None |
| remote_environment.lua | Function: `temperature: float`, `humidity: float` | None; valid clock varies the deterministic seed |
| water_volume.lua | Function: `height: float`, `litres: float` | Sensor `water_distance_sensor_driver`; assumes **centimetres** |
| endpoint_command.lua | Function: `command: float` | Endpoint `led_input`, with cached `value: float` |
| boolean_command.lua | Function: `command: float` | Endpoint `enable_input`, with cached `value: bool` |
| working_window.lua | Function: `active: bool` | None; checks image clock |
| combine_sensors.lua | Function: `mean: float`, `spread: float` | Sensors `ambient_temperature_sensor_driver`, `water_temperature_sensor_driver` |
| blink.lua | Procedure: no returns | Own `heater.output`, safe/completion 0, max run 5000 ms |
| wait_for_request.lua | Procedure: no returns | Own `heater.output`, safe/completion 0, max run 10000 ms; read endpoint `led_input` |
| notify.lua | Procedure: no returns | OUT action `notify`, required argument `value: bool`; not an actuator destination |

Use a **bench LED** for heater.output examples; do not blink a connected heater load.
Procedure safe/completion values are normalized floats. Normal policies resume after
ownership release. The standard Lua `error()` function is not exposed: direct reads
of unusable input values fail function evaluation; procedures use `ctrl.fail`.

`util.random` is deterministic, not a cryptographic source. Statistics combine the
explicit inputs, not stored sensor history. No script here initiates acquisition.
`ctrl.invoke` is an explicit procedure action; successful submission means queue
admission, not guaranteed delivery. No example should be assumed suitable for your
real process without reviewing the units, ranges and failure policy.
