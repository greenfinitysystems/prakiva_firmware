-- OUT action permission: notify
-- notify requires value bool; no channel destination uses it.
local accepted, reason = ctrl.invoke("notify", { value = true })
if not accepted then
  ctrl.fail(reason)
end
