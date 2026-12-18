# Prakiva 0.1.0 — Firmware Architecture
Revised 17 December 2026 (Asia/Kolkata).

## 02. A map of the architecture
Read by concern, then follow the source references into the implementation.

### How to use this book
The numbered page ranges are the printed PDF page numbers. Every technical page includes owning source files; the source index and baseline manifest support deeper review. Diagrams emphasize runtime boundaries and data ownership rather than every internal method.

### Implementation versus next steps
Current behavior is distinguished from deferred work, such as arbitrary safe hot-reload and a locked lean deployment build. The companion Developer & User Handbook covers detailed screen workflows separately.

| Architecture concern | Pages |
| --- | --- |
| Orientation | 3-4 |
| Structure | 5-9 |
| Use cases | 10-16 |
| Class model | 17-25 |
| Interface reference | 26-26 |
| Runtime | 27-30 |
| Control image | 31-33 |
| Policies | 34-36 |
| Scripting | 37-40 |
| Connectivity | 41-45 |
| App contract | 46-47 |
| Configuration | 48-49 |
| Persistence | 50-51 |
| OTA | 52-53 |
| Memory | 54-54 |
| Observability | 55-55 |
| Debugger | 56-57 |
| Failure model | 58-58 |
| Design decisions | 59-59 |
| Reference | 60-64 |
| Interface reference | 65-65 |
| Connectivity | 66-66 |
| Application | 67-67 |
Sources: src/main.cpp, platformio.ini

## 03. A platform inside the controller
Architecture reference / 0.1.0 plus development update

![context](diagrams/03-context.svg)
### The system boundary
Prakiva combines an ESP32 automation runtime and a smartphone configuration, observation and debugging application. Normal automation executes locally on the controller. A cloud service or additional server is not required. HTTP, BLE and optional MQTT endpoints connect the controller to other systems without changing the sensor, function, event or actuator model.

### The core idea
Acquire a coherent input image, derive values, evaluate policies and deliver commands. Functions read an image and return named values. Events describe occurrences. Procedures perform bounded, cooperative sequences. Endpoints cache exchanged data; they do not become sensors or actuators merely because they communicate.

### A technical reference
This book documents implemented behavior, including concurrency, failure boundaries and retained compatibility readers. It is not a claim of hard real-time execution, certified safety or a production qualification report. The later handbook will cover app workflows in detail.

### Reading routes
Architects: start with context, ownership and the control image. Runtime developers: follow acquisition, policies and procedures. Integrators: use endpoint, API and BLE contracts. Product developers: use product composition, memory and release trust. Page numbers and PDF bookmarks provide direct navigation.

Sources: src/main.cpp, src/core/prakiva_data_acquisition.cpp, src/scheduler/prakiva_scheduler.cpp

## 04. The release, the evidence, the vocabulary
A stable source baseline, rather than a description of an imagined next version.

### Release baseline
Firmware tag v0.1.0 resolves to d97279008800281dadf5794800376d077391d8c0. App tag v0.1.0 resolves to f181ade6a8e7015669b3b07ef9a6d6a32c17b6dc. The build records hashes of cited source files in source-baseline.json. Documentation generation does not compile, flash or alter either runtime.

### Three distinct realities
Declaration: the saved model, including resources that may be unused. Active runtime: boot-created drivers, workers and currently installed evaluators. Control image: the completed, timestamped view used for evaluation. A successful save can precede activation when topology requires reboot. A cached sample can be old even while the driver is active.

### Notation
Solid arrows show calls, dependencies or data direction as labelled. Sequence figures run downward in time. State figures label guards and transitions. Class figures distinguish composition and interface realization. These are architectural UML views: they intentionally omit library-internal classes and boilerplate.

### Evidence and limits
Repository-relative source references appear on each page; the final source index explains the main owners. Exact limits belong to this release and are not promises for future versions. SDK-created tasks and measured runtime heap depend on enabled services and connections, so they are not represented by a single universal total.

Sources: platformio.ini, firmware_identity.json, products/RELEASING.md

## 05. One core, multiple products
Product choices enter through a narrow, compiled customization boundary.

![layers](diagrams/05-layers.svg)
### Platform core
The core owns control images, scheduling, script execution, endpoint admission, persistence, identity, diagnostics and update policy. Generic drivers implement reusable GPIO, PWM and transport behavior. Platform services should not embed application sensor names or product-specific pin assumptions.

### Product workspace
A selected products/<name> directory contains product.json, registration.cpp, drivers, native procedures, release.json and ota_public.pem. The build script compiles the selected sources into a distinct archive. Selected catalogue entries generate driver factories; registration.cpp supplies native procedures; the JSON declares instances, resources, capabilities and permitted user extensions.

### App responsibilities
The React application discovers and adopts controllers, retains per-controller drafts and sessions, renders capabilities, edits models and generates reports locally. It is a client of the controller contract, not the runtime scheduler. Losing the phone does not stop a configured automation model.

### Extension rule
Add a driver or native action at the product boundary; expose its capabilities through the declared schema. Keep acquisition bounded and actuator retirement explicit. Avoid adding parallel configuration paths that bypass the same registry, validation and command-dispatch rules.

Sources: scripts/build_product.py, src/product/prakiva_component_initializer.cpp, src/components/core/prakiva_component_registry.cpp, ../prakiva_app/src/App.tsx

## 06. The domain model
The same object catalogue supports built-in and user-defined automation.

![domain](diagrams/06-domain.svg)
### Resources and components
Resources describe usable connections and hardware facilities. Components are instantiated drivers. Capabilities describe what the app and runtime can do with those components. The developer can restrict which pins and driver roles the user may instantiate; the app is not an unrestricted ESP32 pin allocator.

### Information and action
A sensor adds display, calibration and measurement semantics to a source. A function returns a declared flat set of typed values. An event exposes a cycle occurrence and related data. An actuator contains channels, each with a policy and destination. A procedure is an action sequence, not a value-producing function.

### Shared references
A source may feed multiple consumers. An event may govern multiple channels. Declared dependencies establish value evaluation order and deletion validation; they are not a list of consumers. Unused functions, events and procedures may remain in the configuration.

### Destination distinction
A GPIO driver changes hardware. An OUT endpoint delivers a request. A procedure starts a cooperative invocation and owns its declared channels while running. These destinations share dispatch infrastructure, but acknowledgement and physical completion have different meanings.

Sources: include/product/prakiva_resource_registry.h, include/scripting/prakiva_functions.h, include/scripting/prakiva_procedures.h, include/scripting/prakiva_events.h

## 07. Product definition and build composition
Product instances select hardware and extensions; the platform provides the common runtime.

### Canonical product document
The product definition separates specification, resources, services, components, capabilities, channel_profiles and user extension capabilities. Hardware-capable products may also declare hardware_capabilities; procedures are optional. history_policy belongs to the product. The platform does not require any application-specific collection of sensors or outputs.

### Dependency boundary
Shared framework and transport libraries support the platform. Device-specific libraries belong to the selected product environment, alongside the drivers that use them. Component counts, units, polling/history settings and pin assignments come from declarations; they are not intrinsic properties of Prakiva.

### Selection and compilation
custom_product_dir selects one complete products/<name> directory. scripts/build_product.py compiles its implementation archive. Pre-build steps embed the product and combine platform identity with product release metadata and the selected public trust key. Samples are scaffolding until explicitly registered and declared.

### Build environment
Select a PlatformIO environment that names the intended product and supported board. Serial ports are workstation settings. Logging is a build choice. The tagged implementation targets ESP32-S3 with external PSRAM; board, flash layout and peripheral libraries remain explicit build/deployment settings rather than application-domain assumptions.

| Selection | Responsibility |
| --- | --- |
| custom_product_dir | Product JSON, selected driver catalogue and native actions |
| board / framework / memory settings | Compatible hardware target and toolchain |
| lib_deps | Shared libraries plus selected product dependencies |
| upload_port / monitor_port | Developer workstation connection |
| custom_developer_logging | Build-time diagnostic verbosity |

Build contract: platformio run -e <selected-environment>
Upload contract: platformio run -e <selected-environment> -t upload
Replace the placeholder with an environment declared in platformio.ini.

Sources: platformio.ini, scripts/build_product.py, products/START_HERE.md, docs/product-definition.md

## 08. Hardware resources are product contracts
The platform consumes approved resource roles; each product supplies its own hardware map.

### Developer-owned catalogue
The selected product declares available resources, their identifiers, supported roles and user assignment permissions. GPIO numbers, ADC eligibility, PWM limits, polarity and electrical settings belong to that board/product definition. Prakiva does not require a particular sensor model or output pin.

### Resolve names to hardware
A component binds a logical port such as data or output to a resource ID. ComponentConfiguration resolves that declaration during boot. Capability channels bind to component IDs. App-created hardware components use the same catalogue and initialization path, constrained by developer-advertised roles.

### Ownership and sharing
Product declarations decide which resources can be shared and under what settings. Procedure ownership resolves physical output aliases as a basic safeguard. The application designer must still coordinate conflicting normal policies. Platform services and reserved board facilities remain outside unrestricted user assignment.

### Validation boundary
The platform validates declared types, roles, references and driver requirements. The product developer supplies an accurate electrical map and compatible device libraries. Board substitutions or external circuits require reviewing that product contract; they do not change the sensor/function/event/actuator architecture.

| Illustrative logical resource | Product-supplied contract |
| --- | --- |
| measurement_input | Board input pin, supported driver and acquisition settings |
| state_output | Board output pin, polarity and safe state |
| level_output | PWM-capable pin, range and frequency |
| clock_bus | Optional clock peripheral bus resources |
| reserved_service_resource | Platform/board ownership; user assignment restricted |
Sources: include/components/core/prakiva_component_configuration.h, src/product/prakiva_component_initializer.cpp, include/product/prakiva_resource_registry.h, docs/product-definition.md

## 09. Driver contracts and lifetime
A stable registry lets the runtime borrow references without copying topology.

![drivers](diagrams/09-drivers.svg)
### Configuration before hardware
IComponent.configure receives borrowed ComponentConfiguration. Copy required settings before returning, validate resource requirements and defer hardware activity to begin. A borrowed JSON view must not become an unowned long-lived pointer. Registry-owned driver instances remain stable during the boot lifetime.

### Sensor contract
ISensorDriver.update advances conversion or polling work; get supplies a reading. A successful get call is not synonymous with a valid measurement: validity and timestamp travel with SensorValue. Faulty or absent hardware should produce bounded failure and invalid status, rather than block the owner loop indefinitely.

### Actuator contract
IActuatorDriver supports set, get, update, safe-state handling, retirement and command-refresh signaling. update is the natural place for bounded progress. A procedural destination uses the shared procedure runtime instead of recreating a second virtual-actuator execution model.

### No dynamic topology swap
The registry is boot-owned. Reconfiguring policy values is different from replacing an instance or transport connection. Structural changes are saved and explicitly rebooted into a newly initialized registry; a general safe hot-reload of arbitrary drivers is outside this release.

Sources: include/components/core/prakiva_component.h, include/components/core/prakiva_sensor_driver.h, include/components/core/prakiva_actuator_driver.h, src/components/core/prakiva_component_registry.cpp

## 10. Actors and system boundaries
UML use-case view / owner-facing operation of the app and controller.

![uc-owner](diagrams/10-uc-owner.svg)
### Human roles
The Owner configures and inspects an adopted controller. The same person may also act as automation designer, debugger or product developer; UML roles describe a responsibility, not necessarily a different account. The firmware currently has one owner/session model, not a hierarchy of separately authorized operator roles.

### The system boundary
This diagram treats the app and controller as the Prakiva system. The phone provides editors, local drafts and reports; the controller validates, saves and executes the model. A normal autonomous cycle does not require the Owner to stay connected.

