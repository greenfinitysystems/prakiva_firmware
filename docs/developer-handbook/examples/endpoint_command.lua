-- Endpoint dependency: led_input
-- Return: command float. led_input.value is float.
if not status.endpoints.led_input.valid then
  return { command = 0.0 }
end
return {
  command = math.clamp(resources.led_input.value, 0, 1)
}
