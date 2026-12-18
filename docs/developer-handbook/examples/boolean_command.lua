-- Endpoint dependency: enable_input
-- Return: command float. enable_input.value is bool.
if not status.endpoints.enable_input.valid then
  return { command = 0.0 }
end
return { command = resources.enable_input.value and 1.0 or 0.0 }