### Reading the diagram
A solid actor association shows participation. An ellipse is a user goal, not a class or background task. Dashed include means mandatory shared behavior within that use case; extend marks a conditional addition. Authentication is a precondition for protected operations rather than a new password prompt on every action.

### Related specifications
UC-01 covers adoption/ownership; UC-02 configuration activation; UC-03 autonomous control; UC-05 procedure operation; UC-06 debugging. The following diagrams cover external peers and the development/release toolchain.

Sources: ../prakiva_app/src/components/controller-dashboard/ControllerMenu.tsx, src/core/prakiva_protocol.cpp, src/main.cpp

## 11. External peers exchange typed data
UML use-case view / the peer is outside the controller, even when it also runs Prakiva.

![uc-peers](diagrams/11-uc-peers.svg)
### Incoming client
An External client invokes a declared IN path over HTTP or the shared BLE GATT service. The controller admits the call, validates its key/data and publishes cache/occurrence information. Optional replies use static response data or a completed response-function result; the callback does not acquire sensors or run Lua.

### Outgoing service
The Remote service receives controller-initiated OUT requests. Automatic acquisition or explicit policy/procedure intent supplies the trigger. Cached results feed future control images. An OUT endpoint with no business returns is an action destination, not an information source.

### Physical environment
Sensors supply observations; actuator hardware receives commands through declared drivers. These are external participants in the controller boundary. The scheduler, resource worker and Lua VM are internal collaborators and are therefore not drawn as actors.

### Use-case constraints
UC-04 separates request acceptance from downstream physical action. Flood control, freshness and authentication remain independent guards. A BLE write acknowledgement alone is not the correlated business acknowledgement.

Sources: src/product/prakiva_resource_manager.cpp, src/core/prakiva_wifi.cpp, src/transports/ble/prakiva_ble.cpp, src/product/prakiva_actuator_dispatcher.cpp

## 12. Develop, release and maintain a product
UML use-case view / development tools and installed runtime have separate trust boundaries.

![uc-release](diagrams/12-uc-release.svg)
### Product developer
UC-07 selects a product, adds factories/drivers/native procedures and declares resources/capabilities. PlatformIO builds the selected product with the shared platform. This is a development-time activity; the deployed controller does not compile uploaded C++.

### Release engineer
UC-08 signs a built binary with an external private key and increasing product sequence. The package is transported by the app; the installed controller verifies it with its embedded public key. The private key is neither an app configuration field nor a controller NVS setting.

### Conditional activation
A compatible, valid image can be staged before activation. Explicit activation/reboot extends the staged-update flow when requested. Runtime trial health and rollback checks follow boot; they are not a claim that successful package selection alone proves the new firmware healthy.

### Scope of roles
The same developer may also be release engineer and owner on a bench. Keeping the roles separate in the diagram makes the key-custody boundary visible without inventing additional firmware user roles.

Sources: scripts/build_product.py, products/RELEASING.md, products/prakiva_sign_release.py, src/core/prakiva_ota.cpp

## 13. UC-01 / adopt; UC-02 / apply
Detailed contracts / who starts the work, what succeeds and what can interrupt it.

### UC-01: actor and preconditions
Owner initiates discovery/adoption from the app. The controller is reachable and its device identity/setup state can be read. For initial claim it is unclaimed; for a previously claimed device the owner follows sign-in instead. Trigger: Add controller or open a discovered device.

### UC-01: main flow and result
Discover the address, verify permanent device ID, choose a phone-local name, claim with owner ID/password/reset PIN when required, then configure networking and sign in. Success leaves an adopted controller and a valid owner session. Moving Wi-Fi changes location, not identity. Unreachable, already claimed or invalid credentials leave a visible recovery path.

### UC-02: actor and preconditions
Owner has a valid session and a locally saved candidate. Trigger: Apply Configuration. The candidate must fit the record budget and its declared references/types must be valid. Running procedures or conflicting OTA state can prevent admission.

### UC-02: main flow and alternatives
Prepare and normalize; review base revision; set with expected_revision; revalidate; persist; activate live or report reboot-required. Success distinguishes saved/active revisions. Conflict requires reconciliation; validation failure retains the draft. If the response is lost after persistence, read back state. Structural activation waits for an explicit reboot.

Sources: src/core/prakiva_protocol.cpp, src/core/prakiva_config.cpp, src/product/prakiva_product_runtime.cpp, ../prakiva_app/src/services/configuration-apply.ts

## 14. UC-03 / control; UC-04 / exchange
Detailed contracts / autonomous execution and external communication.

### UC-03: trigger and normal flow
Actor: the physical environment, with the Owner having supplied the model beforehand. Preconditions: initialized product, active configuration and normal mode. At a cycle boundary, acquire native readings, project endpoint caches, evaluate rooted functions/derived sensors/events and publish an image. Scheduler evaluates applicable channel policies and dispatches allowed intent.

### UC-03: result and failure branches
Result is a coherent evaluated image and accepted commands where drivers permit them. Invalid input propagates quality or the configured hold/safe behavior. Procedure ownership can suppress ordinary dispatch. Rejected remote delivery is not recorded as physical success. Debug mode pauses the production path; missed threshold transitions between images are not reconstructed.

### UC-04: trigger and normal flow
Actor: External client for IN, Remote service for OUT. IN trigger is a request to a declared path. Validate transport/key/size/rate/schema, publish business cache and return an acknowledgement/optional response. OUT trigger is eligible automatic acquisition or explicit action intent; reserve worker work, perform I/O, validate response and publish cache/completion.

### UC-04: result and alternatives
Accepted IN data can affect consumers only through a subsequent image/policy evaluation. OUT completion and cached-data validity are separate results. Wrong key, malformed fields, debug pause, retirement or flood control rejects admission. Timeout/reconnect follows transport policy. No exactly-once remote physical action is guaranteed.

Sources: src/core/prakiva_data_acquisition.cpp, src/scheduler/prakiva_scheduler.cpp, src/product/prakiva_resource_manager.cpp, src/transports/ble/prakiva_ble.cpp

## 15. UC-05 / sequence; UC-06 / debug
Detailed contracts / cooperative actions and isolated inspection.

### UC-05: trigger and preconditions
Owner or a procedure-backed trigger actuator starts a declared procedure. Required channels are available, no duplicate invocation is running, concurrency limits permit it and OTA/reboot admission is clear. The runtime claims all declared channels and starts the Lua/native implementation.

### UC-05: flow and terminal outcomes
Resume bounded steps, refresh reads from the latest completed image and yield on waits. Successful completion applies configured completion behavior; failure/cancel/timeout initiates safe cleanup. Release ownership only when required cleanup is accepted. Busy requests are rejected rather than queued. Pending remote cleanup can leave SAFE_PENDING/CANCELLING; reboot does not resume the invocation.

### UC-06: trigger and normal flow
Owner selects Enter debug mode. Require a completed image and quiescent production work. Hold physical outputs, capture/override inputs, recompute derived values, evaluate shadow policies, then inspect traces. Revision/readiness fields identify which inputs produced the result.

### UC-06: safeguards and exit
An explicit debug OUT fetch is real external I/O; shadow policy evaluation never dispatches hardware or starts a procedure. IN calls are refused without changing the frozen state. Exit or lease expiry drains the barrier and resumes via fresh acquisition. Debug overrides are volatile and do not become saved configuration.

Sources: src/scripting/prakiva_procedures.cpp, src/core/prakiva_debug.cpp, src/main.cpp, docs/debugger.md

## 16. UC-07 / build; UC-08 / upgrade
Detailed contracts / product customization and authenticated firmware maintenance.

### UC-07: developer flow
Product developer selects products/<name>, declares resources/components/capabilities, registers custom factories and native callbacks, then builds the matching PlatformIO environment. Preconditions: valid product definition and available dependencies/toolchain. Result is a binary with selected product identity and embedded public trust anchor.

### UC-07: validation and installation
Unknown factory, invalid pin/role, incompatible declarations or compile failure stops the build/install workflow. USB installation chooses the physical board/port explicitly. A runtime resource-registry reload or an in-app C++ compiler is not part of this use case.

### UC-08: release and owner flow
Release engineer increases sequence, builds, signs and retains protected private-key custody. Owner selects the signed package in the app. Installed firmware checks current trusted signature, product/hardware identity, greater sequence, size/hash and staged binary identity before commit. Owner explicitly activates the staged image.

### UC-08: postconditions and alternatives
After reboot the candidate passes trial health before being marked valid. Bad signature/identity/hash or nonincreasing sequence is rejected. Transfer/staging can time out or be aborted. Failed trial requests rollback. Lost signing key requires physical recovery or an earlier authorized rotation; generating an unrelated key does not authorize an old installed controller.

Sources: products/START_HERE.md, products/RELEASING.md, src/core/prakiva_ota_security.cpp, src/core/prakiva_ota.cpp

## 17. Component interfaces and inheritance
Actual C++ types / the public driver extension boundary.

![class-drivers](diagrams/17-class-drivers.svg)
### IComponent
Abstract base with configure(const ComponentConfiguration&), begin(), status(), optional asSensorDriver()/asActuatorDriver() queries and virtual destructor. configure has a default success implementation; begin/status are pure virtual. This is an interface boundary implemented as an abstract C++ class, not a separate runtime service.

### ISensorDriver
Publicly inherits IComponent, supplies the sensor query, defaults update() to no work and requires get(SensorValue&). update progresses conversion; get participates in acquisition publication. Successful get and measurement validity remain distinct.

### IActuatorDriver
Publicly inherits IComponent and requires get(NumericValue&)/set(const NumericValue&). update, retire and needsCommandRefresh have defaults. setState(bool) is a concrete convenience wrapper; setSafeState is virtual and concrete drivers can override it. Driver acceptance is not independent physical feedback.

### UML convention
A solid line with hollow triangle is actual C++ inheritance. Class compartments show selected public methods, with parameter detail shortened only in the figure. Diagrams omit boilerplate and private fields unless ownership/lifetime depends on them.

Sources: include/components/core/prakiva_component.h, include/components/core/prakiva_sensor_driver.h, include/components/core/prakiva_actuator_driver.h, include/components/drivers/prakiva_binary_actuator_driver.h, include/components/drivers/prakiva_pwm_actuator_driver.h

## 18. Concrete driver responsibilities
Hardware, cached values and action adapters share lifecycle contracts.

![class-adapters](diagrams/18-class-adapters.svg)
### GpioSensorDriver / ResourceSensorDriver
GpioSensorDriver implements generic digital/ADC input configured through product resources. ResourceSensorDriver is a logical sensor slot: begin marks it ready, but get returns an empty SensorValue for the image source layer to populate. It does not independently fetch endpoints or run Lua.

### BinaryActuatorDriver / PwmActuatorDriver
Both own local pin/output state, implement configure/begin/get/set and override safe-state/retirement behavior. Binary handles active-low and logical state; PWM holds configured range/frequency and physical output. Common dispatch normalization/scaling happens before concrete driver semantics.

### RemoteHttpActuatorDriver
The historical class name remains even when its bound endpoint uses BLE or MQTT. bindResource selects a ResourceManager endpoint ID. update/refresh track submitted versus accepted commands; setSafeState, retire and needsCommandRefresh support safe-first recovery and reassertion. It is not a separate HTTP-only policy engine.

### ProcedureActuatorDriver
Stores a procedure ID, starts/cancels through the shared runtime in set, and reports running state from get. It does not contain a second coroutine scheduler. Custom device drivers and simulators implement the same base contracts through selected product registration; their names and dependencies belong to the application product.

Sources: include/components/drivers/prakiva_gpio_sensor_driver.h, include/components/drivers/prakiva_resource_sensor_driver.h, include/components/drivers/prakiva_remote_http_actuator_driver.h, include/components/drivers/prakiva_procedure_actuator_driver.h, include/components/drivers/prakiva_driver_registration.h

