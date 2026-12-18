-- Owned channel: heater.output
-- safe_value: 0; completion_value: 0; max_run_ms: 5000
ctrl.set("heater", "output", 1.0)
ctrl.wait(500)
ctrl.set("heater", "output", 0.0)
ctrl.wait(500)
ctrl.set("heater", "output", 1.0)
ctrl.wait(500)
ctrl.set("heater", "output", 0.0)
