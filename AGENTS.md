## Per-product releases and trust (2026-12-14)

Read products/RELEASING.md. Root firmware_identity.json owns platform version/build
and family only; selected product release.json owns product_version/release_sequence,
and ota_public.pem owns its public trust key. Never regenerate deployed keys or reset
sequences. Initial supplied products retain original key/sequence 11632. Private keys
stay external. Build/signing must select the product key without a shared fallback.
FirmwareIdentity retains the exact 244-byte V1 prefix, with productVersion appended
at offset 244 (276 bytes total). Signed manifests remain version 1; new verification
requires product_version and compares it to the staged binary. Older firmware can
verify the unchanged prefix for the first transition. Preserve trial/rollback and
explicit old-key/new-image-key rotation. Run check_ota_identity.py, product workspace,
full firmware/app validation and all three builds. Hardware OTA acceptance is separate.

## Hardware build profiles (2026-12-14)

Shared settings live in `[env]`. `esp32-s3-devkitc-1` selects aquarium/COM4;
`esp32-s3-devkitc-1-dev` inherits it with developer logging enabled.
`esp32-s3-board` selects bare board/COM3 via `custom_product_dir = products/bare`.
Keep OneWire/DallasTemperature and aquarium extensions out of bare-board builds.
`custom_product_dir` selects one complete products/<name> directory: product.json,
registration.cpp, drivers and procedures. `scripts/build_product.py` compiles it into
a distinct archive per product. Generic platform drivers remain available in both products.
See `products/BOARD_BUILDER.md` for commands; never uploadfs for a profile change.

## NimBLE host PSRAM policy (2026-12-14)

Read docs/ble-endpoints.md's host allocation section. custom_ble_host_psram=1
selects PSRAM in exp_nimble_mem.c only, through configure_ble_memory.py and a
generated source shim/header after SDK defaults. INTERNAL must be undefined, not set to
zero. Never edit installed SDK/library headers or globally redirect malloc/stacks.
The radio startup probes the actual allocator and fails BLE admission if the
requested PSRAM policy is ineffective. Keep controller/NPL and stacks internal.
Run check_ble_memory.py, both product builds, full validation and radio/OTA bench
checks; static build size does not establish runtime savings.

## Rationalized control image and history (2026-12-14)

Read `docs/rationalization-2026-12-14.md`. Scheduler ControlImageView is an
owner-loop-only read-only borrow: never retain it across acquisition/configuration
commit or expose it to another task. History gates copies by publication revision,
while preserving held samples at window boundaries and independent clock/write work.
Keep procedure GPIO alias matching lazy/shared and retire through IActuatorDriver.
Run the production history test (included in validate.py), full validation and both
product builds; linker RAM savings do not prove measured runtime timing gains.

## App-configurable hardware board (2026-12-13)

Read `products/BOARD_BUILDER.md`. Default/aquarium build uses `products/aquarium/product.json`;
`esp32-s3-board` selects `products/bare/product.json`. Trust developer-advertised
GPIO roles and drivers. User `hardware` bindings compose into the same product
before registry initialization; topology changes need explicit reboot. Keep
app projection, pin sharing/settings checks, fixed local source/destination and
safe retirement aligned. Procedure output aliases share resource ownership keys.
IN `response_function` roots a function per CC and copies only its valid completed
snapshot into the reply; never evaluate Lua or acquire from a transport callback.

## Incoming endpoint retirement (2026-12-12)

Compare persisted IN declarations without registry-only id/type/origin metadata. Policy-only
Apply must preserve unchanged routes and cache validity/sequence; real declaration changes
or removal still retire routes immediately. The endpoint runtime test includes boot metadata.

## BLE endpoint transport (2026-12-12)