## 19. Registries, configuration and resolution
Ownership is different from finding or borrowing an object.

![class-registry](diagrams/19-class-registry.svg)
### ComponentRegistry
Owns created IComponent instances; registerFactory registers a driver-type-to-function mapping, create constructs a unique component ID, find returns a borrowed pointer. beginComponent/beginAll initialize instances; getStatus and lastError expose outcomes. Copying is disabled. Factory capacity is 16 and instance capacity 32.

### ComponentConfiguration / ProductDefinition
ComponentConfiguration is a borrowed boot-time view with definition/resources/components plus resource(port) and gpio(port,direction,pin) lookup. Drivers copy retained settings. ProductDefinition owns the canonical JsonDocument whose strings/views support boot indexes; it is treated as immutable after startup.

### CapabilityResolver
initialize builds a maximum-64-channel index from ProductDefinition and ComponentRegistry. resolve(capabilityId,channelId) returns CapabilityChannelResolution with metadata, readiness and a borrowed component pointer. SupportedOnly and ComponentNotReady are not Operational. Private pointers are never serialized into app discovery.

### Composition notation
Filled diamond means ownership of member/lifetime state; a plain association means borrowed access. Multiplicities describe stored bounds in this implementation, not how many physical devices an arbitrary product must contain. Registry instances remain boot-owned; policy updates do not reconstruct them.

Sources: include/components/core/prakiva_component_registry.h, include/components/core/prakiva_component_configuration.h, include/product/prakiva_product_definition.h, include/product/prakiva_capability_resolver.h

## 20. Endpoint declarations and live state
Two collaborating classes separate declared resources from request/cache lifecycle.

![class-resources](diagrams/20-class-resources.svg)
### ResourceRegistry
Owns a PSRAM JsonDocument of declarations. initialize copies product entries; registerUserResources appends validated user entries atomically while preserving product data on failure. find/at return borrowed declaration views. productCount/userCount/isProductResource distinguish origin. This class does not initialize hardware or perform transport I/O.

### ResourceManager
begin binds boot-owned endpoint entries to declarations. acquisitionCycle admits eligible automatic OUT work. submitCommand returns admission/sequence; commandCompleted checks the matching completion. receive/admitIncoming handle IN requests; copyValues/readNumeric/appendStatus inspect caches without initiating I/O.

### Entry / Entries
Private nested Entry contains direction, borrowed declaration, per-entry mutex/task, cache JsonDocument, timestamps, sequences, pending arguments and counters. Entries is the PSRAM-owned fixed array wrapper. An IN entry has no dedicated OUT worker; the task field is optional.

### Debug and retirement contracts
pauseForDebug/resumeAfterDebug and explicit debug acquisition/request methods control admission barriers. retireIncoming compares saved declarations; invalidateBleConnection invalidates affected cache/delivery state. Entry state stays allocated for the boot lifetime, even when its declaration is retired.

Sources: include/product/prakiva_resource_registry.h, include/product/prakiva_resource_manager.h, src/product/prakiva_resource_manager.cpp

## 21. Scheduler and evaluator interfaces
A policy result is data; delivery follows a separate acceptance boundary.

![class-policies](diagrams/21-class-policies.svg)
### Scheduler
Owns up to 64 RuntimePolicy records, the policy JsonDocument, PolicyEvaluatorRegistry and PolicyRuntimeStateStore. init/reloadPolicies support startup/loading. preparePolicies, commitPreparedPolicies and discardPreparedPolicies form candidate activation. step evaluates cadence; preview produces a debug trace without normal physical dispatch.

### IPolicyEvaluator
Abstract policyType() identifies its registered policy. evaluate(policyData, context, previousState) const returns PolicyEvaluationResult. It receives read-only inputs and previous state; it does not own the scheduler state store or directly deliver a command.

### Result and context
PolicyEvaluationContext contains a SensorSnapshot reference, monotonic time and endpoint view. PolicyEvaluationResult distinguishes valid=false, hasOutcome=false and a valid numeric zero; it also supplies complete nextState. EvaluatorState carries version/size and a maximum 64-byte opaque payload.

### Registry and state ownership
PolicyEvaluatorRegistry stores borrowed const evaluator pointers, up to six; registered evaluators must outlive the registry use. PolicyRuntimeStateStore owns up to 64 keyed state entries. Scheduler treats evaluator bytes as opaque. Inline manual/resource/event/calendar paths also exist; do not imply every policy is an IPolicyEvaluator subclass.

Sources: include/scheduler/prakiva_scheduler.h, include/scheduler/prakiva_policy_evaluator.h, include/scheduler/prakiva_evaluator_registry.h, include/scheduler/prakiva_policy_state_store.h, src/scheduler/prakiva_scheduler.cpp

## 22. Curve evaluators and shared mathematics
Reusable interpolation does not own policy, history or calibration lifecycle.

![class-curves](diagrams/22-class-curves.svg)
### AnalogCurveEvaluator / BinaryCurveEvaluator
Both are final IPolicyEvaluator subclasses with policyType and const evaluate. They interpret validated curve data using the evaluation context. Binary control is a policy interpretation of a curve, not another GPIO driver. Returned evaluator state is subsequently managed by Scheduler.

### ThresholdRulesEvaluator
Implements the retained threshold_rules evaluator contract. Current app design emphasizes reusable EventRuntime threshold events and event_control policy; this existing class is documented as implementation, not promoted as the new configuration model.

### PrakivaCurveEngine / HermitePoint
PrakivaCurveEngine is a stateless static mathematical kernel: prepareTangents, interpolate and evaluate operate on caller-owned point/tangent arrays. HermitePoint contains x/y doubles. The kernel uses no heap allocation; callers supply boundaries/domains, whether for periodic actuator curves or bounded calibration.

### How to extend
A new evaluator must preserve context immutability, finite normalized outcomes and explicit state evolution. A new interpolation method should not silently change every consumer of the shared kernel. Validation and the installed policy catalogue must agree with accepted runtime data.

Sources: include/scheduler/prakiva_curve_evaluators.h, include/scheduler/prakiva_threshold_evaluator.h, include/core/prakiva_curve_engine.h, src/scheduler/prakiva_curve_evaluators.cpp

## 23. Acquisition and image data types
Most state lives in the service implementation, not inside the public service class.

![class-images](diagrams/23-class-images.svg)
### DataAcquisitionService
Public class exposes begin(ComponentRegistry&) and get(). The source module owns staging/current snapshots and native progress state. Avoid inventing a per-instance snapshot member in a class diagram: the service uses module-owned publication/storage and helper functions.

### SensorSnapshot / SensorSnapshotEntry
SensorSnapshot contains imageId, monotonicMilliseconds, SystemDateTimeValue, sensorCount and a fixed sensor-entry array. Each entry contains component ID, calibrated/raw SensorValue, read success, sample ID and monotonic freshness metadata. These are owned copies, not pointers into transient driver buffers.

### SensorValue / NumericValue
SensorValue carries NumericValue plus unit/timestamp/validity/status. NumericValue transports a typed numeric representation. A readable component can still return an invalid measurement. Type, transport availability and measurement usability are separate questions.

### Module interfaces
copySensorSnapshot and copySensorSnapshotEntry copy publication data; sensorSnapshotRevision supports cheap change detection. acquireDebugSensors fills caller-owned state without production publication/history/policies. ControlImageView is an owner-loop-only read-only borrow defined in prakiva_functions.h; it must not cross publication/configuration or task boundaries.

Sources: include/core/prakiva_data_acquisition.h, include/components/core/prakiva_component_types.h, include/scripting/prakiva_functions.h, src/core/prakiva_data_acquisition.cpp

## 24. Lua engine, host and return contracts
One sandbox engine supports value evaluation and bounded coroutine resumes.

![class-lua](diagrams/24-class-lua.svg)
### LuaFunctionEngine
Owns its VM, compiled references, budget accounting and optional procedure thread. Noncopyable. compile prepares a slot; beginImage resets the image budget; evaluate validates the declared ScriptField array into ScriptResult. heapBytes/peakBytes expose engine allocation. startProcedure/resumeProcedure/cancelProcedure provide cooperative procedure mode.

### ScriptHost
A callback aggregate passed by value to the engine. context is borrowed; read/now/resize and optional readError supply constrained host services. command/action callbacks are used in procedure mode. The host is not an unrestricted driver pointer exposed to Lua, and engine ownership does not imply ownership of context.

### ScriptField / ScriptValue / ScriptResult
ScriptField names a typed declared result. ScriptValue is a tagged object/scalar carrier with bounded text. ScriptResult carries valid/error, result array and duration. evaluate checks exact flat returns; the host and function runtime enforce dependency access and same-image inputs.

### ScriptBuiltin
Immutable catalogue entry holds collection/name/signature/description and optional C++ invoke callback. Discovery and the app reference use this catalogue. VM lifetime, host lifetime, declaration lifetime and one invocation result are distinct ownership scopes.

Sources: include/scripting/prakiva_lua_engine.h, src/scripting/prakiva_lua_engine.cpp, src/scripting/prakiva_functions.cpp

## 25. Native procedure and event contracts
Callbacks and inline runtime types are first-class extension surfaces too.

![class-native](diagrams/25-class-native.svg)
### NativeProcedureContext
Borrowed adapter for read/clock/set/invoke/stopping. It routes all access through runtime permissions and ownership. Do not retain JsonVariantConst views across resumes. It does not acquire sensors or allow direct driver writes. stopping supports cancellation-aware native progress.

### NativeProcedureEntry / NativeProcedureStep
Entry declares ID, POD stateBytes and reset/step/optional cancel function pointers. Step returns Complete, Wait(waitMs) or Failed(error). nativeProcedure<State,Step,Cancel> checks trivial state traits, alignment and a 1024-byte cap. Registration entries require static lifetime; invocation state is separate per run.

### EventRuntime
Owns declarations, state and stagedState JsonDocuments in PSRAM. It validates event kinds/references and evaluates cycle results with threshold rearm, schedule observation and incoming sequence state. It is implemented inline in prakiva_events.h; there is no event thread or consuming flag queue.

### Procedure runtime scope
The runtime is a module with private Slot/Runtime/target/host structures and public functions such as startProcedure, updateProcedures and cancelProcedure. Slots own Lua engines or native state, prepared images and channel claims. A resume refreshes its read image; local Lua variables remain ordinary captured values.

Sources: include/scripting/prakiva_native_procedure.h, include/scripting/prakiva_events.h, include/scripting/prakiva_procedures.h, src/scripting/prakiva_procedures.cpp

## 26. Modules that are not classes
Public C++ functions and protocol boundaries remain part of the architecture.

### Product and dispatch
initializeProductComponents binds resources and initializes instances. Product runtime functions prepare/commit configuration and expose resolved capabilities. dispatchActuatorCommand(const CapabilityChannelResolution&, const NumericValue&, uint32_t owner=0) is a free function: it checks readiness/ownership, normalizes/maps state commands and calls the concrete driver.

### Authentication and connectivity
submitAuthHash/authHashState/discardAuthHash are serialized-loop mailbox functions with worker-owned crypto. BLE and Wi-Fi expose module functions and use internal state/tasks; no public BleManager or AuthenticationService class should be invented to make the diagram appear object-oriented.

### Storage, OTA and debug
Configuration persistence, signed manifest verification, OTA transfer/health and debug workflow are module interfaces backed by private state. Their detailed sequence/state views remain in the earlier chapters. C++ private structs used to implement a worker are not interchangeable with stable product extension interfaces.

### Reference depth
Diagrams and descriptions emphasize public architecture and selected operations. Source headers remain the complete signature/default-argument reference. class-reference.md lists the described types, responsibilities and source locations; the PDF source manifest ties these descriptions to the recorded working-tree development baseline.

