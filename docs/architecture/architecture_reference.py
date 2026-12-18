"""Source-backed UML views and class/interface reference for the architecture book."""
from reportlab.graphics.shapes import Drawing,Rect,String,Line,Polygon,Circle,Ellipse
from reportlab.lib.colors import HexColor
from reportlab.pdfbase.pdfmetrics import stringWidth

INK='#252D30';GREEN='#247A5A';LIGHT='#E7EEE7';PAPER='#F6F5F0';MUTED='#626F6B';STROKE='#D5DDD6'

def add_reference_pages(page):
    page('Use cases','Actors and system boundaries','UML use-case view / owner-facing operation of the app and controller.',[
      ('Human roles','The Owner configures and inspects an adopted controller. The same person may also act as automation designer, debugger or product developer; UML roles describe a responsibility, not necessarily a different account. The firmware currently has one owner/session model, not a hierarchy of separately authorized operator roles.'),
      ('The system boundary','This diagram treats the app and controller as the Prakiva system. The phone provides editors, local drafts and reports; the controller validates, saves and executes the model. A normal autonomous cycle does not require the Owner to stay connected.'),
      ('Reading the diagram','A solid actor association shows participation. An ellipse is a user goal, not a class or background task. Dashed include means mandatory shared behavior within that use case; extend marks a conditional addition. Authentication is a precondition for protected operations rather than a new password prompt on every action.'),
      ('Related specifications','UC-01 covers adoption/ownership; UC-02 configuration activation; UC-03 autonomous control; UC-05 procedure operation; UC-06 debugging. The following diagrams cover external peers and the development/release toolchain.')],diagram='uc-owner',sources=['../prakiva_app/src/components/controller-dashboard/ControllerMenu.tsx','src/core/prakiva_protocol.cpp','src/main.cpp'])
    page('Use cases','External peers exchange typed data','UML use-case view / the peer is outside the controller, even when it also runs Prakiva.',[
      ('Incoming client','An External client invokes a declared IN path over HTTP or the shared BLE GATT service. The controller admits the call, validates its key/data and publishes cache/occurrence information. Optional replies use static response data or a completed response-function result; the callback does not acquire sensors or run Lua.'),
      ('Outgoing service','The Remote service receives controller-initiated OUT requests. Automatic acquisition or explicit policy/procedure intent supplies the trigger. Cached results feed future control images. An OUT endpoint with no business returns is an action destination, not an information source.'),
      ('Physical environment','Sensors supply observations; actuator hardware receives commands through declared drivers. These are external participants in the controller boundary. The scheduler, resource worker and Lua VM are internal collaborators and are therefore not drawn as actors.'),
      ('Use-case constraints','UC-04 separates request acceptance from downstream physical action. Flood control, freshness and authentication remain independent guards. A BLE write acknowledgement alone is not the correlated business acknowledgement.')],diagram='uc-peers',sources=['src/product/prakiva_resource_manager.cpp','src/core/prakiva_wifi.cpp','src/transports/ble/prakiva_ble.cpp','src/product/prakiva_actuator_dispatcher.cpp'])
    page('Use cases','Develop, release and maintain a product','UML use-case view / development tools and installed runtime have separate trust boundaries.',[
      ('Product developer','UC-07 selects a product, adds factories/drivers/native procedures and declares resources/capabilities. PlatformIO builds the selected product with the shared platform. This is a development-time activity; the deployed controller does not compile uploaded C++.'),
      ('Release engineer','UC-08 signs a built binary with an external private key and increasing product sequence. The package is transported by the app; the installed controller verifies it with its embedded public key. The private key is neither an app configuration field nor a controller NVS setting.'),
      ('Conditional activation','A compatible, valid image can be staged before activation. Explicit activation/reboot extends the staged-update flow when requested. Runtime trial health and rollback checks follow boot; they are not a claim that successful package selection alone proves the new firmware healthy.'),
      ('Scope of roles','The same developer may also be release engineer and owner on a bench. Keeping the roles separate in the diagram makes the key-custody boundary visible without inventing additional firmware user roles.')],diagram='uc-release',sources=['scripts/build_product.py','products/RELEASING.md','products/prakiva_sign_release.py','src/core/prakiva_ota.cpp'])
    page('Use cases','UC-01 / adopt; UC-02 / apply','Detailed contracts / who starts the work, what succeeds and what can interrupt it.',[
      ('UC-01: actor and preconditions','Owner initiates discovery/adoption from the app. The controller is reachable and its device identity/setup state can be read. For initial claim it is unclaimed; for a previously claimed device the owner follows sign-in instead. Trigger: Add controller or open a discovered device.'),
      ('UC-01: main flow and result','Discover the address, verify permanent device ID, choose a phone-local name, claim with owner ID/password/reset PIN when required, then configure networking and sign in. Success leaves an adopted controller and a valid owner session. Moving Wi-Fi changes location, not identity. Unreachable, already claimed or invalid credentials leave a visible recovery path.'),
      ('UC-02: actor and preconditions','Owner has a valid session and a locally saved candidate. Trigger: Apply Configuration. The candidate must fit the record budget and its declared references/types must be valid. Running procedures or conflicting OTA state can prevent admission.'),
      ('UC-02: main flow and alternatives','Prepare and normalize; review base revision; set with expected_revision; revalidate; persist; activate live or report reboot-required. Success distinguishes saved/active revisions. Conflict requires reconciliation; validation failure retains the draft. If the response is lost after persistence, read back state. Structural activation waits for an explicit reboot.')],sources=['src/core/prakiva_protocol.cpp','src/core/prakiva_config.cpp','src/product/prakiva_product_runtime.cpp','../prakiva_app/src/services/configuration-apply.ts'])
    page('Use cases','UC-03 / control; UC-04 / exchange','Detailed contracts / autonomous execution and external communication.',[
      ('UC-03: trigger and normal flow','Actor: the physical environment, with the Owner having supplied the model beforehand. Preconditions: initialized product, active configuration and normal mode. At a cycle boundary, acquire native readings, project endpoint caches, evaluate rooted functions/derived sensors/events and publish an image. Scheduler evaluates applicable channel policies and dispatches allowed intent.'),
      ('UC-03: result and failure branches','Result is a coherent evaluated image and accepted commands where drivers permit them. Invalid input propagates quality or the configured hold/safe behavior. Procedure ownership can suppress ordinary dispatch. Rejected remote delivery is not recorded as physical success. Debug mode pauses the production path; missed threshold transitions between images are not reconstructed.'),
      ('UC-04: trigger and normal flow','Actor: External client for IN, Remote service for OUT. IN trigger is a request to a declared path. Validate transport/key/size/rate/schema, publish business cache and return an acknowledgement/optional response. OUT trigger is eligible automatic acquisition or explicit action intent; reserve worker work, perform I/O, validate response and publish cache/completion.'),
      ('UC-04: result and alternatives','Accepted IN data can affect consumers only through a subsequent image/policy evaluation. OUT completion and cached-data validity are separate results. Wrong key, malformed fields, debug pause, retirement or flood control rejects admission. Timeout/reconnect follows transport policy. No exactly-once remote physical action is guaranteed.')],sources=['src/core/prakiva_data_acquisition.cpp','src/scheduler/prakiva_scheduler.cpp','src/product/prakiva_resource_manager.cpp','src/transports/ble/prakiva_ble.cpp'])
    page('Use cases','UC-05 / sequence; UC-06 / debug','Detailed contracts / cooperative actions and isolated inspection.',[
      ('UC-05: trigger and preconditions','Owner or a procedure-backed trigger actuator starts a declared procedure. Required channels are available, no duplicate invocation is running, concurrency limits permit it and OTA/reboot admission is clear. The runtime claims all declared channels and starts the Lua/native implementation.'),
      ('UC-05: flow and terminal outcomes','Resume bounded steps, refresh reads from the latest completed image and yield on waits. Successful completion applies configured completion behavior; failure/cancel/timeout initiates safe cleanup. Release ownership only when required cleanup is accepted. Busy requests are rejected rather than queued. Pending remote cleanup can leave SAFE_PENDING/CANCELLING; reboot does not resume the invocation.'),
      ('UC-06: trigger and normal flow','Owner selects Enter debug mode. Require a completed image and quiescent production work. Hold physical outputs, capture/override inputs, recompute derived values, evaluate shadow policies, then inspect traces. Revision/readiness fields identify which inputs produced the result.'),
      ('UC-06: safeguards and exit','An explicit debug OUT fetch is real external I/O; shadow policy evaluation never dispatches hardware or starts a procedure. IN calls are refused without changing the frozen state. Exit or lease expiry drains the barrier and resumes via fresh acquisition. Debug overrides are volatile and do not become saved configuration.')],sources=['src/scripting/prakiva_procedures.cpp','src/core/prakiva_debug.cpp','src/main.cpp','docs/debugger.md'])
    page('Use cases','UC-07 / build; UC-08 / upgrade','Detailed contracts / product customization and authenticated firmware maintenance.',[
      ('UC-07: developer flow','Product developer selects products/<name>, declares resources/components/capabilities, registers custom factories and native callbacks, then builds the matching PlatformIO environment. Preconditions: valid product definition and available dependencies/toolchain. Result is a binary with selected product identity and embedded public trust anchor.'),
      ('UC-07: validation and installation','Unknown factory, invalid pin/role, incompatible declarations or compile failure stops the build/install workflow. USB installation chooses the physical board/port explicitly. A runtime resource-registry reload or an in-app C++ compiler is not part of this use case.'),
      ('UC-08: release and owner flow','Release engineer increases sequence, builds, signs and retains protected private-key custody. Owner selects the signed package in the app. Installed firmware checks current trusted signature, product/hardware identity, greater sequence, size/hash and staged binary identity before commit. Owner explicitly activates the staged image.'),
      ('UC-08: postconditions and alternatives','After reboot the candidate passes trial health before being marked valid. Bad signature/identity/hash or nonincreasing sequence is rejected. Transfer/staging can time out or be aborted. Failed trial requests rollback. Lost signing key requires physical recovery or an earlier authorized rotation; generating an unrelated key does not authorize an old installed controller.')],sources=['products/START_HERE.md','products/RELEASING.md','src/core/prakiva_ota_security.cpp','src/core/prakiva_ota.cpp'])
    page('Class model','Component interfaces and inheritance','Actual C++ types / the public driver extension boundary.',[
      ('IComponent','Abstract base with configure(const ComponentConfiguration&), begin(), status(), optional asSensorDriver()/asActuatorDriver() queries and virtual destructor. configure has a default success implementation; begin/status are pure virtual. This is an interface boundary implemented as an abstract C++ class, not a separate runtime service.'),
      ('ISensorDriver','Publicly inherits IComponent, supplies the sensor query, defaults update() to no work and requires get(SensorValue&). update progresses conversion; get participates in acquisition publication. Successful get and measurement validity remain distinct.'),
      ('IActuatorDriver','Publicly inherits IComponent and requires get(NumericValue&)/set(const NumericValue&). update, retire and needsCommandRefresh have defaults. setState(bool) is a concrete convenience wrapper; setSafeState is virtual and concrete drivers can override it. Driver acceptance is not independent physical feedback.'),
      ('UML convention','A solid line with hollow triangle is actual C++ inheritance. Class compartments show selected public methods, with parameter detail shortened only in the figure. Diagrams omit boilerplate and private fields unless ownership/lifetime depends on them.')],diagram='class-drivers',sources=['include/components/core/prakiva_component.h','include/components/core/prakiva_sensor_driver.h','include/components/core/prakiva_actuator_driver.h','include/components/drivers/prakiva_binary_actuator_driver.h','include/components/drivers/prakiva_pwm_actuator_driver.h'])
    page('Class model','Concrete driver responsibilities','Hardware, cached values and action adapters share lifecycle contracts.',[
      ('GpioSensorDriver / ResourceSensorDriver','GpioSensorDriver implements generic digital/ADC input configured through product resources. ResourceSensorDriver is a logical sensor slot: begin marks it ready, but get returns an empty SensorValue for the image source layer to populate. It does not independently fetch endpoints or run Lua.'),
      ('BinaryActuatorDriver / PwmActuatorDriver','Both own local pin/output state, implement configure/begin/get/set and override safe-state/retirement behavior. Binary handles active-low and logical state; PWM holds configured range/frequency and physical output. Common dispatch normalization/scaling happens before concrete driver semantics.'),
      ('RemoteHttpActuatorDriver','The historical class name remains even when its bound endpoint uses BLE or MQTT. bindResource selects a ResourceManager endpoint ID. update/refresh track submitted versus accepted commands; setSafeState, retire and needsCommandRefresh support safe-first recovery and reassertion. It is not a separate HTTP-only policy engine.'),
      ('ProcedureActuatorDriver','Stores a procedure ID, starts/cancels through the shared runtime in set, and reports running state from get. It does not contain a second coroutine scheduler. Custom device drivers and simulators implement the same base contracts through selected product registration; their names and dependencies belong to the application product.')],diagram='class-adapters',sources=['include/components/drivers/prakiva_gpio_sensor_driver.h','include/components/drivers/prakiva_resource_sensor_driver.h','include/components/drivers/prakiva_remote_http_actuator_driver.h','include/components/drivers/prakiva_procedure_actuator_driver.h','include/components/drivers/prakiva_driver_registration.h'])
    page('Class model','Registries, configuration and resolution','Ownership is different from finding or borrowing an object.',[
      ('ComponentRegistry','Owns created IComponent instances; registerFactory registers a driver-type-to-function mapping, create constructs a unique component ID, find returns a borrowed pointer. beginComponent/beginAll initialize instances; getStatus and lastError expose outcomes. Copying is disabled. Factory capacity is 16 and instance capacity 32.'),
      ('ComponentConfiguration / ProductDefinition','ComponentConfiguration is a borrowed boot-time view with definition/resources/components plus resource(port) and gpio(port,direction,pin) lookup. Drivers copy retained settings. ProductDefinition owns the canonical JsonDocument whose strings/views support boot indexes; it is treated as immutable after startup.'),
      ('CapabilityResolver','initialize builds a maximum-64-channel index from ProductDefinition and ComponentRegistry. resolve(capabilityId,channelId) returns CapabilityChannelResolution with metadata, readiness and a borrowed component pointer. SupportedOnly and ComponentNotReady are not Operational. Private pointers are never serialized into app discovery.'),
      ('Composition notation','Filled diamond means ownership of member/lifetime state; a plain association means borrowed access. Multiplicities describe stored bounds in this implementation, not how many physical devices an arbitrary product must contain. Registry instances remain boot-owned; policy updates do not reconstruct them.')],diagram='class-registry',sources=['include/components/core/prakiva_component_registry.h','include/components/core/prakiva_component_configuration.h','include/product/prakiva_product_definition.h','include/product/prakiva_capability_resolver.h'])
    page('Class model','Endpoint declarations and live state','Two collaborating classes separate declared resources from request/cache lifecycle.',[
      ('ResourceRegistry','Owns a PSRAM JsonDocument of declarations. initialize copies product entries; registerUserResources appends validated user entries atomically while preserving product data on failure. find/at return borrowed declaration views. productCount/userCount/isProductResource distinguish origin. This class does not initialize hardware or perform transport I/O.'),
      ('ResourceManager','begin binds boot-owned endpoint entries to declarations. acquisitionCycle admits eligible automatic OUT work. submitCommand returns admission/sequence; commandCompleted checks the matching completion. receive/admitIncoming handle IN requests; copyValues/readNumeric/appendStatus inspect caches without initiating I/O.'),
      ('Entry / Entries','Private nested Entry contains direction, borrowed declaration, per-entry mutex/task, cache JsonDocument, timestamps, sequences, pending arguments and counters. Entries is the PSRAM-owned fixed array wrapper. An IN entry has no dedicated OUT worker; the task field is optional.'),
      ('Debug and retirement contracts','pauseForDebug/resumeAfterDebug and explicit debug acquisition/request methods control admission barriers. retireIncoming compares saved declarations; invalidateBleConnection invalidates affected cache/delivery state. Entry state stays allocated for the boot lifetime, even when its declaration is retired.')],diagram='class-resources',sources=['include/product/prakiva_resource_registry.h','include/product/prakiva_resource_manager.h','src/product/prakiva_resource_manager.cpp'])
    page('Class model','Scheduler and evaluator interfaces','A policy result is data; delivery follows a separate acceptance boundary.',[
      ('Scheduler','Owns up to 64 RuntimePolicy records, the policy JsonDocument, PolicyEvaluatorRegistry and PolicyRuntimeStateStore. init/reloadPolicies support startup/loading. preparePolicies, commitPreparedPolicies and discardPreparedPolicies form candidate activation. step evaluates cadence; preview produces a debug trace without normal physical dispatch.'),
      ('IPolicyEvaluator','Abstract policyType() identifies its registered policy. evaluate(policyData, context, previousState) const returns PolicyEvaluationResult. It receives read-only inputs and previous state; it does not own the scheduler state store or directly deliver a command.'),
      ('Result and context','PolicyEvaluationContext contains a SensorSnapshot reference, monotonic time and endpoint view. PolicyEvaluationResult distinguishes valid=false, hasOutcome=false and a valid numeric zero; it also supplies complete nextState. EvaluatorState carries version/size and a maximum 64-byte opaque payload.'),
      ('Registry and state ownership','PolicyEvaluatorRegistry stores borrowed const evaluator pointers, up to six; registered evaluators must outlive the registry use. PolicyRuntimeStateStore owns up to 64 keyed state entries. Scheduler treats evaluator bytes as opaque. Inline manual/resource/event/calendar paths also exist; do not imply every policy is an IPolicyEvaluator subclass.')],diagram='class-policies',sources=['include/scheduler/prakiva_scheduler.h','include/scheduler/prakiva_policy_evaluator.h','include/scheduler/prakiva_evaluator_registry.h','include/scheduler/prakiva_policy_state_store.h','src/scheduler/prakiva_scheduler.cpp'])
    page('Class model','Curve evaluators and shared mathematics','Reusable interpolation does not own policy, history or calibration lifecycle.',[
      ('AnalogCurveEvaluator / BinaryCurveEvaluator','Both are final IPolicyEvaluator subclasses with policyType and const evaluate. They interpret validated curve data using the evaluation context. Binary control is a policy interpretation of a curve, not another GPIO driver. Returned evaluator state is subsequently managed by Scheduler.'),
      ('ThresholdRulesEvaluator','Implements the retained threshold_rules evaluator contract. Current app design emphasizes reusable EventRuntime threshold events and event_control policy; this existing class is documented as implementation, not promoted as the new configuration model.'),
      ('PrakivaCurveEngine / HermitePoint','PrakivaCurveEngine is a stateless static mathematical kernel: prepareTangents, interpolate and evaluate operate on caller-owned point/tangent arrays. HermitePoint contains x/y doubles. The kernel uses no heap allocation; callers supply boundaries/domains, whether for periodic actuator curves or bounded calibration.'),
      ('How to extend','A new evaluator must preserve context immutability, finite normalized outcomes and explicit state evolution. A new interpolation method should not silently change every consumer of the shared kernel. Validation and the installed policy catalogue must agree with accepted runtime data.')],diagram='class-curves',sources=['include/scheduler/prakiva_curve_evaluators.h','include/scheduler/prakiva_threshold_evaluator.h','include/core/prakiva_curve_engine.h','src/scheduler/prakiva_curve_evaluators.cpp'])
    page('Class model','Acquisition and image data types','Most state lives in the service implementation, not inside the public service class.',[
      ('DataAcquisitionService','Public class exposes begin(ComponentRegistry&) and get(). The source module owns staging/current snapshots and native progress state. Avoid inventing a per-instance snapshot member in a class diagram: the service uses module-owned publication/storage and helper functions.'),
      ('SensorSnapshot / SensorSnapshotEntry','SensorSnapshot contains imageId, monotonicMilliseconds, SystemDateTimeValue, sensorCount and a fixed sensor-entry array. Each entry contains component ID, calibrated/raw SensorValue, read success, sample ID and monotonic freshness metadata. These are owned copies, not pointers into transient driver buffers.'),
      ('SensorValue / NumericValue','SensorValue carries NumericValue plus unit/timestamp/validity/status. NumericValue transports a typed numeric representation. A readable component can still return an invalid measurement. Type, transport availability and measurement usability are separate questions.'),
      ('Module interfaces','copySensorSnapshot and copySensorSnapshotEntry copy publication data; sensorSnapshotRevision supports cheap change detection. acquireDebugSensors fills caller-owned state without production publication/history/policies. ControlImageView is an owner-loop-only read-only borrow defined in prakiva_functions.h; it must not cross publication/configuration or task boundaries.')],diagram='class-images',sources=['include/core/prakiva_data_acquisition.h','include/components/core/prakiva_component_types.h','include/scripting/prakiva_functions.h','src/core/prakiva_data_acquisition.cpp'])
    page('Class model','Lua engine, host and return contracts','One sandbox engine supports value evaluation and bounded coroutine resumes.',[
      ('LuaFunctionEngine','Owns its VM, compiled references, budget accounting and optional procedure thread. Noncopyable. compile prepares a slot; beginImage resets the image budget; evaluate validates the declared ScriptField array into ScriptResult. heapBytes/peakBytes expose engine allocation. startProcedure/resumeProcedure/cancelProcedure provide cooperative procedure mode.'),
      ('ScriptHost','A callback aggregate passed by value to the engine. context is borrowed; read/now/resize and optional readError supply constrained host services. command/action callbacks are used in procedure mode. The host is not an unrestricted driver pointer exposed to Lua, and engine ownership does not imply ownership of context.'),
      ('ScriptField / ScriptValue / ScriptResult','ScriptField names a typed declared result. ScriptValue is a tagged object/scalar carrier with bounded text. ScriptResult carries valid/error, result array and duration. evaluate checks exact flat returns; the host and function runtime enforce dependency access and same-image inputs.'),
      ('ScriptBuiltin','Immutable catalogue entry holds collection/name/signature/description and optional C++ invoke callback. Discovery and the app reference use this catalogue. VM lifetime, host lifetime, declaration lifetime and one invocation result are distinct ownership scopes.')],diagram='class-lua',sources=['include/scripting/prakiva_lua_engine.h','src/scripting/prakiva_lua_engine.cpp','src/scripting/prakiva_functions.cpp'])
    page('Class model','Native procedure and event contracts','Callbacks and inline runtime types are first-class extension surfaces too.',[
      ('NativeProcedureContext','Borrowed adapter for read/clock/set/invoke/stopping. It routes all access through runtime permissions and ownership. Do not retain JsonVariantConst views across resumes. It does not acquire sensors or allow direct driver writes. stopping supports cancellation-aware native progress.'),
      ('NativeProcedureEntry / NativeProcedureStep','Entry declares ID, POD stateBytes and reset/step/optional cancel function pointers. Step returns Complete, Wait(waitMs) or Failed(error). nativeProcedure<State,Step,Cancel> checks trivial state traits, alignment and a 1024-byte cap. Registration entries require static lifetime; invocation state is separate per run.'),
      ('EventRuntime','Owns declarations, state and stagedState JsonDocuments in PSRAM. It validates event kinds/references and evaluates cycle results with threshold rearm, schedule observation and incoming sequence state. It is implemented inline in prakiva_events.h; there is no event thread or consuming flag queue.'),
      ('Procedure runtime scope','The runtime is a module with private Slot/Runtime/target/host structures and public functions such as startProcedure, updateProcedures and cancelProcedure. Slots own Lua engines or native state, prepared images and channel claims. A resume refreshes its read image; local Lua variables remain ordinary captured values.')],diagram='class-native',sources=['include/scripting/prakiva_native_procedure.h','include/scripting/prakiva_events.h','include/scripting/prakiva_procedures.h','src/scripting/prakiva_procedures.cpp'])
    page('Interface reference','Modules that are not classes','Public C++ functions and protocol boundaries remain part of the architecture.',[
      ('Product and dispatch','initializeProductComponents binds resources and initializes instances. Product runtime functions prepare/commit configuration and expose resolved capabilities. dispatchActuatorCommand(const CapabilityChannelResolution&, const NumericValue&, uint32_t owner=0) is a free function: it checks readiness/ownership, normalizes/maps state commands and calls the concrete driver.'),
      ('Authentication and connectivity','submitAuthHash/authHashState/discardAuthHash are serialized-loop mailbox functions with worker-owned crypto. BLE and Wi-Fi expose module functions and use internal state/tasks; no public BleManager or AuthenticationService class should be invented to make the diagram appear object-oriented.'),
      ('Storage, OTA and debug','Configuration persistence, signed manifest verification, OTA transfer/health and debug workflow are module interfaces backed by private state. Their detailed sequence/state views remain in the earlier chapters. C++ private structs used to implement a worker are not interchangeable with stable product extension interfaces.'),
      ('Reference depth','Diagrams and descriptions emphasize public architecture and selected operations. Source headers remain the complete signature/default-argument reference. class-reference.md lists the described types, responsibilities and source locations; the PDF source manifest ties these descriptions to the recorded working-tree development baseline.')],table=[['Boundary','Primary contract'],['Product construction','ComponentConfiguration + registry / initializer functions'],['Physical action','dispatchActuatorCommand + IActuatorDriver'],['Read-only scripts','ScriptHost + LuaFunctionEngine'],['Native sequences','NativeProcedureContext / Entry / Step'],['Endpoint transport','ResourceManager admission / cache / completion'],['Owner tools','HTTP JSON operations; authenticated app routes']],sources=['include/product/prakiva_component_initializer.h','include/product/prakiva_actuator_dispatcher.h','include/core/prakiva_auth_worker.h','include/core/prakiva_ble.h','include/core/prakiva_ota.h'])