Read docs/ble-endpoints.md. ble-json is endpoint v2 with unchanged IN/OUT/cache semantics;
configuration.ble_connections holds at most two stable peer IDs. Keep connection references,
explicit reboot topology, safe destination retirement, app drafts/backup and capabilities aligned.
Connectivity tests reuse an already-connected saved client for the same BLE identity;
never create a duplicate link or delete the saved client after testing. Report connection,
encryption and missing-service failures separately. Connected peers may stop advertising.
NimBLE 2.3.9 initializes lazily; serialize radio work off the owner loop. BLE callbacks copy
bounded 512-byte frames only; owner-loop service publishes IN caches through ResourceManager.
Disconnect notifications stay in internal atomic RAM; owner-loop loss handling revokes peer
acknowledgements/caches and cancels unsent work. Reject old-generation completions; remote
state actuators must acknowledge safe then reassert unchanged policy targets. Preserve endpoint
flood control, debug freeze/explicit fetch and OTA admission. No I2C or lean
Runtime profile is implemented here. examples/ble-companion is a separate test project, excluded
from the main build; generated .pio sources are excluded from logging scans. Run full validation
and the app BLE browser check; radio/coexistence/reconnect/OTA acceptance still needs hardware.

## Phased debugger contract (2026-12-11)

Read docs/debugger.md. kind:inputs prepares functions/derived sensors only; kind:policies
uses the exact prepared image without rerunning functions. Enforce revision readiness and
retain prior control traces separately for Outdated inspection. Event-flag overrides preserve
prepared inputs. inspect_function uses a temporary image and separate inspection result.
Keep matching app foldable stage cards, capability gating, parsers and tests synchronized.

## Frozen-snapshot debugger (2026-12-11)

Read docs/debugger.md. Debug v1 pauses automatic control in the owner loop and holds
existing outputs; never dispatch preview commands. Require idle procedures and all OUT
work drained under the reservation gate before entry. IN returns 423/DEBUG_ACTIVE with
no cache/counter mutations. Only explicit acquisition may queue due automatic OUT work; authenticated debug_fetch
may issue one deliberate OUT call with validated, frozen mapped payloads. Recalculation
(kind:pipeline) updates derived sensors/functions while preserving pins and baseline;
it must never perform I/O. See the debugger extension contract.
Keep the isolated Lua/event runtime, frozen sensor boundary, revision guards, PSRAM state,
policy shadows and purple indicator aligned with the app. Lease expiry/exit cancel queued
work, drain running work, discard debug state and force fresh production acquisition.
Run full validation; production pipeline and endpoint tests cover debug behavior.

## Event and Lua polish (2026-12-10)

Event contract v2 adds `schedule.conditions` (1-16 OR rows; fields within a row AND),
required minute and optional hour/day-of-week/day-of-month. Date selectors are mutually
exclusive; `clamp_to_month_end` is allowed only with day-of-month and follows Gregorian
leap years. Keep no-startup/no-catch-up/no-backwards-replay minute semantics. Read legacy
weekly schedules and convert app drafts without changing meaning. Boolean `kind:function`
events select declared bool fields, root their dependency chain and fire every valid-true
CC (no automatic edge/rearm). Preserve graph/deletion/backup validation parity.
Canonical Lua names are `util` for helpers and `ctrl` for procedure actions. Old names
remain read-only aliases for stored scripts; never rewrite source blindly. Keep discovery,
editor references and host tests aligned. Advanced network timing remains collapsed.

## Product customization boundary (2026-12-09)

Firmware developers start at `products/START_HERE.md`. `products/aquarium/product.json`, custom
`products/aquarium/drivers/`, native `products/aquarium/procedures/` and `products/aquarium/registration.cpp` are
product-owned. Reusable DHT11/DS18B20/simulators now live in platform include/src components/drivers;
only custom drivers remain product-owned. Never reintroduce concrete product
sensor names into the platform initializer. `IComponent::configure()` receives
borrowed `ComponentConfiguration` before begin(); copy needed settings, validate
resources and keep hardware work bounded. Product sources compile via
`scripts/build_product.py`; examples are excluded. Preserve the existing wire IDs
and expanded product definition when reorganizing. Shared platform release metadata/board settings stay at root; each product owns
release.json and its public trust anchor ota_public.pem.
The signer is `products/prakiva_sign_release.py` (explicit user-requested placement),
with external private keys and verified P-256 signatures. No automatic key generation
or rotation. Keep firmware and sibling app contract-check paths synchronized.

