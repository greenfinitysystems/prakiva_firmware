## Endpoint regression checks

Endpoint contract v2: run `tools/check_endpoints.py` with the PlatformIO Python interpreter.
It compiles the production endpoint runtime with fake clock/network/RTOS services and checks
shared app/firmware migration fixtures. It performs no controller writes. Full contract, HTTP
examples, flood-control semantics and device acceptance steps are in `../docs/endpoints.md`.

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

Channel command v1 and its shared migrations are specified in `../docs/actuator-channels.md`. `check_functions.py` also executes the production dispatcher and legacy Lua adapters; `check_endpoints.py` checks float-only command-source admission. User component safe values are destination units; resource_value policy safe values and set_capability float writes are normalized 0-1.

Full Windows validation: `python tools/validate.py --with-app` using the PlatformIO Python interpreter. It builds firmware and executes Lua, endpoints, the actual acquisition/control pipeline, fault-injected storage and cached timing/failure-policy checks, then the sibling app suite. Use `--skip-build` only after a completed build. No uploads/controller requests occur. CI and peer-checkout setup are documented in `../docs/stabilization.md`.

`check_memory.py` is included in validation. It checks PSRAM object ownership/allocation failure and the real alert, boot-log and calibration services with allocation/write faults. See `../docs/memory.md` for allocation rules and device heap measurements.

Product schema v2: `python tools/check_product_spec.py` checks expansion against the frozen v1 contract, malformed declarations and Windows Unicode JSON output. It is included in full validation. See `../docs/product-definition.md`; do not consume the raw authoring file as a runtime projection.

`check_product_definition.py` exercises the actual PSRAM canonical publisher and resolver lifetime. `check_procedures.py` runs actual Lua/dispatcher ownership, waits, cleanup, OUT actions and admission tests; both are included in full validation. See `../docs/procedures.md`.
Logging checks: `python tools/check_logging.py` performs compile/preprocessor checks
without executing generated binaries. Normal and developer build commands and
message conventions are in `docs/logging.md`.

Sampled event checks: `python tools/check_events.py`; the real pipeline check also
covers event-only function roots, latched Apply state, flip/flop priority and non-replayed triggers.

System/storage diagnostics checks: `python tools/check_system_diagnostics.py` compiles
the real service with SDK substitutes. See `docs/system-diagnostics.md` for slot vs
filesystem capacity, NVS entries, peak/slow loop attribution and hardware CSV monitoring.
