# Build selection and configuration recovery

Each `products/<name>/build.json` defines the compiled firmware ceiling. The matching
`product.json` defines hardware and built-in objects within that ceiling. User settings
may add instances only from the advertised catalogue. No runtime can enable code omitted
from the image. HTTP management/API, Wi-Fi discovery, RTC/time support, storage, ownership,
OTA validation and the automation engine remain core services. An external RTC chip is
not required just because RTC support is compiled.

```json
{
  "schema_version": 2,
  "transports": { "ble": true, "mqtt": true },
  "drivers": {
    "platform": ["DigitalInputDriver", "BinaryActuatorDriver", "PwmActuatorDriver"],
    "product": []
  }
}
```

Transport descriptors live in `src/transports/catalog.json`, separately from component
driver catalogues. This table controls protocol ownership, source/library inclusion,
validation, connectivity API routing and static provider registration. See
[Endpoint transport providers](../docs/endpoint-transports.md) for extension instructions.

BLE and MQTT are independently optional transports. MQTT uses the bundled ESP-IDF
client and adds no external Arduino library. See docs/mqtt-endpoints.md for semantics. Optional physical driver IDs are selected explicitly. Logical ResourceSensor,
RemoteHttpActuator and ProcedureActuator adapters remain mandatory platform machinery.
At most 16 factories including those three core adapters fit the current registry.

Platform descriptors live in `src/components/drivers/catalog.json`; product extensions live in
`products/<name>/drivers/catalog.json`. `drivers.platform` resolves only against the
platform catalogue; `drivers.product` resolves only against the selected product catalogue.
There is no fallback or override between them. Empty lists are allowed. The shipped
products select reusable drivers from the platform and have no custom drivers.

A descriptor supplies `header`, `factory` (a C++ `new` expression), `sources`, optional
pinned `libraries` and optional `requires`. Platform headers are relative to `include/`
and sources to the firmware root. Product headers and sources are relative to its
product folder. Both must stay inside their respective driver directories.
Dependencies must be explicit: `"requires": ["platform:DigitalInputDriver", "product:MyHelper"]`.
They select registered driver factories, not arbitrary source helpers; list additional
helper translation units in `sources`. A custom driver may depend on a platform driver.

Dependency closure is automatic. Missing selections, unqualified dependencies, cycles,
conflicting library versions, duplicate **selected runtime IDs** across the two scopes,
and header/source path escapes fail the build. Unselected entries can share an ID, but
selecting both implementations (including through dependencies) is rejected. Generated
includes resolve to the chosen catalogue's exact header. Mandatory adapter IDs are reserved.
Driver headers/sources are developer code, not runtime input. Native procedures retain
their existing product registration hook. No manual driver registration is needed.

Example **product** catalogue entry:

```json
{
  "ExampleSensor": {
    "header": "drivers/ExampleSensor.h",
    "factory": "new ExampleSensor()",
    "sources": ["drivers/ExampleSensor.cpp"],
    "libraries": [],
    "requires": []
  }
}
```

Select that entry with `"product": ["ExampleSensor"]` in `build.json`.
`product.json` continues to use `"driver": "ExampleSensor"`; source qualifiers are
build-time information only. The on-device build/recovery metadata remains contract v1;
authoring `build.json` now requires schema v2. Previous flat-list manifests must be edited.

### Promote a custom driver into the platform library

1. Make its implementation independent of product names/pins; obtain settings through
   `ComponentConfiguration`, following the examples and existing bounded driver contracts.
2. Move its public header into `include/components/drivers/` and implementation/private
   helpers into `src/components/drivers/`; update its includes.
3. Move its catalogue entry to `src/components/drivers/catalog.json`, adjusting header and
   source paths. Keep the runtime driver ID, factory behaviour and settings unchanged.
4. Change each consuming manifest from `drivers.product` to `drivers.platform`; update
   any explicit `requires` references from `product:ID` to `platform:ID`.
5. Remove the old product copies/descriptor. `product.json` needs no driver ID changes.
   Run manifest checks, host validation and every affected build.

Browse the [platform driver library](../src/components/drivers/README.md) before writing a
new driver. Cloning the repository gets the whole library; selection controls what enters
an image. New platform catalogue entries do not automatically enter existing builds.

The build includes selected translation units and external libraries, and generates
factory registration plus feature/build metadata under `.pio/build/<env>/generated_include`.
Shared source files are compiled once when any selected driver needs them. Concrete
product components referencing excluded drivers fail before compilation. Advertised
hardware choices and endpoint protocols are intersected with the compiled ceiling;
including a driver does not create an instance or bypass product pin restrictions.

The selected product owns the manifest. Existing BLE-enabled profiles retain BLE:

```powershell
$pio = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\platformio.exe'
& $pio run -e esp32-s3-board             # bare/COM3, build.json
& $pio run -e esp32-s3-devkitc-1         # aquarium/COM4, build.json
& $pio run -e esp32-s3-devkitc-1-dev     # same product with developer logging
& $pio run -e esp32-s3-board-http       # bare/COM3, build-http.json; no BLE
```

