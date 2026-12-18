-- Sensor dependency: water_distance_sensor_driver
-- Returns: height float, litres float
local height = 82.36 -
  sensors.water_distance_sensor_driver.value
height = math.clamp(height, 0, 82.36)
return {
  height = height,
  litres = 172.72 * 45.72 * height / 1000.0
}