| Boundary | Primary contract |
| --- | --- |
| Product construction | ComponentConfiguration + registry / initializer functions |
| Physical action | dispatchActuatorCommand + IActuatorDriver |
| Read-only scripts | ScriptHost + LuaFunctionEngine |
| Native sequences | NativeProcedureContext / Entry / Step |
| Endpoint transport | ResourceManager admission / cache / completion |
| Owner tools | HTTP JSON operations; authenticated app routes |
Sources: include/product/prakiva_component_initializer.h, include/product/prakiva_actuator_dispatcher.h, include/core/prakiva_auth_worker.h, include/core/prakiva_ble.h, include/core/prakiva_ota.h

## 27. Boot constructs a runtime
Initialization establishes identity, storage, product topology and control services.

![boot](diagrams/27-boot.svg)
### Construction order
Startup establishes diagnostics and update health, restores clock services where available, loads the product and saved configuration, registers factories and initializes product runtime dependencies. Persisted user components and resources join the declared catalogue before boot-owned instances are finalized.

### Readiness is earned
Drivers must initialize to a known safe state before reporting ready. Product initialization failure is visible in boot diagnostics; it must not be treated as successful acquisition. Stored configuration validation and recovery precede relying on user declarations.

### Connectivity and identity
Wi-Fi setup and API/discovery attach to the same permanent device identity. BLE starts lazily when configured or requested, rather than being a mandatory cost for every deployment. Optional RTC support is a product hardware concern, while UTC and schedule services are platform concerns.

### After a reboot
RAM-only sessions, runtime caches and transient procedure invocations are recreated or invalidated. Saved declarations remain. Trial OTA images must satisfy startup health before becoming accepted. A reboot is therefore an explicit operational transition, not a routine acknowledgement for policy edits.

Sources: src/main.cpp, src/product/prakiva_product_runtime.cpp, src/product/prakiva_component_initializer.cpp, src/core/prakiva_config.cpp

## 28. The owner loop and its clocks
Control-cycle duration governs publication, not every activity in the system.

![cadence](diagrams/28-cadence.svg)
### Loop responsibilities
The loop services debug state; actuator and procedure progress; acquisition; history recording and flush; scheduler evaluation; BLE and Wi-Fi/API; network monitoring; deferred reboot; indicator; OTA health; and a short yield. During debugging, selected production stages are paused while communication and housekeeping remain available.

### Different cadences
The controller cycle is 1-60 seconds, default one. Native sensor update work is serviced at roughly 100 ms; each driver is read once for each acquisition cycle. Procedures advance between cycles. Calendar triggers are checked by the scheduler on loop iterations, while image-based policy evaluation is gated by completed image ID.

### OUT acquisition
Automatic OUT work gets one acquisition opportunity per completed control cycle, subject to configured intervals and flood control. Reading a cache from a function or sensor does not initiate a request. Results of asynchronous requests become available to a later coherent image.

### Elapsed time is not CPU time
A loop includes network waits, response sending, flash work and task yielding. The implementation is cooperative, not hard real-time. A rare long API request can raise the lifetime maximum without making the typical loop equally slow.

Sources: src/main.cpp, src/core/prakiva_data_acquisition.cpp, src/scheduler/prakiva_scheduler.cpp

## 29. Tasks, cores and ownership
Workers isolate expensive jobs; the owner loop remains the authority for control state.

![tasks](diagrams/29-tasks.svg)
### Application-created workers
Each OUT endpoint has an endpoint_out worker with an 8192-byte internal stack, priority 1, core 1. Authentication lazily creates one auth_crypto worker with a 4096-byte internal stack, priority 1, core 0. BLE lazily creates one ble_transport worker with an 8192-byte internal stack, priority 1, core 0.

### Framework tasks
The Arduino loop task has a configured 16 KiB stack. Wi-Fi, lwIP, NimBLE, timers and idle tasks are additionally supplied by the SDK and enabled services. The application worker count is not the total FreeRTOS task count. There is no task per function, event or Lua procedure.

### Control-state ownership
Workers receive bounded jobs and return results. The owner loop publishes endpoint caches and control images, evaluates policies and progresses procedure ownership. BLE callbacks copy bounded messages and signal disconnects; they do not run arbitrary Lua or directly execute actuator policy.

### Costs to keep visible
Enabling BLE has fixed stack/controller overhead as well as per-link costs. OUT endpoint stacks scale with declared OUT endpoints, even if their requests are infrequent. PSRAM relocation of data cannot move every radio allocation or task stack out of internal RAM.

Sources: src/main.cpp, src/product/prakiva_resource_manager.cpp, src/core/prakiva_auth_worker.cpp, src/transports/ble/prakiva_ble.cpp

## 30. Locks, borrows and publication
Synchronization protects small ownership boundaries, not a whole multi-second automation sequence.

### ControlImageView
This is an owner-loop-only read-only borrow of the published snapshot and endpoint/event views. Never retain it across acquisition or configuration commit and never pass it to another task. API responses and debug images use explicit copies where lifetime or isolation requires one.

### Resource locking
ResourceManager uses a gate for admission and debug barriers plus per-entry mutexes for cache and command state. Business fields and status are copied together. The snapshot mutex protects publication and copies; some owner operations can wait for it, so the implementation is not universally lock-free or nonblocking.

### Mailbox and radio boundaries
The authentication mailbox lock protects request/result exchange and is released during expensive crypto. BLE state and radio locks serialize bounded shared state and radio jobs. Disconnect notification uses a small internal atomic signal where callback constraints matter.

### Long actions use ownership
Procedure channel ownership persists across yields, but a mutex is not held for the duration of ctrl.wait. The dispatcher checks invocation ownership, including physical GPIO aliases. Native callbacks still have to be bounded: an execution budget cannot preempt arbitrary blocking C++ after entry.


Review rule: identify who owns the object, how long a borrowed view stays valid, and whether a call can block. Those three questions catch more concurrency defects than adding a broad mutex.

Sources: include/core/prakiva_data_acquisition.h, src/core/prakiva_data_acquisition.cpp, src/product/prakiva_resource_manager.cpp, include/scripting/prakiva_procedure_ownership.h, src/core/prakiva_auth_worker.cpp

## 31. Acquire, derive, publish
The image is coherent for evaluation without pretending all hardware sampled simultaneously.

![acquisition](diagrams/31-acquisition.svg)
### Native input stage
At the cycle boundary, the acquisition service reads each native driver once. Raw readings, success, sample identity and monotonic capture time are retained. Calibration produces the sensor-facing reading without destroying the raw input needed for inspection and calibration.

### Derived input stage
Endpoint caches are copied coherently. Functions and derived sensor sources are evaluated in dependency order against the image under construction. This avoids alternating between an old upstream sensor and a newly computed downstream value. No function requests a new hardware acquisition.

### Publication boundary
The completed image is published with a new image ID and publication revision. Scheduler and history can detect a new publication without copying all data on every loop. The runtime then admits eligible automatic OUT work; the eventual response belongs to a later image.

### Physical sample versus image time
SensorSnapshot carries an image timestamp and per-entry sample age metadata. Cached hardware conversions and remote responses can have different capture times inside one image. Coherent means a consistent evaluation view, not simultaneous physical measurement.

Sources: src/core/prakiva_data_acquisition.cpp, include/core/prakiva_data_acquisition.h, src/scripting/prakiva_functions.cpp

## 32. Quality, freshness and calibration
Invalid, old, busy and never received are different conditions.

### A reading has provenance
Snapshot entries contain component ID, calibrated reading, raw reading, readSucceeded, sampleId, sampleAtMs, freshnessLimitMs and freshnessKnown. Native sample identity advances when its timestamp/value changes or validity recovers; rereading an unchanged cached sample does not fabricate a new capture time.

### Age uses monotonic time
Native freshness allowance is max(15000, controllerCycleSeconds * 2000 + 4000) milliseconds. A value is usable when valid and either age is unknown, lifetime is disabled, or age is below the limit. Clock synchronization must not make a monotonic sample suddenly younger or older.

### Endpoint quality
A previously received business sample can remain usable while another request is queued or running. busy describes activity; valid describes usable cached data. received identifies whether business data has ever arrived in this runtime. stale is not identical to a transport failure, and a successful transport with malformed business fields does not create a valid sample.

### Calibration boundary
Sensor consumers use calibrated measurements. The local:<component> resource alias exposes the native raw reading where applicable. Calibration has a separate persisted model; display minimum and maximum describe visualization and do not silently convert raw transport data into an actuator command.

Sources: src/core/prakiva_data_acquisition.cpp, include/scripting/prakiva_process_image.h, src/core/prakiva_calibration_service.cpp, src/product/prakiva_resource_manager.cpp

## 33. Dependency order is explicit
Declared edges define what a function may read and what must be evaluated first.

![dag](diagrams/33-dag.svg)
### Producer before consumer
A hardware sensor can feed a volume function which feeds a custom display sensor and another function. Topological evaluation ensures those derived readings belong to the same image. Cycles and invalid references are configuration errors, not conditions to resolve by repeatedly running arbitrary scripts.

### Rooted evaluation
Current roots include sensor sources, actuator resource-value sources, event sources and IN endpoint response functions. Function dependencies recurse from those roots. An unreferenced definition may remain dormant; keeping it in the catalogue does not imply a dedicated periodic task.

### Declared dependencies are inputs
A sensor dependency names a sensor read by the function. It does not name a sensor that uses the function. A valid built-in sensor is not exempt from the declaration contract merely because its driver was compiled in. Missing, invalid or undeclared data is not silently treated as zero.

### Deletion and topology
Validation checks the proposed declaration graph rather than assuming every boot-resident object is still declared. A retired endpoint can remain allocated until reboot; that does not make it a valid new source. Graph views in the app visualize declared edges and allow positioning without changing object editing semantics.

Sources: src/scripting/prakiva_functions.cpp, include/scripting/prakiva_functions.h, src/product/prakiva_product_runtime.cpp

## 34. From a value to a channel command
Policy evaluation and delivery are separate stages.

![dispatch](diagrams/34-dispatch.svg)
### Channel-level policy
An actuator may expose multiple channels. Each channel has its own policy and destination. Curve, manual, resource-value and event control produce normalized command intent. The scheduler resolves operational channels and evaluates completed images once; unchanged desired values need not be delivered repeatedly.

### Normalization
Commands are finite floating values clamped to [0,1]. For binary channels zero is OFF and any positive normalized value is ON. Analog channels use the continuous normalized interval. The target adapter maps it to the declared destination range; the concrete driver applies physical quantization such as PWM duty.

### Typed direct following
A resource-following channel requires a float field. A bool or integer endpoint may be useful information, but a function should deliberately convert it to the float command semantics desired by the designer. Clipping protects bounds; it is not a substitute for checking validity and business status.

### Failure policy
Resource-value failure falls back to its configured safe value. Threshold evaluation retains hold/safe behavior and a monotonic grace interval where applicable. Failed delivery must not be recorded as accepted output. A refresh request or ownership release can force reassertion even if desired intent has not changed.

Sources: src/scheduler/prakiva_scheduler.cpp, include/product/prakiva_channel_contract.h, include/scheduler/prakiva_actuator_target.h, src/product/prakiva_actuator_dispatcher.cpp

## 35. Events make occurrences reusable
Events are observable objects, not miniature actuator policies.

![threshold](diagrams/35-threshold.svg)
### Threshold crossing
A threshold event retains condition/rearm state. It fires when a valid sampled condition crosses into the qualifying region; hysteresis establishes a distinct rearm boundary so noise near the threshold does not fire repeatedly. Two independently named events can drive flip and flop behavior across many consumers.

### Cycle visibility
Event flags describe the current completed control cycle. They remain visible throughout that image and clear for a later cycle unless triggered again. The controller does not reconstruct every threshold crossing that happened between acquisitions. Invalid source data must not invent a qualifying crossing.