## Login performance correction (2026-12-09)

Read firmware `docs/authentication.md` and `docs/performance-tuning.md`. Measured login
spent 5695.845 of 5712.284 ms in PBKDF2. Routine owner sign-in now uses one lazy,
core-0 priority-1 crypto task (4096-byte internal stack), 128-round yielding batches,
and unchanged 100,000-round PBKDF2-HMAC-SHA256. Keep NVS, session issuance, credential
epochs and all controller state on the owner loop. Never move the protocol dispatcher
into the worker. Authentication contract v2 returns a temporary pending ID and polls
`get_authentication_result`; update firmware, app and integration clients together.
One admitted job, short result retention, cancellation and stale-result invalidation
must remain bounded and fail closed. Do not log credentials, verifier bytes or tickets.
Claim/reset/password-change hashes remain synchronous administrative operations.
Network timings overlap; do not sum nested rows or call elapsed time CPU usage.
Worker timings are separate from main-loop traces. Hardware acceptance after this
correction is still required; the three wikis follow performance validation.

## Storage and loop diagnostics (2026-12-09)

Read firmware `docs/system-diagnostics.md`. System diagnostics report LittleFS byte
capacity/usage, NVS available entries (not invented free bytes), and app-slot roles,
capacity and metadata image length. Unknown counters remain null. Do not hash/verify
firmware, initialize/erase NVS or mount/format storage when collecting diagnostics;
skip inactive-slot metadata while OTA is active. Main-loop timing uses fixed RAM and
64-bit elapsed time, retaining the peak iteration/uptime/stage breakdown and latest
100-ms-or-longer iteration. It includes waits and yields, excludes setup(), and is
not a CPU-usage or controller-cycle measurement. App Refresh is on demand. Keep the
wire parser, unit conversions and both repositories' diagnostics checks synchronized.

## Sampled events (2026-12-09)

Read firmware `docs/events.md` (from the app: `../prakiva_firmware/docs/events.md`).
`configuration.events` contains at most 24 threshold/rearm, IN-received, cycle-interval
or weekly schedule declarations. Evaluate once after the complete dependency-ordered
sensor/function snapshot and before policies. Flags are shared, read-only and last one
CC; do not implement consumable events, occurrence queues or procedure emission.
`event_control` binds flip and optional flop to normalized channel values; flop wins.
State destinations latch desired commands; trigger destinations skip busy requests and
never replay them. Preserve unchanged event/latch RAM state across Apply. Sources and
references are checked against proposed declarations. Existing threshold rules retain
failure/grace/safe behavior; new threshold policies use reusable events. OUT periodic
acquisition is queued only at CC boundaries; cache reads remain passive. Keep worker
pacing, IN flood control and procedure servicing asynchronous. Topology still requires
an explicit reboot. Resources owns event editing; dashboard details are read-only and
fetch on demand. Update both firmware and app, validation and backup/draft paths together.

## Shared product v3 and procedures (2026-12-08)

This supersedes older dual-projection, legacy-slot and unavailable-procedure notes below.
The prototype intentionally requires matching app/firmware; no old public product contract
is supported. Read firmware `docs/product-definition.md` and `docs/procedures.md`.
One immutable PSRAM `ProductDefinition` serves runtime and discovery. Channels bind once
through `binding.component_id`; no mappings/destination copies or derived declaration lists
are sent. App selectors read components/bindings. Procedures use bounded Lua resumes,
explicit channel ownership, wait/set/fail and permissioned OUT invoke; no returns or live
acquisition. Apply/OTA reject while active; safe cleanup retains ownership until accepted.
Native C++ and user Lua procedures share this runtime; read firmware `docs/native-procedures.md`.
Product-native declarations are read-only, excluded from user configuration/backups and
cannot be overridden. ProcedureActuatorDriver is the only trigger adapter; the
virtual-actuator interface/private dependency bindings are retired.
Reuse each controller's saved token after server validation, including across app restarts.
Biometrics/passwords mint a new session only when no valid token remains. A memory-only
device/token validation cache avoids redundant synchronization during navigation. Logout, token
replacement and server invalidation revoke that unlock. Password fallback remains available;
never force enrollment. Cached inactive login pages must not auto-prompt.

