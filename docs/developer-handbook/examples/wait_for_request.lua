-- Own heater.output; safe/completion 0; max_run_ms 10000.
-- Endpoint dependency: led_input. value is float.
while not status.endpoints.led_input.valid do
  ctrl.wait(250)
end
if resources.led_input.value > 0 then
  ctrl.set("heater", "output", 1.0)
  ctrl.wait(500)
end
ctrl.set("heater", "output", 0.0)