### Event-driven channel state
event_control chooses a flip event and optional flop event with normalized values. A missing flop is legitimate for a one-sided trigger. If both fire in the same evaluation, flop takes precedence. Event state is read-only to consumers in this release; procedure-emitted custom events are not implemented.

### Hysteresis example
For a rising threshold at 2.5 with a lower rearm boundary of 2.3, the first qualifying transition fires. Remaining above 2.5 does not refire. Dropping to the rearm region permits the next rise to fire. The separate low event may have its own threshold and rearm region; the event itself does not command a channel.

Sources: include/scripting/prakiva_events.h, src/scheduler/prakiva_scheduler.cpp, docs/events.md

## 36. Schedules, Boolean tests and incoming calls
Different event kinds share a cycle result without sharing the same trigger semantics.

### Calendar rows
A schedule has 1-16 conditions in OR. Fields within a row are AND: minute is required; hour, weekday and day-of-month are optional. Weekday and day-of-month are mutually exclusive. Minute alone is hourly; hour plus minute is daily. Dates use the configured schedule offset.

### Month-end behavior
A day-of-month row can skip nonexistent dates or clamp to the final day of the month. Day 31 with clamp therefore works on February 28/29 as well as 30-day months. Gregorian leap years apply. Minute occurrence tracking avoids startup firing, catch-up bursts and replay after a backward clock adjustment.

### Function events
A function event selects a declared Boolean field. Every valid-true control cycle triggers the event; this kind has no automatic threshold edge/rearm behavior. A function that stays true intentionally creates repeated occurrences. False, unavailable or invalid results do not fire.

### IN and cycle events
An IN event references one IN endpoint. It reports admitted incoming activity at cycle resolution; it does not merge unrelated endpoints. Cycle-count events express every N controller cycles. These flags notify consumers; neither automatically operates hardware or makes the endpoint an actuator.

Sources: include/scripting/prakiva_events.h, docs/events.md, src/scheduler/prakiva_scheduler.cpp

## 37. A constrained Lua value engine
Scripts use the current process image, not an unrestricted operating system.

### Read-only namespaces
Functions read declared sensors, functions, resources and actuator state plus status and clock information. Missing, invalid or undeclared values fail evaluation. Zero and false are valid business values. Inputs are read-only; functions neither acquire data nor mutate actuator state.

### Named return contract
Return exactly the declared flat fields, using finite float, signed 32-bit int, bool or bounded string values. Missing or extra fields, nested values and metatables are rejected. Up to 16 functions, 16 fields per function and 4096 UTF-8 source bytes are supported; strings are limited to 128 bytes.

### Sandbox and budgets
The custom environment does not expose os, io, package, dynamic loading or arbitrary debug facilities. Each engine has a 128 KiB heap cap. Hooks run every 128 instructions: function work is bounded by 10,000 instructions / 10 ms and image work by 30,000 instructions / 30 ms. Allocation and deadline failure become invalid results.

### Extension model
Developers can add reviewed C++ builtins to the registered catalogue. This is not arbitrary invocation of any linked symbol. Canonical helpers use util and procedure actions use ctrl. Read-only aliases retained for stored scripts are implementation compatibility, not the preferred vocabulary for new code.


Illustrative function; input_sensor is a product/user-declared ID
return { value = sensors.input_sensor.value * 0.5 }
Declare input_sensor as a sensor dependency and value as a float return.
The source, conversion and units belong to the application model.

Sources: src/scripting/prakiva_lua_engine.cpp, src/scripting/prakiva_functions.cpp, include/scripting/prakiva_lua_engine.h

## 38. Helpers, clock and object status
Business values remain separate from the information needed to trust them.

### Mathematics and statistics
math supplies abs, min, max, pi, sqrt, floor, ceil, round, clamp, lerp, log and exp. stats supplies sum, mean, median and population stddev. util supplies random, map and inTimeWindow. Signatures and accepted argument shapes come from the builtin reference catalogue; scripts should not assume the complete standard Lua math library exists.

### Time in an image
Use clock.valid before depending on clock.unix or calendar fields. unix is UTC; year, month, day, hour, minute, second and weekday follow the configured schedule offset. Weekday is Monday=1 through Sunday=7. The clock is captured for image evaluation, not refreshed by each property access.

### Status is a first-class input
The status.endpoints namespace exposes received, valid, busy and state. Sensor and actuator validity remain in their own existing views; other status collections are not implemented. Use the editor reference for exact object fields. Do not infer validity from value != 0, or expect an IN endpoint to have business data before its first valid call.

### Random is not entropy policy
util.random is a bounded deterministic helper with an explicit seed interface. It is useful for test data and simulation, not cryptographic keys. math.randomseed(os.time()) is unavailable because os and the unrestricted standard random API are not part of the sandbox.

Sources: src/scripting/prakiva_lua_engine.cpp, include/scripting/prakiva_process_image.h, src/core/prakiva_data_acquisition.cpp

## 39. Procedures span cycles cooperatively
A waiting sequence keeps its invocation state without occupying the scheduler.

![procedure](diagrams/39-procedure.svg)
### One invocation model
Lua and native procedures share admission, ownership, timeout, status and cleanup. Procedures have no return-value schema and cannot be sensor sources. Start captures an input image, and each resume refreshes reads from the latest completed process image. Lua locals retain values already copied before a wait; namespace reads after the wait use the refreshed image.

### Admission and progress
An invocation must satisfy declared dependencies and channel availability. Starting an already running procedure is rejected instead of queued. At most four invocations run concurrently. OTA phase and pending reboot can block admission. Procedures advance from the owner loop in a round-robin service budget.

### Lua control API
ctrl.set commands a declared owned capability/channel. ctrl.wait yields for elapsed time. ctrl.invoke submits a declared OUT endpoint action with required arguments. ctrl.fail reports failure. A successful invoke submission means admission, not physical completion. A procedure returns no business values.

### Budgets and memory
A Lua resume gets 2048 instructions / 2 ms; overall procedure servicing uses a 6 ms budget. Native callbacks have an observed 2 ms budget checked after return, not preemption. Limits are eight user plus eight built-in procedures, 16 owned channels, four concurrent invocations and up to 24 dependencies/actions per declaration.

Sources: src/scripting/prakiva_procedures.cpp, include/scripting/prakiva_procedures.h, include/scripting/prakiva_native_procedure.h, src/scripting/prakiva_lua_engine.cpp

## 40. Ownership, completion and safe release
An actuator policy and a running procedure must not fight over a physical channel.

![ownership](diagrams/40-ownership.svg)
### Acquire before acting
Procedure admission claims declared channels through invocation ownership. Aliases that resolve to the same physical GPIO share an ownership key. Dispatcher checks apply to subsequent writes, so naming the same pin through another capability does not create an independent permission to overwrite it.

### Completion and cleanup
A successful procedure can apply its declared completion behavior. Failure, cancellation and timeout initiate safe cleanup. Ownership can remain held until the driver accepts cleanup and any native cancellation work completes. Remote unreachability means accepted delivery and actual physical safety cannot be assumed identical.

### Policy resumption
While owned, ordinary policy delivery is suppressed. After release, command refresh reasserts policy intent even when its numeric value is unchanged. A procedure-backed trigger destination exposes running/cleanup state through the same runtime instead of duplicating a special VirtualActuator execution engine.

### Native extension
A product native procedure keeps a small bounded POD state, up to 1024 bytes, in PSRAM. Lua slots instead prepare their engine and frozen image during configuration preparation. Declared but unused scripts therefore have some prepared-runtime memory cost; passive scheduling does not mean zero allocation.

Sources: include/scripting/prakiva_procedure_ownership.h, src/scripting/prakiva_procedures.cpp, src/product/prakiva_actuator_dispatcher.cpp, docs/native-procedures.md

## 41. Endpoints describe who initiates
IN and OUT are communication directions, not actuator and sensor categories.

![endpoints](diagrams/41-endpoints.svg)
### OUT
The controller initiates a request to another system. It may send arguments, receive typed business values, do both or receive no business values. A value-producing OUT endpoint can be a source. An action-only OUT endpoint can be a destination or procedure action, but not a meaningful data source.

### IN
An external client initiates a request to the controller. The route, transport and secret are declared locally. Valid incoming business data is cached and may be consumed by sensors, functions, events and policies. An optional response function supplies values from a completed image; the callback does not synchronously evaluate Lua.

### Common typed contract
Endpoint return fields use finite float, int64, bool or bounded string. Up to 16 business fields are supported. Exact field names and types matter: HTTP query value=true is not interchangeable with value=1 for a Boolean field. Fixed data, mapped values and caller arguments are validated before invocation.

### Separate data from delivery
An endpoint cache does not directly change a sensor or actuator. A consumer gives it those semantics. Request busy state and command acknowledgement are separate from cache validity. One endpoint can be observed by many consumers without causing multiple acquisitions per read.

Sources: src/product/prakiva_resource_manager.cpp, include/product/prakiva_endpoint_contract.h, docs/endpoints.md

## 42. OUT work, flood control and caches
Request admission is controlled independently from how often a consumer reads.

![out](diagrams/42-out.svg)
### Admission sequence
A scheduler or procedure submits an OUT action, or acquisition marks an automatic poll due. ResourceManager reserves eligible work subject to the global dispatch spacing and per-endpoint cooldown. A worker executes transport I/O. The result is validated and copied into the entry cache; later image publication makes it visible to evaluators.

### Timing rules
System OUT flood control defaults to five seconds; IN admission defaults to one second. Both allow 1-3600 seconds. An endpoint cooldown of zero uses the global floor. Poll interval zero disables automatic acquisition. Effective cooldown respects both the system floor and the endpoint setting.

### No hidden acquisition
A sensor reading the cache every controller cycle does not bypass cooldown. A function reading an endpoint cannot force network work. Automatic polling needs all invocation arguments available. Configured freshness zero disables expiry; otherwise monotonic age determines usability.

### Delivery semantics
There is bounded pending command state per entry, with sequence/generation tracking. Ordinary explicit action invocation is not an exactly-once protocol and does not promise automatic replay. Acknowledgement records business acceptance; a remote device may still lack independent physical feedback.

Sources: src/product/prakiva_resource_manager.cpp, src/product/prakiva_resource_manager.cpp, docs/endpoints.md

## 43. Incoming HTTP admission
A valid external call updates a cache; downstream control waits for normal evaluation.

### HTTP binding
IN routes are exposed on the controller HTTP port, normally 8080. X-Endpoint-Key carries the endpoint secret. GET supplies typed query fields; POST supplies JSON. The business body is bounded to 4096 bytes and must satisfy the declared scalar schema. Wrong types are rejected instead of coerced into actuator meaning.

### Admission gates
The handler checks route, transport, retirement, authentication, size, flood control and debug/OTA availability. Successful admission publishes a business sample and occurrence information. Rejected calls must not mutate the frozen debug image. Cache update and sensor/policy use are separate boundaries.

### Representative responses
401 indicates a wrong key, 410 a retired route, 413 an oversized payload, 423 debug pause and 429 flood control. 400 includes invalid business data. Endpoint HTTP statuses differ from the controller JSON API, which normally returns business errors inside a JSON envelope.

### Response function
The optional function is rooted in regular image evaluation. Incoming calls read the last available completed response result; they do not initiate another sensor acquisition or block while running arbitrary script logic. Initial unavailable results must be treated as unavailable, not fabricated success.


GET example (Ubuntu)
curl -i --get 'http://192.168.29.13:8080/command_input' \
  -H 'X-Endpoint-Key: replace-with-endpoint-key' --data-urlencode 'value=true'
Names and secrets are illustrative; the Boolean text must match the declared type.

