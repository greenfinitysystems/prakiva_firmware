# Validation and device tools

Product developers start at [products/START_HERE.md](../products/START_HERE.md).
The release signer now lives at `products/prakiva_sign_release.py`; it is not a test.
The START_HERE guide owns OpenSSL/key-generation/signing instructions.

## Automated checks: keep these

From the firmware checkout on Windows:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/validate.py
# After an already completed firmware build:
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/validate.py --skip-build --with-app
```

These never upload, reboot or contact a controller. They compile/run production C++
against deterministic SDK/RTOS substitutes and validate shared firmware/app contracts.

| Check | What it protects |
| --- | --- |
| `check_build_manifest.py` | Explicit driver sources, dependency/collision/capacity guards, promotion and selective capabilities |
| `check_product_spec.py` | Active product schema plus frozen aquarium-schema regressions |
| `check_product_workspace.py` | Compilable templates and mixed platform/custom registration, generic configuration boundary, built public key, real P-256 signing/verification, tamper/mismatch/overwrite/rotation guards |
| `check_logging.py` | Log filtering/format/ownership; `--images` checks both built profiles |
| `check_authentication.py` | Threaded PBKDF2, cancellation/expiry/revocation and integration-client polling |
| `check_system_diagnostics.py` | Storage, NVS, partitions, timing and unavailable data |
| `check_product_definition.py` | Canonical PSRAM product and resolver ownership |
| `check_functions.py` | Lua budgets/types, snapshots, migration and channel command contract |
| `check_transport_providers.py` | Third-provider registration, non-HTTP success, validators, lifecycle, API/capabilities, optional exclusion and registry failure |
| `check_endpoints.py` | IN/OUT declaration/admission/cache/pacing contracts and actual workers |
| `check_events.py` | Sampled edges, hysteresis, schedules and event state |
| `check_control_pipeline.py` | Actual acquisition/scheduler/Lua pipeline plus physical sensor servicing/fault containment |
| `check_storage.py` | Atomic configuration preparation/persistence and rollback failures |
| `check_memory.py` | PSRAM allocation ownership and durable service failures |
| `check_procedures.py` | Lua/native ownership, waits, timeout, cancellation and safe cleanup |

`host_tools.py` and `prakiva_auth_client.py` are shared tooling, not obsolete tests.
`tests/` contains required fixtures, C++ checks and SDK substitutes. Aquarium-specific
contract data is frozen in `tests/fixtures/aquarium-product.json`; test expansion goes
to `.pio/test-product-spec.expanded.json`, separately from the active build product.
Hardware-driver tests follow reusable implementations in `src/components/drivers/`; native
example tests follow `products/aquarium/procedures/`. Update tests when those implementations
are replaced.
Temporary signer test keys are generated only under ignored `.pio/` and deleted;
no real private signing key is used.

## Manual device/bench tools: opt-in

These require `requests`, an operator-selected controller, owner credentials and the
specified bench configuration. Read `--help` and the source before running them.
They are NOT invoked by `validate.py` or CI. Setup/OTA tools can change device state.

* `prakiva_system_diagnostics_test.py`: read-only authenticated snapshots/endurance CSV.
* `prakiva_resource_simulator.py`: local HTTP bench source/sink; no controller I/O.
* `prakiva_resource_api_test.py`, `prakiva_resource_multi_test.py`: read-only endpoint
  inspection for their explicitly named bench declarations/simulator scenarios.
* `prakiva_user_resource_test.py`, `prakiva_resource_endpoint_setup.py`,
  `prakiva_resource_multi_setup.py`, `prakiva_resource_sensor_mapping_test.py`,
  `prakiva_resource_collision_test.py`: explicit bench setup/validation, with
  configuration backup and user confirmation where writes are performed.
* `prakiva_ota_activation_test.py`: signed staging, optional `--commit` activation;
  default staging does not request activation.
* `prakiva_ota_trial_interlock_test_v2.py`: deliberate staging/trial admission and
  activation/reboot tests. Requires an appropriately prepared bench controller.

The old `prakiva_ota_test.py` duplicated staging covered by the activation tool and
was removed. `prakiva_resource_out_test.py` assumed the retired direction/command
contract (including an obsolete interval field); it was removed rather than kept
as a misleading current test. OUT behavior is covered by the maintained endpoint
runtime and procedure suites. No remaining test was removed merely because it was old.

See [stabilization](../docs/stabilization.md) for CI/peer checkout and hardware acceptance.
