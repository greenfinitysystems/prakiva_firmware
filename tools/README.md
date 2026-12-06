## Signing

```
python3 prakiva_sign_release.py firmware.bin \
  --key ~/prakiva-signing/prakiva_ota_private.pem
```


## Host checks (no controller changes)

From the firmware repository in Windows PowerShell, after the PlatformIO build prepares Lua:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/check_functions.py
```

This exercises the production Lua engine, migrations, declaration integrity, history remapping, snapshot-cache allocations/lifetimes, and the remote actuator driver with simulated transport/time. Hardware/API integration tools are separate and may change controller configuration.

The sibling app uses `npm.cmd run build`, `npm.cmd run lint`, `npm.cmd run check:unused` and `node tools/check-resource-bindings.mjs`.