## Stabilization contract

Serial logging: read `docs/logging.md`. Use `PRAKIVA_LOGE/W/I/D` with fixed tags and literal formats; never direct Serial printing or payload/credential dumps. Normal profile is INFO; `esp32-s3-devkitc-1-dev` enables DEBUG. Disabled log arguments must have no required side effects. Preserve API errors, persistent boot records and watchdog output independently of serial filtering.

Memory policy: see `docs/memory.md`. Use explicit PSRAM allocation for bulk JSON/state; check failures before publishing/persisting. Keep ISR/cache-disabled/flash staging and task-stack constraints intact. `tools/validate.py` includes memory-service fault tests.

Read `docs/stabilization.md` before changing control/configuration paths. Configuration contract v2 requires expected_revision, prepares Lua/policies before persistence and reports saved/active revisions. Scheduler and Lua share one completed image. Sensor replies include coherent raw values and monotonic sample metadata. Preserve explicit threshold failure grace/safe settings (legacy absence holds), asynchronous safe recovery/reassertion and deferred safe commands on policy removal. Never restore over a concurrent update. Validate using firmware tools/validate.py --with-app or app npm.cmd run validate. Pinned dependencies and CI peer settings are documented there.

## Current channel command contract (2026-12-07)

Read `docs/actuator-channels.md`; it supersedes older slave/Follow endpoint descriptions below. `channel_command_version:1` uses per-channel normalized float commands, clipping to 0-1 and binary positive-ON; physical scaling occurs once in the dispatcher. `resource_value` selects declared float endpoint/function fields with normalized safe fallback. Bool/int sources need explicit Lua conversion. Preserve actuator function execution roots, proposed-declaration deletion/type guards, graph edges and migration parity. Built-in sensor sources and actuator destinations are published read-only; retain locked legacy sensor overrides. User OUT bindings stay component/channel mapped. Procedures are supported; preserve their ownership and cleanup contract. Keep both repositories and backup migrations synchronized.

# PRAKIVA firmware

Read `../AGENTS.md` for architecture, wire contracts and resource-binding verification status. Preserve existing working-tree edits.

## Target, dependencies and layout
- ESP32-S3 DevKitC-1, N16R8 hardware (16 MB flash, 8 MB OPI PSRAM); Arduino C++ with PlatformIO environment `esp32-s3-devkitc-1`, `espressif32` platform, QIO flash and `qio_opi` memory. `BOARD_HAS_PSRAM` and `PRAKIVA_OTA_ENABLED=1` are enabled.
- `platformio.ini` declares core ArduinoJson, RTClib and Adafruit NeoPixel dependencies; selected driver/transport catalogues add OneWire, DallasTemperature and NimBLE only when needed. DHT11 uses the platform's bounded elapsed-time reader; preserve the pulse/frame deadlines and interrupt restoration. Platform, framework packages and libraries are version-pinned to the tested installation; upgrade deliberately and rerun full validation.
- `src/main.cpp`: startup sequencing and cooperative loop. `src/core/` + `include/core/`: Wi-Fi/protocol, storage, identity/auth, clock, acquisition/history/calibration, diagnostics and OTA.
- The active `ProductDefinition` in `prakiva_product_definition.h` owns the immutable canonical PSRAM document, rebuilt at boot. The old on-disk projection cache and mock/simple product loader are retired. Large projection documents use the existing PSRAM allocator.
- `src/product/` + `include/product/`: product projections, resource registry/manager, component initialization and capability dispatch. `src/components/core/` defines interfaces/registry; `drivers/` implements reusable GPIO/PWM, resource and remote adapters; reusable DHT11/DS18B20/simulators also live there; product-specific extensions stay in `products/<name>/drivers/`. `src/scheduler/` + `include/scheduler/`: policy loading/evaluation.
- `products/aquarium/product.json` is canonical for product `prakiva_aquarium_rev1`, revision `1.0`, resources, components and capabilities. Authoring schema v3 uses channel profiles and single bindings; `scripts/product_spec.py` validates/expands it without legacy projection catalogues. `scripts/embed_product_spec.py` embeds minified expanded JSON and generates identity from `firmware_identity.json`. Read `docs/product-definition.md`; run `tools/check_product_spec.py` after schema changes. Never edit `.pio/build/.../generated_include/` headers.
- `tools/`: Python resource simulator, API/hardware integration checks, OTA checks and release signer. Read each tool's arguments before execution; several change controller state. `lib/` currently contains only its placeholder README.