def extended_diagram(kind,width):
    if not kind.startswith(('uc-','class-')):return None
    d=Drawing(width,278)
    def text(x,y,t,size=7.4,bold=False,anchor='start',color=INK):
        d.add(String(x,y,t,fontName='NotoBold' if bold else 'Noto',fontSize=size,textAnchor=anchor,fillColor=HexColor(color)))
    def line(x1,y1,x2,y2,dash=False):
        ln=Line(x1,y1,x2,y2,strokeColor=HexColor(GREEN),strokeWidth=.9)
        if dash:ln.strokeDashArray=[3,2]
        d.add(ln)
    def arrow(x1,y1,x2,y2,label='',inherit=False,dash=False):
        import math
        line(x1,y1,x2,y2,dash);angle=math.atan2(y2-y1,x2-x1);n=7 if inherit else 4
        coords=[x2,y2,x2-n*math.cos(angle-.55),y2-n*math.sin(angle-.55),x2-n*math.cos(angle+.55),y2-n*math.sin(angle+.55)]
        d.add(Polygon(coords,fillColor=HexColor(PAPER if inherit else GREEN),strokeColor=HexColor(GREEN)))
        if label:text((x1+x2)/2,(y1+y2)/2+6,label,6.5,anchor='middle',color=MUTED)
    def ownership(x1,y1,x2,y2,label=''):
        import math
        a=math.atan2(y2-y1,x2-x1);ux,uy=math.cos(a),math.sin(a);vx,vy=-uy,ux
        d.add(Polygon([x1,y1,x1+5*ux+3*vx,y1+5*uy+3*vy,x1+10*ux,y1+10*uy,x1+5*ux-3*vx,y1+5*uy-3*vy],fillColor=HexColor(GREEN),strokeColor=HexColor(GREEN)))
        line(x1+10*ux,y1+10*uy,x2,y2)
        if label:text((x1+x2)/2,(y1+y2)/2+5,label,6.5,anchor='middle',color=MUTED)
    def box(x,y,w,h,name,ops=(),stereo=None):
        d.add(Rect(x,y,w,h,rx=4,ry=4,fillColor=HexColor(LIGHT),strokeColor=HexColor(STROKE)))
        if stereo:text(x+w/2,y+h-10,stereo,6.2,anchor='middle',color=MUTED)
        size=min(8.2,(w-10)/max(1,stringWidth(name,'NotoBold',1)))
        text(x+w/2,y+h-(23 if stereo else 15),name,size,True,'middle')
        divider=y+h-(30 if stereo else 23);line(x,divider,x+w,divider)
        for i,op in enumerate(ops):text(x+6,divider-12-i*10,op,6.9)
    def actor(x,y,name):
        d.add(Circle(x,y+16,5,fillColor=None,strokeColor=HexColor(INK)));line(x,y+11,x,y-8);line(x-9,y+5,x+9,y+5);line(x,y-8,x-8,y-21);line(x,y-8,x+8,y-21);text(x,y-34,name,7,True,'middle')
    def oval(x,y,w,label):
        d.add(Ellipse(x,y,w/2,20,fillColor=HexColor(LIGHT),strokeColor=HexColor(STROKE)))
        for i,t in enumerate(label.split('\n')):text(x,y+3-i*10,t,7.4,anchor='middle')
    if kind.startswith('uc-'):
        d.add(Rect(100,16,width-190,246,fillColor=None,strokeColor=HexColor(STROKE)))
        text(112,247,'Prakiva '+('product / release workflow' if kind=='uc-release' else 'app + controller' if kind=='uc-owner' else 'controller'),8,True)
        if kind=='uc-owner':
            actor(40,150,'Owner')
            for x,y,label in [(210,213,'Adopt / sign in'),(210,145,'Configure model'),(210,74,'Inspect / report'),(345,213,'Run procedure'),(345,74,'Debug model')]:oval(x,y,120,label);line(51,150,x-60,y)
            text(116,29,'Protected operations require a valid owner session.',6.9,color=MUTED)
        elif kind=='uc-peers':
            actor(40,200,'IN caller');actor(width-42,200,'OUT service');actor(40,70,'Environment');actor(width-42,70,'Actuator hardware')
            for x,y,label in [(202,200,'Accept IN request'),(352,200,'Invoke OUT'),(202,79,'Acquire sensors'),(352,79,'Deliver command')]:oval(x,y,130,label)
            line(50,200,137,200);line(417,200,width-52,200);line(50,70,137,79);line(417,79,width-52,70)
            oval(277,139,133,'Validate contract')
            arrow(202,180,242,151,'<<include>>',dash=True);arrow(352,180,312,151,'<<include>>',dash=True)
        else:
            actor(40,190,'Developer');actor(40,64,'Release engineer');actor(width-36,130,'Owner')
            for x,y,label in [(213,211,'Define / build product'),(213,130,'Sign release'),(351,130,'Stage update'),(283,60,'Activate / trial boot')]:oval(x,y,136,label)
            line(50,190,145,211);line(50,64,145,130);line(419,130,width-46,130);line(width-46,125,351,60)
            arrow(283,80,340,110,'<<extend>>',dash=True);text(110,28,'Condition: owner requests activation of a valid staged image.',6.5,color=MUTED)
        return d
    if kind=='class-drivers':
        box(174,200,164,73,'IComponent',['+ configure(configuration): bool','+ begin(): bool; status(): enum'],stereo='<<abstract C++ class>>')
        box(14,91,222,72,'ISensorDriver',['+ update(): void','+ get(SensorValue&): bool'],stereo='<<abstract>>')
        box(276,91,222,72,'IActuatorDriver',['+ get(value&); set(const value&): bool','+ update / retire / safe / refresh'],stereo='<<abstract>>')
        arrow(125,163,215,200,inherit=True);arrow(387,163,298,200,inherit=True)
        box(26,5,198,53,'GpioSensorDriver',['+ configure / begin / get'])
        box(281,5,104,53,'BinaryActuatorDriver',['+ set / safe'])
        box(395,5,103,53,'PwmActuatorDriver',['+ set / safe'])
        arrow(125,58,125,91,inherit=True);arrow(333,58,350,91,inherit=True);arrow(447,58,425,91,inherit=True)
    elif kind=='class-adapters':
        box(7,194,222,77,'ISensorDriver',['+ update()','+ get(SensorValue&)'],stereo='<<abstract>>');box(281,194,222,77,'IActuatorDriver',['+ get / set / update','+ safe / retire / refresh'],stereo='<<abstract>>')
        for x,y,n,ops in [(7,87,'ResourceSensorDriver',['+ begin / get: logical slot']),(7,6,'GpioSensorDriver',['+ configure / begin / get']),(281,87,'RemoteHttpActuatorDriver',['+ bindResource / update / setSafeState']),(281,6,'ProcedureActuatorDriver',['+ configure(id) / set / get'])]:
            box(x,y,222,58,n,ops)
            if y==87:arrow(x+111,y+58,x+111,194,inherit=True)
            else:
                side=1 if x==7 else 511
                edge=x if x==7 else x+222
                line(edge,y+29,side,y+29);line(side,y+29,side,231);arrow(side,231,edge,231,inherit=True)
    elif kind=='class-registry':
        box(5,184,220,83,'ComponentRegistry',['+ registerFactory / create / find','+ beginComponent / getStatus','- instances[32]; factories[16]'])
        box(307,184,199,83,'IComponent',['+ configure / begin / status'],stereo='<<abstract>>');ownership(225,225,307,225,'owns 0..32')
        box(5,24,220,83,'ProductDefinition',['+ document: JsonDocument'],stereo='<<struct / owned document>>')
        box(307,24,199,83,'CapabilityResolver',['+ initialize / resolve','- channel index[64]'])
        arrow(406,107,406,184,'borrows');arrow(307,65,225,65,'borrows')
        text(55,137,'ComponentConfiguration: borrowed setup view passed to configure()',7,color=MUTED)
    elif kind=='class-resources':
        box(6,188,210,82,'ResourceRegistry',['+ initialize / registerUserResources','+ find / at / productCount','- declarations: JsonDocument'])
        box(295,188,211,82,'ResourceManager',['+ begin / acquisitionCycle / receive','+ submitCommand / copyValues','- entries: PsramObject<Entries>'])
        arrow(295,228,216,228,'borrows declarations')
        box(295,23,211,107,'Entry',['- mutex / optional OUT task','- values: JsonDocument','- sequence / completedSequence','- validity / time / pending request'],stereo='<<private nested struct>>')
        ownership(400,188,400,130,'owns 0..32')
        text(8,90,'Entries is the fixed PSRAM array wrapper.',7,color=MUTED);text(8,73,'IN entries have no OUT worker.',7,color=MUTED);text(8,56,'Cache copies do not perform I/O.',7,color=MUTED)
    elif kind=='class-policies':
        box(147,192,220,80,'Scheduler',['+ prepare / commit / discard policies','+ step / preview','- RuntimePolicy[64]'])
        box(5,68,221,72,'PolicyEvaluatorRegistry',['+ registerEvaluator / find','- borrowed evaluator pointers[6]']);box(286,68,220,72,'PolicyRuntimeStateStore',['+ get / set / erase / clear','- owned state entries[64]'])
        ownership(180,192,115,140);ownership(335,192,396,140)
        box(5,3,221,43,'IPolicyEvaluator',['+ policyType / evaluate'],stereo=None);arrow(115,68,115,46,'borrows')
        text(288,29,'EvaluatorState: version / size / bytes[64]',7,color=MUTED)
    elif kind=='class-curves':
        box(141,191,228,80,'IPolicyEvaluator',['+ policyType(): const char*','+ evaluate(data, context, state): result'],stereo='<<abstract>>')
        for x,n in [(3,'AnalogCurveEvaluator'),(177,'BinaryCurveEvaluator'),(351,'ThresholdRulesEvaluator')]:box(x,80,157,63,n,['+ policyType / evaluate']);arrow(x+78,143,255,191,inherit=True)
        box(111,4,292,52,'PrakivaCurveEngine',['+ prepareTangents / interpolate / evaluate'],stereo=None);arrow(82,80,160,56,'uses',dash=True);arrow(255,80,306,56,'uses',dash=True)
    elif kind=='class-images':
        box(3,190,228,80,'DataAcquisitionService',['+ begin(ComponentRegistry&)','+ get()','snapshot state is module-owned'])
        box(291,190,217,80,'SensorSnapshot',['+ imageId / monotonic time','+ datetime; sensors[32]; count'],stereo='<<struct>>')
        arrow(231,230,291,230,'publishes',dash=True)
        box(291,41,217,100,'SensorSnapshotEntry',['+ componentId / readSucceeded','+ reading / rawReading: SensorValue','+ sampleId / sampleAtMs','+ freshnessLimitMs / freshnessKnown'])
        ownership(400,190,400,141,'0..32')
        box(3,41,228,100,'SensorValue',['+ value: NumericValue','+ unit / timestamp / valid / status'],stereo='<<struct>>');ownership(291,90,231,90,'two values')
    elif kind=='class-lua':
        box(5,174,236,100,'LuaFunctionEngine',['+ compile / beginImage / evaluate','+ start / resume / cancelProcedure','- VM / thread / refs / budgets'])
        box(300,174,205,100,'ScriptHost',['+ context: borrowed pointer','+ read / now / resize / readError','+ command / action callbacks'],stereo='<<struct>>');ownership(241,224,300,224,'by value')
        box(5,17,236,90,'ScriptResult',['+ valid / error / durationUs','+ values[16]: ScriptValue'],stereo='<<struct>>');arrow(122,174,122,107,'fills',dash=True)
        box(300,17,205,90,'ScriptField',['+ name[65] / type'],stereo='<<struct>>');arrow(401,107,241,175,'declared fields',dash=True)
    elif kind=='class-native':
        box(4,172,239,100,'NativeProcedureEntry',['+ id / stateBytes','+ reset / step / optional cancel','static registration lifetime'],stereo='<<struct>>')
        box(290,172,216,100,'NativeProcedureContext',['+ read / clock / set / invoke','+ stopping()','borrowed per-resume adapter'])
        arrow(243,221,290,221,'callback uses',dash=True)
        box(4,21,239,91,'NativeProcedureStep',['+ state: Complete / Wait / Failed','+ waitMs / error','+ complete / wait / fail'],stereo='<<struct>>');arrow(122,172,122,112,'step returns',dash=True)
        box(290,21,216,91,'EventRuntime',['- declarations / state / stagedState','inline evaluation; no task'])
    text(3,280,'',7)
    return d