Sources: src/core/prakiva_wifi.cpp, src/product/prakiva_resource_manager.cpp, docs/endpoints.md

## 44. BLE is another endpoint transport
A shared GATT contract lets Prakiva controllers and companion devices interoperate.

### Connections are independent objects
A saved connection holds peer identity/address and connection settings. OUT endpoints reference its stable ID plus a remote path and secret. Replacing a peer can preserve consumers and scheduling logic. IN endpoints expose the local service and advertise a discoverable Prakiva identity.

### GATT exchange
A request is a UTF-8 JSON object with v, id, path, key and data. A response echoes id and supplies code and data. One exchange is outstanding per link. Request writes and response reads are encrypted; a GATT write acknowledgement alone is not business success. The response ID and code must be checked.

### Limits and radio behavior
Messages are at most 512 UTF-8 bytes including envelope and key. ATT long reads/writes handle smaller MTUs; there is no custom application fragmentation. Two saved connections and a stack maximum of three links constrain topology. Scan/test are asynchronous radio jobs; the phone is not the BLE relay.

### Security boundary
LE Secure Connections plus endpoint secrets protect this custom profile. Just Works pairing does not provide authenticated initial MITM protection. Generic third-party binary GATT profiles and notifications are not implemented. Wi-Fi and BLE share a processor and radio resources; they are not isolated computers.

| Attribute | UUID |
| --- | --- |
| Service | b7150001-7d61-4a97-8b57-9e4d0ec67b10 |
| Encrypted request write | b7150002-7d61-4a97-8b57-9e4d0ec67b10 |
| Encrypted response read | b7150003-7d61-4a97-8b57-9e4d0ec67b10 |

Request: {"v":1,"id":42,"path":"/temperature","key":"...","data":{}}
Response: {"v":1,"id":42,"code":200,"data":{"temperature":24.5}}

Sources: src/transports/ble/prakiva_ble.cpp, include/core/prakiva_ble.h, docs/ble-endpoints.md

## 45. Recovery preserves current intent
Reconnect is not permission to replay every past action.

![recovery](diagrams/45-recovery.svg)
### State commands versus one-shot actions
A remote state-setting actuator is expected to accept idempotent commands. It maintains pending intent separately from accepted delivery. A disconnect or failed command invalidates acknowledgement. A one-shot procedure or OUT invocation does not inherit the same unlimited safe replay semantics.

### Safe first, then reassert
After a peer returns, the remote actuator path first re-establishes its safe state, then refreshes the current desired command. The policy need not change numerically to regain delivery. Safe retries respect spacing and endpoint flood control; this does not prove the remote physical device was safe while disconnected.

### Generation boundaries
Transport generation changes invalidate stale queued work and old completions. Reconnect backoff is 15 seconds, with actual connection work performed on demand. Owner-loop service applies results; callbacks cannot resurrect an obsolete configuration by publishing an old success.

### Retirement
Removed or rebound remote destinations are retired and kept safe through the old binding until reboot. A policy-only Apply preserves an unchanged IN route and its cache. Compare persisted endpoint declarations, excluding registry metadata, rather than retiring every route because some unrelated policy value changed.

Sources: src/components/drivers/prakiva_remote_http_actuator_driver.cpp, src/transports/ble/prakiva_ble.cpp, src/product/prakiva_product_runtime.cpp, docs/ble-endpoints.md

## 46. Discovery and the controller API
The permanent device ID is the identity; an IP address is only a location.

### Discovery
UDP port 4210 accepts PRAKIVA_DISCOVER_V1. The JSON response identifies type prakiva_discovery_response, protocol_version 0.1, a 32-hex device_id, http_port and wifi_status. HTTP health and the JSON API normally use port 8080. The app updates location without treating a home Wi-Fi address change as another controller.

### Envelope
POST /api/v1 accepts request_id, operation and protocol_version, plus session_token for owner operations. request_id is 1-64 characters. Success echoes correlation/version with status ok and data. Business failure uses status error and error containing code and message. Check the envelope, not just HTTP 200.

### Limits and special routes
The controller JSON request limit is 64 KiB with nesting limit 30. The persisted configuration limit is 48 KiB including record metadata. POST /api/v1/ota/upload is a separate multipart upload contract with session and offset headers; it is not a normal JSON operation.

### Client separation
ControllerStore keys adoption and local state by device ID. Draft, controller-saved configuration and active runtime are intentionally distinct. Capability discovery drives supported operations and editor constraints. The built-in HTTP API is plain HTTP, not TLS; session and endpoint secrets need a trusted network or a protected network path. Local operation is not transport encryption. App-generated reports add no firmware reporting work.


Request: {"request_id":"r1","operation":"get_configuration","protocol_version":"0.1","session_token":"..."}
Success: {"request_id":"r1","protocol_version":"0.1","status":"ok","data":{...}}
Failure: {"request_id":"r1","protocol_version":"0.1","status":"error","error":{"code":"...","message":"..."}}

Sources: src/core/prakiva_protocol.cpp, src/core/prakiva_wifi.cpp, ../prakiva_app/src/services/controller-store.ts

## 47. Authentication without blocking control
A mailbox moves routine password verification away from the main loop.

![auth](diagrams/47-auth.svg)
### Owner identity and credentials
The device has a persisted random 128-bit ID. Claiming establishes owner credentials; passwords are 8-64 UTF-8 bytes and reset PINs are ten-digit strings. PBKDF2-HMAC-SHA256 uses 100,000 rounds, a 16-byte salt and a 32-byte digest. Credentials and their epoch are persisted together.

### Asynchronous sign-in
authenticate_owner admits one job, returns authentication_pending with a 128-bit ticket and a suggested 250 ms poll interval. get_authentication_result retrieves completion. The lazy worker hashes in 128-round batches with task yields. Admission cooldown and a 60-second pending lifetime bound the mailbox.

### Session scope
A successful login creates a 32-byte random token encoded as 64 hex characters. The controller has one RAM-only active session token. Reboot invalidates it; a new login replaces it. Credential epoch checks prevent an old worker result being accepted after an owner/reset change.

### Phone biometrics
Biometrics unlock phone-local credentials; the ESP32 does not verify a fingerprint. The app retains valid per-controller sessions rather than prompting on every Home navigation or controller switch. Claim/reset/password-change administrative hashing paths remain synchronous; not all cryptographic work uses the sign-in worker.

Sources: src/core/prakiva_auth_worker.cpp, src/core/prakiva_config.cpp, src/core/prakiva_protocol.cpp, docs/authentication.md

## 48. Prepare, persist, then activate
A reviewable dry run and an optimistic revision guard serve different purposes.

![apply](diagrams/48-apply.svg)
### Prepare is nonmutating
prepare_configuration normalizes the candidate, validates references and budgets, prepares runtime structures where applicable, then discards prepared work. It returns normalized configuration, base_revision, reboot_required and byte limits. It does not reserve a transaction or guarantee a later Apply against a changed base.

### Apply revalidates
set_configuration requires expected_revision matching the current saved revision. A mismatch returns CONFIGURATION_CONFLICT. The controller repeats validation/preparation, checks timestamp and record budget, and rejects unsafe conditions such as a running procedure before committing the candidate.

### Durability before activation
A temporary record is streamed, flushed and read back. The old active file becomes backup; the temporary becomes active and is verified. Only a verified durable commit advances the saved revision. Runtime preparation is then committed for live changes or deferred behind reboot for structural changes.

### Acknowledgement semantics
The response distinguishes saved configuration_revision from active_configuration_revision, activation_state and reboot_required. No automatic reboot is needed to make the acknowledgement disappear. If response delivery is lost, read back revisions; do not assume an HTTP error proves the write never happened.

Sources: src/core/prakiva_config.cpp, src/product/prakiva_product_runtime.cpp, ../prakiva_app/src/services/configuration-apply.ts

## 49. Saved is not always active
Topology remains boot-owned; policy changes can be live.

![activation](diagrams/49-activation.svg)
### Live candidates
When topology is unchanged, prepared function, procedure, event and scheduler state can be installed as one runtime change. Unchanged event configuration preserves relevant state. A change in a curve value should not recreate transport instances or invalidate unrelated incoming endpoint caches.

### Structural candidates
User component/resource topology and BLE connection changes can require reboot. The new declaration is saved, but the existing registry continues coherently until explicit restart. Removed or materially changed IN routes are retired immediately to avoid accepting traffic under obsolete declarations.

### Failure after saving
Durable persistence and runtime activation are separate operations. A post-save activation error can exist; the architecture does not claim a single atomic transaction spanning the filesystem and all physical drivers. Read saved and active revisions to determine the state and surface the required recovery.

### No compatibility promise from the app
The current app can use the current model directly. Firmware still contains selected legacy readers, threshold policy support and rejected obsolete operation names. These are implementation remnants, not a second recommended schema or a guarantee of future backwards compatibility.

Sources: src/product/prakiva_product_runtime.cpp, src/core/prakiva_config.cpp, src/scheduler/prakiva_scheduler.cpp, src/core/prakiva_protocol.cpp

## 50. Storage is a set of distinct budgets
Files, settings and executable image slots are not interchangeable free space.

### LittleFS
The filesystem stores the configuration record, calibration, sensor history, alerts and last-boot information. Configuration writes use temporary and backup files. Startup can recover a valid backup if active data is invalid. A read failure must not silently format away the user model.

### NVS
Device identity, owner credentials, Wi-Fi and system settings use persistent key/value storage. NVS diagnostics count entries and namespaces; free entries do not directly translate into free bytes because storage overhead and variable-size values matter.

### Reference target layout
For the tagged 16 MiB ESP32-S3 build, the selected partition table has two 6.25 MiB application slots, a 3.375 MiB filesystem, 20 KiB NVS, 8 KiB OTA metadata and a 64 KiB core-dump partition. The filesystem partition label is spiffs even though the selected filesystem is LittleFS. These capacities describe that build configuration, not a fixed storage allocation required for every product.

### Interpretation
Application slot capacity minus image length is update headroom, not writable file storage. The bootloader and partition-table region is not advertised as user storage. Configuration has its own 48 KiB record ceiling even when LittleFS has ample free space.

| Partition | Offset | Capacity |
| --- | --- | --- |
| nvs | 0x9000 | 20 KiB |
| otadata | 0xE000 | 8 KiB |
| app0 | 0x10000 | 6.25 MiB |
| app1 | 0x650000 | 6.25 MiB |
| spiffs / LittleFS | 0xC90000 | 3.375 MiB |
| coredump | 0xFF0000 | 64 KiB |
Sources: platformio.ini, src/core/prakiva_config.cpp, src/core/prakiva_system_diagnostics.cpp

## 51. Time, calibration and retained history
Measurement processing remains independent from its presentation.

### UTC and scheduling
UTC is the system clock; schedule offset is -720 to +720 minutes. An optional product-declared RTC can restore time; the platform clock service supports the declared hardware. Phone and NTP synchronization are supported; NTP has a bounded 15-second timeout. A controller without a retained RTC needs a valid time source after power loss for calendar behavior.

### Calibration
Raw samples are retained alongside calibrated values. Calibration supports up to 16 sensors and 16 user points per sensor. A custom sensor display range and unit do not themselves define a calibration transform. The calibration document is persisted separately from ordinary history samples.

### History model
Product history policy selects aggregation window and retention. The implementation supports up to 288 rows and registry-sized sensor columns; the aggregation window and retained row count are selected by product policy. History tracks stable sensor IDs through topology changes, preserving retained columns and leaving gaps where values are absent.

### Performance boundary
record avoids repeated full image copies when publication has not changed, while preserving held-sample behavior at window boundaries. Flush still performs filesystem work from the owner loop. History is bounded operational context, not an unbounded high-frequency data lake or immutable audit trail.