## Pinout and behavior
GPIO numbers below are ESP32 GPIOs, not connector positions. Keep product resources and driver configuration in sync.

| Function | GPIO | Current implementation |
| --- | --- | --- |
| White / red / green / blue lighting | 4 / 5 / 6 / 7 | PWM, 5 kHz, 8-bit, input 0ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Å“100%, starts at zero |
| Fan / CO2 / heater / chiller / filter group | 14 / 15 / 16 / 17 / 18 | Active-high binary, starts LOW; spec records LED-only testing without relay/mains |
| DS3231 RTC SDA / SCL | 8 / 9 | `Wire.begin(8, 9)` in `prakiva_time.cpp`; service pins generated from product services.rtc references |
| DS18B20 water temperature | 10 | OneWire, first probe, asynchronous 12-bit conversion (750 ms), 2 s sample interval |
| DHT11 temperature + humidity | 11 | Shared driver bus/cache, minimum 2200 ms between acquisitions |
| Onboard addressable status LED | 48 | NeoPixel, owned by indicator service |
| pH ADC | 1 | Reserved; current pH component uses a dummy driver |
| Ultrasonic trigger / echo | 12 / 13 | Reserved; no physical ranging driver active |
| Relay master enable | 21 | Reserved, not activated |

Do not infer physical driver support from a GPIO declaration alone. Check component driver assignments; other test/dummy/virtual components remain in the product. GPIO is 3.3 V logic; confirm external sensor voltage, pull-ups and output interface hardware before connecting loads.

