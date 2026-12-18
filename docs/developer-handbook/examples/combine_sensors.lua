-- Sensor dependencies: ambient_temperature_sensor_driver,
-- water_temperature_sensor_driver. Returns: mean/spread float.
local a = sensors.ambient_temperature_sensor_driver.value
local b = sensors.water_temperature_sensor_driver.value
return { mean = stats.mean(a, b), spread = stats.stddev(a, b) }