Sources: src/core/prakiva_time.cpp, src/core/prakiva_calibration_service.cpp, src/core/prakiva_history.cpp, docs/product-definition.md

## 52. Trust begins with the first USB image
The trusted public key is compiled into each product firmware.

![trust](diagrams/52-trust.svg)
### Identity ownership
firmware_identity.json owns platform version/build and hardware family. products/<name>/release.json owns product_version and release_sequence. product.json owns product ID and hardware revision. ota_public.pem is the selected product public EC P-256 key. The matching private key stays outside the firmware, app and repository.

### Initial installation
A USB flash installs firmware containing its public key; there is no separate NVS key-provisioning step. Later USB development uploads embed the selected key again. Existing controllers do not change trust merely because a repository file was renamed or another product was built.

### Signing contract
The package contains the exact manifest string and a hex-encoded DER ECDSA signature over SHA-256 of those bytes. Manifest version 1 includes product and hardware identity, platform/product versions, release_sequence, size_bytes and image sha256. The staged binary identity must match the signed declaration.

### No certificate expiry
This is a public/private key pair, not an X.509 certificate chain. There is no certificate-expiry clock. Losing the private key can prevent signing future updates. Deliberate rotation uses an image signed by the old trusted key which embeds the new public key for subsequent releases.

Sources: products/RELEASING.md, products/prakiva_sign_release.py, src/core/prakiva_ota_security.cpp, include/core/prakiva_firmware_identity.h

## 53. Transfer, stage, activate, verify
An uploaded image is not automatically a committed boot target.

![ota](diagrams/53-ota.svg)
### Authenticated transfer
begin_ota validates the signed manifest, product/hardware compatibility and a strictly increasing sequence. Upload uses contiguous offsets with owner-session authentication, an expected size, partition bounds and SHA-256 verification. Chunk size is at most 16 KiB; receive timeout is 60 seconds.

### Staging and commit
finish_ota verifies the complete image and embedded identity, leaving it staged. Staging times out after 300 seconds. commit_ota selects the update partition and schedules reboot after acknowledgement. Transfer and trial phases impose distinct administrative and external-actuation interlocks.

### Trial health
A pending-verification boot arms a 120-second trial watchdog. Successful startup and a healthy observation interval of 30 seconds allow mark-valid/cancel-rollback. Failure requests rollback. Actual bootloader rollback configuration and hardware acceptance remain essential to establish that fallback works on a deployed board.

### Sequence and scope
Sequence is a positive 32-bit ordering value and must exceed the running image; version strings do not order releases. Each product selects its release sequence and public trust key; shared platform code does not imply shared signing identity. This application OTA mechanism is not ESP32 Secure Boot and does not restrict a person with USB access.

Sources: src/core/prakiva_ota.cpp, src/core/prakiva_ota_security.cpp, src/core/prakiva_ota.cpp, products/RELEASING.md

## 54. Use PSRAM deliberately
Move bulk state, not every allocation that happens to be large.

### Good PSRAM candidates
Canonical JSON documents, snapshots, derived evaluation state, debug copies, history buffers and suitable Lua/native procedure state use PSRAM-aware allocation. Large buffers are bounded and allocated for a specific lifetime. Shared canonical views reduce repeated document copies.

### Internal RAM remains essential
FreeRTOS stacks, radio/controller and NPL allocations and hardware-sensitive memory remain internal where required. OTA chunk buffers are bounded and active only during upload. Moving all malloc calls or all stacks to PSRAM is not the implemented policy and would ignore access constraints.

### NimBLE host allocation
custom_ble_host_psram selects a supported per-source host allocator override through configure_ble_memory.py and a generated shim. The SDK INTERNAL choice must be undefined rather than assigned zero. Startup probes the effective allocator and rejects BLE admission if requested PSRAM placement is ineffective.

### Measure the same system
BLE initialization and link count change heap substantially. Compare the same product, active services, connections and uptime. Track free internal RAM, minimum free and largest contiguous block, not just PSRAM remaining. Static linker RAM and runtime free heap answer different questions.

Sources: include/core/prakiva_psram_allocator.h, scripts/configure_ble_memory.py, src/transports/ble/prakiva_ble.cpp, docs/memory.md, docs/ble-endpoints.md

## 55. Explain behavior without logging secrets
Timing, retained events and compile-time logging answer different operational questions.

### Diagnostics
System diagnostics expose internal RAM/PSRAM, storage, uptime/reset/stack information, loop and control timing, worker state and networking. Lifetime count/average/maximum and the latest completed iteration are different statistics. Nested HTTP/API/hash timings overlap and must not be added together.

### Slow-loop attribution
The 100 ms slow-loop threshold is diagnostic, not a control-cycle limit. The report captures the slowest stage and optional Wi-Fi/HTTP breakdown. A diagnostics request sees previously completed loops; its own duration is available only after the request finishes and a later snapshot is read.

### Retained records
Alerts are bounded to 100 retained entries with dropped-oldest accounting. The last boot log keeps up to 32 entries. History and app reports provide additional context, but none promises a full transaction audit. Repeated hardware faults should use bounded failure/recovery logging rather than flooding every loop.

### Developer logging
PRAKIVA_LOG_LEVEL is selected at compile time, including the developer profile. Startup and error vocabulary should remain meaningful with debug verbosity disabled. Operation labels come from a fixed catalogue; request bodies, passwords, tokens and endpoint keys must not leak into timing traces.

Sources: src/core/prakiva_system_diagnostics.cpp, include/core/prakiva_log.h, src/core/prakiva_alerts.cpp, docs/performance-tuning.md, docs/logging.md

## 56. Freeze inputs, then reason forward
The debug workflow follows the user’s linear reasoning rather than normal automatic scheduling.

![debug](diagrams/56-debug.svg)
### Enter deliberately
Entry requires a completed normal image and quiescent conditions: no conflicting procedure, OUT work, OTA or pending structural activation. A gate prevents new automatic transport work. The RGB indicator changes mode. Existing physical outputs hold; entry is not an automatic emergency shutdown.

### Four phases
1 Capture an input image. 2 Inspect/override and recompute derived inputs. 3 Evaluate policies against that prepared image. 4 Inspect channel inputs, decisions and resulting shadow outputs. Recomputing inputs does not secretly apply actuator commands. Evaluating policies does not silently rerun the functions again.

### Isolation
Debug state uses separate PSRAM baseline/working images, overrides and shadow event/policy state. Production acquisition, actuator/procedure progress, history recording and scheduler steps are paused. Communication, discovery, diagnostics and housekeeping continue. IN requests return debug-paused status without changing cache data.

### Real effects are explicit
A manual OUT fetch can perform a real external request, subject to arguments and cooldown, and update the debug input view. Ordinary policy evaluation uses physical_dispatch=false and cannot start procedures or write physical outputs. The UI must clearly distinguish these two kinds of action.

Sources: src/core/prakiva_debug.cpp, src/main.cpp, docs/debugger.md

## 57. Revisions prevent misleading traces
A frozen image is useful only if the displayed result identifies which inputs produced it.

### Invalidation
Editing an upstream value invalidates downstream prepared inputs and control results. Recompute the dependency chain from the frozen base without reacquiring unrelated hardware. Old results may remain visible as outdated, not represented as newly evaluated truth. Event overrides can be changed without destroying already prepared value inputs.

### Inspection is separate
Isolated function inspection evaluates a temporary view and does not publish overrides into production. Input preparation computes functions and derived sensors. Policy evaluation consumes the exact prepared revision. This separation prevents a selected object from unexpectedly advancing the complete system.

### Lease and exit
A five-minute lease is renewed by active visible debug heartbeats; reading status alone does not renew it. Exit or expiry drains the worker barrier and resumes through a fresh normal acquisition. Calendar state is reset without replaying every missed occurrence. Overrides and shadow state are volatile, not stored configuration.

### Boundary of simulation
The debugger explains black-box inputs and outputs; it is not a cycle-accurate ESP32 simulator or a physical plant model. Native drivers still run on actual hardware for explicit acquisition. External side effects from a deliberate OUT action cannot be undone merely by leaving debug mode.

Sources: src/core/prakiva_debug.cpp, docs/debugger.md, src/product/prakiva_resource_manager.cpp

## 58. Recover at the owning boundary
A fault should invalidate the affected capability before it becomes a platform-wide ambiguity.

### Hardware and script faults
An invalid sensor reading must propagate quality instead of a fabricated zero. A script error becomes an invalid result with an explanation. A trusted native driver must bound its own blocking; Lua instruction hooks cannot rescue a C++ driver that never returns.

### Connectivity faults
A failed OUT request need not destroy a still-fresh older cache, but command acknowledgement must be revoked when delivery is no longer trusted. Wrong IN secrets and malformed business data are rejected before publication. A disconnected physical actuator cannot be declared safe solely because the local desired value is safe.

### Configuration faults
Validation uses the proposed graph, rejects broken references and guards revisions. Flash recovery protects the last valid record where possible. Saved-but-not-active state is explicit. Reboot is a separate action for boot topology, rather than a hidden side effect that prevents the app receiving acknowledgement.

### Watchdog lessons
A stable low average loop does not eliminate a rare blocking path. Stage timing distinguishes acquisition from network/API delays and task yields. Routine password verification was moved to its own worker; remaining synchronous file/network/native work remains a performance boundary worth measuring.

| Fault | Architectural response |
| --- | --- |
| Invalid or stale source | Quality propagation / configured safe or hold behavior |
| Procedure busy | Reject duplicate start; no hidden replay queue |
| Lost Apply response | Read saved and active revisions |
| BLE peer restarts | Invalidate delivery; safe then reassert intent |
| Power loss during config write | Validate active; recover backup when available |
| Bad OTA image | Reject before commit / trial rollback path |
Sources: src/core/prakiva_data_acquisition.cpp, src/product/prakiva_resource_manager.cpp, src/core/prakiva_config.cpp, src/core/prakiva_auth_worker.cpp

## 59. Why the boundaries matter
The implementation favors explicit state and bounded extensibility on a small controller.

### Single control owner
A coherent owner loop avoids running policy code concurrently against partially changing sensor data. Workers isolate expensive transport and authentication work. The tradeoff is that synchronous owner work can still delay all cooperative stages; adding threads indiscriminately would exchange that for harder state races.

### Declared graph and boot registry
References make validation and deterministic derived evaluation possible. Stable boot instances simplify borrowed lifetimes and hardware ownership. The tradeoff is a reboot for structural changes. A safe runtime reload needs a distinct lifecycle design, not deletion of the reboot flag.

### One function / one purpose
A function instance contains its constants and returns named fields. Procedures are separately owned actions. Events are reusable occurrences. These distinctions avoid generic mutable scripts becoming a second scheduler with uncontrolled access to drivers.

### Current extension boundaries
Native MQTT is an optional provider. I2C endpoint transport is not implemented. A gateway can translate external protocols without changing the controller core. A separate lean deployment firmware profile remains a future design, not an existing access-control guarantee. Existing board I2C support for RTC is not an I2C endpoint protocol.

Sources: src/main.cpp, src/scripting/prakiva_functions.cpp, src/scripting/prakiva_procedures.cpp, platformio.ini

## 60. Capacity and budget catalogue
These are implementation ceilings; a useful product budget is usually lower.

### Combined limits
Per-kind ceilings are not additive promises. Registry slots, internal stack memory, PSRAM, script budgets, configuration bytes and transport payload all constrain the final model. For example, eight OUT endpoints imply eight transport worker stacks as well as registry entries.

### Guard against accidental expansion
Changing a constant requires reviewing validators, discovery metadata, app controls, persisted record limits and runtime allocation together. Increased script counts do not automatically increase the image instruction budget or make the owner loop faster.