## Runtime constraints
- Lua `status.endpoints.<id>` exposes only received/valid/busy/state, copied atomically with cached business values. Preserve nonblocking snapshot reads, endpoint dependency permissions and read-only access. Action-only endpoint dependencies allow status inspection but never make them data sources. Run both host scripting and endpoint checks; see docs/scripting.md.
- Read `docs/endpoints.md` before editing endpoint contracts. IN/OUT names describe the caller; `returns` business fields make either direction a source. Only OUT owns network workers; IN uses authenticated local HTTP routes and atomic caches. Cache reads never send requests. All OUT attempts share system spacing and fair turns; IN has early admission and 429/Retry-After. Per-endpoint cooldown may only strengthen the system floor. Use 64-bit monotonic cache freshness. Preserve one pending invocation, bounded bodies/headers, declared arguments, endpoint-only credentials, Follow endpoint safe fallback, and proposed-declaration policy validation. Migrate unversioned endpoints/slave receivers and supported senders to contract_version 2. Changed/removed IN routes retire immediately while topology still waits for explicit reboot. Verify actual production endpoint code with `tools/check_endpoints.py` and shared sibling app fixtures.
- User-defined topology is in `docs/user-components.md`: 8 sensors + 8 actuators, 32 total instances. Compose built-ins plus proposed declarations for validation; never use resident workers as declaration authority. Topology applies on separate reboot, with safe retirement of removed/rebound OUT destinations. Preserve legacy configured IDs and remap retained history columns.
- The current sensor source contract is `docs/sensor-resources.md`: ordinary sensors select local/function/endpoint resources through `sensor_sources`. `IVirtualSensorDriver` and parameter editors are retired; keep legacy handling confined to migration.
- `src/scripting/` and `include/scripting/` implement Lua Functions; `scripts/prepare_lua.py` prepares SHA-256-pinned Lua 5.5.1 under ignored `.pio/runtime-sources/`. Read `docs/scripting.md` before changing script contracts, budgets or acquisition integration. Never expose live driver/service handles to Lua. Unused functions remain dormant; function slots resolve through a combined dependency graph and existing calibration/history path. Verify the production engine with `tools/check_functions.py` after a PlatformIO build.
- Follow existing `prakiva` namespace, `prakiva_*.h/.cpp` pairing and driver interfaces. Product-specific GPIO/IDs belong in the product specification, not scheduler logic.
- Keep autonomous control running while the app disconnects. The loop updates actuators, acquisition, history, scheduler, HTTP/network, indicator and OTA health. Avoid adding blocking I/O to this path; resource HTTP work uses the resource manager workers.
- Preserve measurement validity/status separately from driver readiness; a disconnected probe must not fabricate readings or prevent boot. History aggregates 300 s windows and retains 288 points, with gaps for unavailable data.
- Read complete saved configuration documents with `parseConfigurationJson` in `core/prakiva_json.h` (shared nesting limit 30), including boot topology and Lua startup. Never use the ArduinoJson default depth for the editor document. Keep early boot failures visible on serial as well as in the boot log.
- Use the existing PSRAM JSON allocator for large documents. Loop task stack is 16 KiB; JSON nesting limit is 30, protocol request limit 64 KiB, persisted configuration record limit 48 KiB. Controller cycles allow 1ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Å“60 s; remote HTTP intervals allow 1ÃƒÂ¢Ã¢â€šÂ¬Ã¢â‚¬Å“3600 s (default 5 s).
- Resource registry capacity is 32 total; current product exposes up to 8 user endpoints and up to 8 user sensors/8 user actuators; empty remote slots are retired. User resource declarations and remote bindings activate at boot; saving configuration does not rebuild the live resource registry. Keep persisted, registered and runtime states distinct.
- Configuration/history use LittleFS on partition label `spiffs`; identity, ownership, Wi-Fi and time settings use Preferences/NVS. Preserve atomic configuration temp/backup verification and `LittleFS.begin(false, ...)` (no automatic destructive format).
- `default_16MB.csv` resolves from the installed Arduino framework, not this repository. Inspected layout: app0/app1 each `0x640000` (6,553,600 bytes); filesystem `0x360000`; separate NVS, OTA data and coredump partitions. `maximum_size=16777216` in PlatformIO is not the OTA image capacity.
- Preserve signed-manifest verification, SHA-256, product/hardware checks, monotonic release sequence, OTA admission interlocks and trial/rollback health checks. Shared platform identity belongs in `firmware_identity.json`; product version/sequence and public key belong in the selected product directory; do not store private signing keys in the repository.

## Windows PowerShell commands
The installed PlatformIO executable is outside PATH. Use its explicit location:

```powershell
Set-Location 'C:\Users\Bibhas\Documents\Projects\prakiva\prakiva_firmware'
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e esp32-s3-devkitc-1
```

Output: `.pio/build/esp32-s3-devkitc-1/firmware.bin` (and `.elf`). If PlatformIO is on PATH, `pio run -e esp32-s3-devkitc-1` is equivalent. The pre-build script runs automatically; do not run it as a standalone Python script.

```powershell
# Flash only when hardware upload is part of the requested task; confirm actual COM port.
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e esp32-s3-devkitc-1 -t upload --upload-port COM4
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" device monitor --port COM4 --baud 115200
```

`COM4` is the configured monitor port, not a guaranteed device assignment. Monitor filters add timestamps, log files and exception decoding. A compile does not validate sensor wiring, endpoint execution or OTA rollback; use the relevant simulator/device checks when those behaviors change. No automated PlatformIO unit-test suite is configured.

## Build manifest and recovery (2026-12-16)

