-- Return: active bool. No dependencies.
local active = false
if clock.valid then
  active = util.inTimeWindow(
    clock.hour, clock.minute, 22, 0, 6, 0)
end
return { active = active }