`custom_build_manifest` can select an alternative manifest *inside the selected product*.
The HTTP-only example selects DigitalInput and BinaryActuator; it omits NimBLE, ADC/PWM
factory registration and unrelated product libraries. A manifest may select no optional
physical drivers. Never upload a different profile to a working controller casually:
stored configuration might require a capability that the new image excludes.

## Recovery contract v1

Startup validates and composes the complete model before entering automatic control.
Malformed saved configuration, excluded transport references, rejected user hardware,
invalid endpoint declarations, script compilation/dependency failures and rejected
startup policies stop automation. Product/driver initialization failures also stop it.
A disconnected sensor that returns an invalid reading remains a measurement-quality
condition; it is not converted into a valid zero or an automatic restart.

Failure is latched for that boot. The first error records its layer, startup stage
and reason. Initialized physical outputs are requested to their safe state. No remote
endpoint action is dispatched as cleanup. Uninitialized or failed hardware and remote
physical devices cannot be guaranteed electrically safe by software. The onboard LED
shows fault E006 (six red flashes per cycle). Identity/setup failures may require USB.

The owner HTTP API and normal Wi-Fi connection/recovery AP remain available. Reads of
system diagnostics, boot log, time and network status, authentication, explicit network/
clock repairs, reboot and signed OTA remain available. Scheduler steps, acquisition,
procedure servicing, debugger operations and endpoint execution are stopped. The API
uses an allow-list so a future automation operation cannot slip through by default.
Signed OTA admission/trial/rollback checks remain in force; a trial image that cannot
start a valid model is not silently accepted. Test OTA on hardware before deployment.

### App repair path

Normal authenticated connection redirects into **Controller recovery** when the
controller reports recovery. It is also available from Maintenance. The page does not
need the broken capabilities/configuration snapshot. It shows the failure, compiled
features, private export, two explicit repairs and a separate reboot:

1. **Export configuration / recovery archive**: owner-authenticated raw record,
   including malformed JSON as-is. It can contain endpoint credentials. The file is
   private; it is not a redacted report or a Prakiva backup package.
2. **Bypass for one boot**: creates `/configuration.ignore-once`. The next boot consumes
   the marker, ignores saved user configuration and initializes the base product safely
   for recovery inspection. Automation remains stopped. The saved record stays untouched;
   another reboot retries it. This is not a permanent feature toggle or a normal mode.
3. **Clear user configuration**: removes only configuration transaction fallbacks and
   atomically renames the active record to `/configuration.recovery.json`, replacing
   the previous recovery archive. Export the old archive first if it matters. Removing
   `.bak`/`.tmp` before the rename prevents a bad record from reappearing next boot.
4. **Reboot controller**: separate owner-confirmed request; repair never auto-reboots.
   Wait for Wi-Fi, Refresh, then open the dashboard after healthy startup. Phone drafts,
   Wi-Fi, ownership, credentials, calibration, history, OTA keys and firmware are retained.
   Review retained drafts before applying them again.

Clearing user settings cannot repair an invalid embedded `product.json`, driver code,
missing physical hardware or storage failure. Correct the build/product and install
corrected firmware. For user-model errors, fix retained phone drafts after clearing and
rebooting, then use the normal validated Apply. Exported raw JSON can be inspected by a
developer; it is deliberately not imported through an unvalidated recovery write path.

### Owner operations

- `get_recovery_status {session_token}` returns contract_version=1, device_id, active,
  automation_stopped, layer, stage, message, configuration_revision, bypass/archive flags,
  repair availability and compiled build metadata.
- `export_recovery_configuration {session_token, location:"active"|"archive"}` returns
  device_id, location, raw_record and its byte length (bounded by the 48 KiB record limit).
- `repair_configuration {session_token, expected_revision, confirmation:"REPAIR USER CONFIGURATION",
  action:"clear_user_configuration"|"bypass_once"}` requires active recovery, the current
  revision, normal OTA phase and explicit confirmation. It returns status plus
  reboot_required=true. It does not change the active recovery latch or schedule restart.
- `validate_session` includes recovery_active; the device-info response exposes only
  that public readiness flag, not private failure details. Blocked authenticated API
  operations return CONTROLLER_RECOVERY_REQUIRED. Unauthenticated callers still fail
  owner-session validation before receiving those private operations.

When HTTP access fails, physical USB serial recovery is available **only while recovery
is active**. At 115200 baud, send `RECOVERY BYPASS` or `RECOVERY CLEAR`, terminated with
a newline. Then send `RECOVERY REBOOT` separately. Serial logs never dump the raw record,
passwords, keys or tokens. These commands do not factory-reset Wi-Fi or ownership.

## Validation

`tools/check_build_manifest.py` checks selection, dependencies, capability ceilings and
rejection paths. `tools/check_storage.py` fault-injects real quarantine/bypass operations.
`tools/check_recovery.py` compiles the production recovery latch/allow-list for both BLE
feature settings. Full `tools/validate.py --skip-build` includes them. App `validate`
includes recovery parsing/request checks; `check:recovery-ui` exercises actual Ionic
routing and confirmation/repair/reboot paths with mocked controllers across four themes
and phone/tablet widths. Profile builds verify compilation; bench GPIO, BLE coexistence,
power-loss and signed OTA acceptance still require physical boards.