Products own build.json; optional drivers/transports compile via scripts/configure_build.py
and src/components/drivers/catalog.json plus products/<name>/drivers/catalog.json. Generated factories
replace registerProductDrivers. Keep core HTTP/RTC and logical automation adapters mandatory.
Read products/BUILD_AND_RECOVERY.md. Recovery halts automation, preserves owner HTTP access,
and requires explicit authenticated repair plus separate reboot. Never silently discard bad
configuration or format storage. Quarantine must remove transaction fallbacks before atomic
rename so backup recovery cannot resurrect the rejected model. Keep signed OTA trial health,
physical-only safe requests, app routing, build capability ceilings and both host/browser
checks aligned. USB recovery commands are limited to the already-stopped recovery state.

## Explicit driver sources (2026-12-16)

Build authoring schema v2 requires drivers.platform and drivers.product lists; resolve
only within that namespace. Catalogue requires references use platform:ID/product:ID.
Reject selected runtime-ID collisions, dependency cycles and source/header escapes.
Reusable implementations belong in include/components/drivers + src/components/drivers;
custom drivers stay products/<name>/drivers. Promotion changes ownership/manifest only,
not runtime IDs or product.json bindings. Keep factories and library inclusion selective;
adding a library driver must not bloat unrelated products. Logical adapters stay mandatory.
Runtime build/recovery contract remains v1. Read products/BUILD_AND_RECOVERY.md (under
prakiva_firmware from the shared workspace). Validate manifests, host tests and all four
build profiles; verify excluded symbols/libraries. Never flash merely to check a refactor.

## Endpoint transport providers (2026-12-16)

Read firmware docs/endpoint-transports.md. src/transports/catalog.json generates pure
contracts and static runtime providers. HTTP remains mandatory; transports.ble keeps
its existing selection semantics. Drivers and transports are different extension points.
Core ResourceManager/lifecycle/API/capability/configuration code must not gain protocol
switches; implement protocol-specific behavior in provider hooks. Preserve shared pacing,
cache validity/sequences, typed response validation, debug freeze/fetch and OTA gates.
Callbacks only queue bounded frames; owner service publishes IN data. Disconnects use
invalidateTransportConnection(providerId, connectionId), preserving generation guards.
The BLE backend is src/transports/ble/prakiva_ble.cpp; maintain the PSRAM shim match.
No new tasks or runtime provider allocations. Runtime wire/build/recovery contracts are
unchanged. Validate the synthetic third provider, endpoint/recovery/control tests, all
four profiles, app contracts, linked exclusions and actual BLE PSRAM allocation policy.
Do not flash or claim radio/hardware acceptance from host tests alone.

## Native registration and backend naming cleanup (2026-12-16)

Each product defines registerProductProcedures() only in registration.cpp. Native
implementation files expose individual helpers; the aquarium's registerTimedOperation()
keeps the timed_operation entry ID unchanged. Bare products return true. No Lua or
component-driver registration belongs here. Keep examples and host link inputs aligned.
Shared HTTP/BLE internals use EndpointBackendResult.statusCode and buildEndpointPayload;
EndpointExchangeResult remains the provider/core boundary. Do not rename last_http_code
or other wire fields as part of internal cleanup. See docs/ROADMAP-0.2.0.md for evidence
versus unverified acceptance; driver/provider infrastructure does not complete templates
or pilot validation. No new source/header paths are needed for this cleanup.

## Optional MQTT transport (2026-12-17)

Read docs/mqtt-endpoints.md. MQTT-JSON uses the bundled ESP-IDF client and is selected
by transports.mqtt; HTTP-only builds exclude its source and symbols. Two broker
connections, exact topics, QoS 0 and 1024-byte JSON are the current deliberate ceiling.
OUT publishes only; no implicit return/poll/request-reply or offline command replay.
IN callbacks copy bounded PSRAM frames; owner service alone calls receiveTransport
through shared flood/debug/OTA/cache gates. Retained input is opt-in; connection
generations invalidate stale data/acknowledgements. TLS requires a CA and hostname
checks. Run check_mqtt.py, full validation and all profiles; broker/TLS/radio bench
acceptance is separate. Keep app drafts, backup, reset, recovery and reports aligned.