| Area | Current ceiling / budget |
| --- | --- |
| Component registry | 16 factories / 32 components |
| Resource registry | 32 entries overall |
| User extensions | 8 endpoints; 8 sensors; 8 actuators |
| Snapshot / policies | 32 sensor entries / 64 active policies |
| Functions | 16; 16 fields; 4096-byte source; 128-byte strings |
| Lua engine | 128 KiB heap; 10 ms function / 30 ms image |
| Procedures | 8 user + 8 built-in; 4 running; 16 owned channels |
| Procedure duration | 1 to 86,400,000 ms per declared maximum |
| Procedure service | 6 ms loop budget; 2 ms / 2048 instructions per Lua resume |
| BLE | 2 saved connections; 3 stack links; 512-byte message |
| HTTP JSON / IN body | 64 KiB API request / 4096-byte endpoint business body |
| Configuration | 48 KiB persisted record including metadata |
| Retained data | 288 history rows; 100 alerts; 32 boot entries |
Sources: include/scripting/prakiva_functions.h, include/scripting/prakiva_procedures.h, src/product/prakiva_resource_manager.cpp, include/core/prakiva_data_acquisition.h, src/core/prakiva_protocol.cpp

## 61. API operation map
Forty operations are advertised unconditionally in the core catalogue; other feature routes are conditional.

### Inspect and model
get_capabilities, get_capability, get_resources, get_resource, get_functions, get_procedures, get_events and get_actuator_execution_state expose model and runtime views. get_configuration reads the saved document. prepare_configuration and set_configuration are the reviewed write path.

### Operate
invoke_resource submits an endpoint action; invoke_actuator uses the actuator dispatch path. start_procedure and cancel_procedure use procedure admission/ownership. set_capability edits supported capability state. Their successful admission is not a blanket physical completion guarantee.

### Observe and maintain
get_system_diagnostics, get_alerts, get_last_boot_log and acknowledge_alerts support inspection. get_system_timing/set_system_timing and get_network_monitor/set_network_monitor manage platform settings. get_sensor_history and calibration get/set/clear are separate bounded services.

### Time, ownership and update
get_timestamp, get_time_status, sync_time_phone and sync_time_ntp manage time. change_owner_password, factory_reset_controller and get_authentication_result serve ownership. get_ota_status, begin_ota, finish_ota, commit_ota and abort_ota serve OTA. Claim, authentication, Wi-Fi, BLE and debug entry points have additional dispatch/admission branches; this map is not a substitute for capability discovery.

Sources: src/core/prakiva_protocol.cpp, src/core/prakiva_wifi.cpp

## 62. Source navigation / runtime
The shortest route from a diagram to its implementation.

### Execution and images
src/main.cpp owns boot and loop order. src/core/prakiva_data_acquisition.cpp owns native/derived image construction, publication and cache projection. include/core/prakiva_data_acquisition.h defines snapshot/view contracts. src/scheduler/prakiva_scheduler.cpp owns policy cadence and dispatch decisions.

### Products and drivers
src/product/prakiva_product_runtime.cpp coordinates configuration preparation/activation and retirement. prakiva_component_initializer.cpp constructs the product. src/components/core/prakiva_component_registry.cpp owns factories and instances. src/product/prakiva_actuator_dispatcher.cpp is the common channel dispatch boundary.

### Scripting and events
src/scripting/prakiva_lua_engine.cpp implements sandbox, builtins and hooks. prakiva_functions.cpp builds rooted evaluation. prakiva_procedures.cpp owns invocation progress and cleanup. include/scripting/prakiva_procedure_ownership.h handles claims/aliases. EventRuntime is implemented inline in include/scripting/prakiva_events.h; it is not an event task.

### Connectivity
src/product/prakiva_resource_manager.cpp owns endpoint admission, workers and caches. src/transports/ble/prakiva_ble.cpp owns BLE state, radio jobs and service publication. src/core/prakiva_wifi.cpp owns HTTP and discovery. src/core/prakiva_protocol.cpp owns JSON API operation dispatch.

Sources: src/main.cpp, src/product/prakiva_product_runtime.cpp, src/scripting/prakiva_procedures.cpp, include/scripting/prakiva_events.h

## 63. Source navigation / integration
Storage, security, app clients and reproducible document evidence.

### Persistence and release
src/core/prakiva_config.cpp owns saved revision and durable records. prakiva_auth_worker.cpp owns asynchronous verification. prakiva_ota.cpp, prakiva_ota_security.cpp and prakiva_ota.cpp separate transfer, signed trust and trial health. products/RELEASING.md is the step-by-step product key/release guide.

### Observation and debug
src/core/prakiva_system_diagnostics.cpp, prakiva_alerts.cpp, prakiva_history.cpp and prakiva_calibration_service.cpp own their respective bounded records. src/core/prakiva_debug.cpp owns debug isolation, revisions and lease. docs/debugger.md and docs/ble-endpoints.md explain associated operational contracts.

### App-facing implementation
The app uses React, Ionic/Capacitor and TypeScript. App routes compose page workflows; services hold protocol, controller identity and configuration preparation. Inspect the current app services rather than reusing a historical JSON projection. Reporting assets/fonts are reused here to keep the document visually aligned with the product.

### Rebuild and audit
build_architecture.py contains the editable page content and native vector diagrams. content.md exports the prose. diagrams/*.svg are individual editable vector figures. source-baseline.json records tag commits and cited file hashes. validate_architecture.py renders every page, checks text bounds and creates validation.json and a contact-sheet overview.

Sources: src/core/prakiva_config.cpp, src/core/prakiva_ota.cpp, src/core/prakiva_debug.cpp, ../prakiva_app/src/App.tsx

## 64. A shared vocabulary
Use the same words in code reviews, product definitions and app discussions.

### Image / sample
An image is one coherent published evaluation view. A sample is one producer measurement with its own validity and capture time. Reusing a cached sample does not make it a new physical acquisition.

### Declaration / runtime
A declaration describes intended objects and connections. Runtime instances are the currently initialized implementation. Saved revision and active revision can differ until explicit reboot activates topology.

### Source / destination
A source provides typed business values. A destination accepts action intent. IN/OUT name who initiates communication; either may exchange data in both directions. An action-only endpoint cannot become a value source by relabelling it.

### Function / event / procedure
A function is read-only derived data. An event is a reusable occurrence in a cycle. A procedure is a cooperative action invocation with ownership and cleanup. None needs to be consumed merely because it exists in the catalogue.

### Accepted / applied / observed
Accepted means a driver or remote endpoint admitted an operation. Applied is the intended delivery result. Observed requires actual feedback where available. A successful API response is not independent evidence that a relay physically moved.

### Version / identity / sequence
Platform and product versions describe a release. Device ID identifies a controller independently of network address. Product/hardware identity constrains OTA compatibility. Release sequence orders signed updates; it is not inferred from a version string.


Prakiva 0.1.0 / architecture reference
Local control. Coherent data. Explicit ownership. Extensible products.
Revised 17 December 2026, Asia/Kolkata.

Sources: src/core/prakiva_device.cpp, src/core/prakiva_ota_security.cpp, include/scripting/prakiva_process_image.h

## 65. Selectable transport providers
Core automation stays independent of protocol implementation.

### Build ceiling
build.json selects BLE and MQTT independently. HTTP management and RTC/time remain core. The transport catalogue owns protocol IDs, connection configuration keys, source units, libraries, pure validators and provider symbols. Disabled providers retain rejection metadata, while implementation source and linked symbols are excluded.

### EndpointTransportContract
A static descriptor identifies compiled protocols, namespaced connectivity operations and pure endpoint/configuration validators. validateCompiledEndpointTransports rejects configurations above the image ceiling before runtime initialization. A mismatch enters owner-accessible Recovery Mode rather than partially running automation.

### EndpointTransportProvider
The static runtime descriptor supplies begin, service, exchange, operation and capabilities hooks. exchange runs on an OUT worker; service belongs to the owner loop. Protocol-specific settings and network callbacks stay inside the provider; there is no MQTT policy evaluator or MQTT Lua namespace.

### Connection ownership
BLE peer IDs and MQTT broker IDs are reusable connection references. Structural changes are saved and separately rebooted. ResourceManager keeps admission, cooldowns, generations, cache validation and command completion shared.

| Contract | Owner |
| --- | --- |
| Compiled provider ceiling | src/transports/catalog.json + build.json |
| Pure declaration validation | EndpointTransportContract |
| Runtime hooks | EndpointTransportProvider |
| Incoming publication | ResourceManager.receiveEntry / admitEntry |
| Business processing | Completed process image + scheduler |
Sources: include/transports/prakiva_transport_contract.h, include/transports/prakiva_endpoint_transport.h, src/transports/catalog.json, docs/endpoint-transports.md

## 66. MQTT is cached input and explicit output
A broker integration does not move automation out of the controller.

### Subscribe into an IN cache
An exact topic and broker ID select one IN endpoint. The client subscribes using MQTT 3.1.1 / QoS 0. A bounded callback copies bytes; owner service validates typed scalar fields and calls receiveTransport by endpoint ID. The same flood, retirement, debug and OTA gates protect publication. Sensors/functions remain passive readers.

### Publish from OUT intent
An OUT endpoint publishes its supplied/configured JSON arguments from an existing endpoint worker. It has no business returns, automatic acquisition or implicit request/reply. The successful local send is distinct from broker delivery and physical actuation. A separate IN endpoint can provide feedback.

### Retained and disconnected data
Retained IN is opt-in; freshness begins at receipt, not original measurement. Retained OUT is opt-in and should represent state, not one-shot commands. Broker loss invalidates matching IN caches and OUT acknowledgements. Connection generations reject stale inboxes/completions; QoS 0 commands are not saved for offline replay.

### Local or protected integration
The broker may run on the LAN without internet. Optional TLS requires a trusted CA and hostname validation; credentials and topic ACLs control access. Plain TCP is unencrypted. Certificate validity depends on a valid controller clock.

| Current limit | Value |
| --- | --- |
| Broker connections | 2 maximum |
| Payload / topic | 1024 / 128 UTF-8 bytes |
| Delivery | QoS 0; no offline command replay |
| Topics | Exact; no wildcards |
| Network task | One per configured broker, 6144-byte stack |
| TLS | Trusted CA PEM, hostname verification |
Sources: docs/mqtt-endpoints.md, src/transports/mqtt/prakiva_mqtt_contract.cpp, src/transports/mqtt/prakiva_mqtt_provider.cpp, src/product/prakiva_resource_manager.cpp

## 67. Assistance from creation to inspection
The app explains declarations without becoming a second control runtime.

### Guided creation
Quick-start workflows prepare ordinary sensors, endpoints, functions, events and policies using the current catalogue. Local drafts remain distinct from controller-saved and active declarations. No wizard bypasses Apply validation or creates new hidden runtime concepts.

### Scripting assistance
Lua completion/highlighting and reference hints use declared controller IDs and allowed operations. Static assistance is not proof of program correctness. Function tests remain isolated from the prepared control image; procedures require explicit action/channel permissions.

### Guided debug inspection
Capture, prepare inputs, evaluate policies and inspect results remain four explicit stages. The inspector separates declared inputs from recorded reads, follows dependency boundaries and compares only compatible command previews. No navigation action runs a procedure or silently dispatches an endpoint.

### Hardware schematic and cache
The fourth dashboard view projects active discovery/resources into labelled capsules, service buses and detached network endpoints. Display names come from controller-saved presentation; pin positions are schematic. A memory-only per-dashboard cache avoids definition reads when switching views. Apply/reconnect/session changes or explicit Refresh reload it.

Sources: ../prakiva_app/docs/quick-start.md, ../prakiva_app/docs/scripting-assistance.md, ../prakiva_app/docs/debugger.md, ../prakiva_app/docs/hardware-view.md, ../prakiva_app/src/components/controller-dashboard/HardwareView.tsx, ../prakiva_app/src/services/debug-inspection.ts
