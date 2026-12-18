# Prakiva — presenter notes

Present slides 1–14 in about 12–15 minutes. Slides 15–18 are optional discussion material.

## 01. Practical automation. On your terms.

Prakiva brings the device runtime and its configuration app into one local automation platform. The executive proposition is choice: useful automation need not begin with a mandatory cloud service or a separate application server. This is an implemented development platform suitable for a bounded technical evaluation. We will show the workflow, what it enables, where the boundaries are, and how to test it against one real business problem. The artwork is conceptual; app screenshots later in the briefing use demonstration data.

Source basis:
- Firmware and app implementation references listed in evidence.md
- firmware/src/main.cpp
- app/src/App.tsx
- app/docs/landing-page.md

## 02. The platform overhead around a small control task

Frame this as an adoption question, not as a claim that every alternative has these problems. For a self-contained environment or piece of equipment, ask how much of the delivery effort is actually control logic and how much is supporting infrastructure. Prakiva is intended to consolidate the device model, app workflow, rules, scripts and diagnosis. The potential gains are fewer bespoke integration surfaces and a smaller mandatory deployment footprint. No commercial saving, benchmark or development-time percentage is asserted in this briefing.

Source basis:
- Platform composition in firmware/src/main.cpp
- app/src/App.tsx and app/src/pages/ResourcesPage.tsx
- firmware/products/START_HERE.md

## 03. One controller, one app

The controller owns acquisition, evaluation and actuation. The React/Ionic app supplies the human workflow over the controller’s local Wi-Fi API. Compatible BLE peers connect to the controller, not to the phone’s BLE radio through this app. The current target is ESP32-S3-N16R8. Local automation can continue without the phone remaining connected. Internet access is optional for genuinely local integrations; an external HTTP service or internet time synchronization naturally requires its own connectivity. This is a local-system model, not a claim of a centrally managed enterprise fleet.

Source basis:
- firmware/platformio.ini
- firmware/src/main.cpp::loop
- firmware/docs/ble-endpoints.md
- app/src/services/controller-api.ts
- app/src/pages/WifiConfiguration.tsx

## 04. A complete human workflow

This is a real capture of the tagged app, using controlled demonstration controller records. It is not a customer deployment. Show how a user moves from a controller’s local identity into its automation workspace. Home provides connection/session readiness, not a certification of automation health. The same app contains Controls, Resources, Connectivity, diagnostics, debugger and report export. Existing per-controller sessions are reused after validation rather than forcing credentials for every navigation. The screen is intentionally illustrative; the architecture and handbook will document the precise setup steps separately.

Source basis:
- app/src/pages/Home.tsx
- app/src/App.tsx
- app/src/services/controller-session-store.ts
- app/src/components/controller-dashboard/ControllerMenu.tsx
- assets/app-home.jpg

## 05. Separate information, decisions and actions

This is a conceptual grouping, not a UML execution sequence. Endpoints define exchanges initiated by the controller (OUT) or an external caller (IN); either direction can provide cached business data. Sensors expose measurements, including derived values. Functions are bounded, read-only Lua calculations with named returns and declared dependencies. Events are shared sampled occurrences. Actuator-channel policies select commands and destinations. Procedures can run sequences across cycles while yielding during waits and owning their declared channels. Saving an unused object does not itself make it run. The detailed architecture document will show the exact runtime ordering.

Source basis:
- firmware/docs/endpoints.md
- firmware/docs/events.md
- firmware/docs/procedures.md
- firmware/src/scripting/prakiva_lua_engine.cpp
- firmware/docs/actuator-channels.md

## 06. Keep decisions close to the process

The firmware’s owner loop continues independently of the mobile app. Acquisition publishes a completed image on the configured controller cycle, and policy evaluation consumes that image. Cached endpoint values are not necessarily sampled at the same physical instant, so do not describe this as simultaneous remote sampling or a hard real-time controller. Functions cannot initiate fresh acquisition. Procedures and output servicing continue independently of controller-cycle publication. The benefit is that a purely local control path does not require an app-server-cloud round trip. Models that depend on remote data still need deliberate stale-data and fallback policies.

Source basis:
- firmware/src/main.cpp::loop
- firmware/docs/events.md::Cycle and condition semantics
- firmware/docs/scripting.md::Frozen process image
- firmware/docs/procedures.md
- firmware/docs/endpoints.md

## 07. Keep transport separate from automation logic

The central integration idea is a stable declaration rather than a hardwired policy. A saved BLE connection can be replaced without renaming each endpoint or rewriting its consuming automation. HTTP and BLE share typed endpoint fields, cache semantics and flood control. Local hardware resources are supplied and restricted by the product developer; the app can instantiate supported generic drivers on approved pins. BLE is not arbitrary profile interoperability: it expects the documented Prakiva JSON GATT service. Optional native MQTT now adds broker-based JSON subscriptions/publications; I2C endpoint transport remains unimplemented. A translating gateway is an architectural option, not a shipped enterprise connector product.

Source basis:
- firmware/docs/ble-endpoints.md
- firmware/products/BOARD_BUILDER.md
- firmware/include/product/prakiva_endpoint_contract.h
- firmware/include/product/prakiva_hardware_contract.h
- app/src/components/BleConnectionsPanel.tsx

## 08. Inspect behavior before physical execution

The debugger captures a baseline and a working image, supports selected overrides and dependency recomputation, then evaluates policies in shadow state. It is valuable because engineers can inspect the chain from a reading to an outcome without turning every exploratory evaluation into a physical command. Entry pauses normal automatic control and holds existing physical outputs; it is not an automatic shutdown. Explicit debug acquisition and OUT endpoint test calls can perform real reads/network interactions, so the test boundary must be understood. Procedures are not executed in shadow policy previews. The screenshot is the actual app with mocked demonstration responses, not measured field operation.

Source basis:
- firmware/docs/debugger.md
- firmware/src/core/prakiva_debug.cpp
- app/docs/debugger.md
- app/tools/check-debug-ui.mjs
- assets/app-debug-detail.jpg

## 09. Reuse the platform; isolate the product

The build selects a complete products/<name> directory with product.json, registration, drivers and procedures. The current repository includes aquarium and bare-board products, with separate build profiles. The bare profile deliberately omits aquarium-specific sensor libraries. The selected product advertises its capability and allowed hardware catalogue to the app. Platform version/build and product version/release sequence are distinct. This is a maintainable extension seam, not evidence that unlimited products or every board is already supported. The architectural value is that customization is product-owned rather than scattered through platform internals.

Source basis:
- firmware/products/START_HERE.md
- firmware/platformio.ini
- firmware/products/aquarium/product.json
- firmware/products/bare/product.json
- firmware/products/RELEASING.md
- firmware/scripts/build_product.py

## 10. Select a bounded local use case

These are candidate application areas, not customer references or qualification statements. The aquarium and bare-board definitions provide concrete implementation starting points. A greenhouse, test bench or equipment integration still needs the correct sensors, electrical design, drivers and operating model. Prefer a pilot with observable inputs, limited outputs, clear failure behavior and a human owner. Prakiva is a platform to evaluate and adapt; it should not be represented as a certified safety controller or a replacement for every industrial control system.

Source basis:
- firmware/products/aquarium/product.json
- firmware/products/bare/product.json
- firmware/docs/procedures.md
- firmware/products/BOARD_BUILDER.md
- Existing project-generated concept artwork: app/docs/landing-page.md

## 11. Access, inspect and update

The platform includes operational mechanisms often omitted from an early control prototype. Owner authentication and saved sessions are controller-scoped; optional biometrics are a phone-side convenience. Diagnostic reports can provide a retained record of system state, and definition reports document the saved automation model. OTA uses signed manifests and product compatibility checks, with trial/rollback handling. This is an application OTA mechanism, not ESP32 Secure Boot or an assertion that physical USB access is restricted. HTTP network protection, key custody, rollback behavior and operational recovery must be reviewed for the intended deployment.

Source basis:
- firmware/docs/authentication.md
- firmware/products/RELEASING.md
- firmware/docs/system-diagnostics.md
- app/docs/reports.md
- app/src/services/controller-biometric-vault.ts

## 12. An evidence-producing pilot

Ask for a scoped technical evaluation rather than a broad platform commitment. Establish the hardware boundary, physical output limits, network assumptions, ownership and review team. Gate one proves the model on the bench. Gate two observes a supervised system through connectivity loss, restart and realistic workload. Gate three records engineering effort, operator clarity, limits and remaining deployment work. There are deliberately no invented calendar promises, ROI percentages or resource benchmarks. Targets and duration should be agreed with the evaluating organization and measured on its actual hardware and model.

Source basis:
- Proposed adoption plan—not a released platform capability or measured outcome
- Firmware limits: docs/ble-endpoints.md, docs/procedures.md, docs/memory.md
- Operational visibility: firmware/docs/system-diagnostics.md and app/docs/reports.md

## 13. Readiness without overclaiming

Prakiva provides a functional development foundation, not a public general-availability or production-certification claim. The left column names implemented features, grounded in source and app routes. The right column identifies adoption work that belongs to each real product and organization. Commercial distribution/licensing and support arrangements should be explicitly agreed; this briefing does not assert an open-source license where the repository has no platform-wide LICENSE file. Likewise, no fleet-scale, hard real-time or safety-certification claim is made. The purpose is to turn a promising working platform into an informed adoption decision.

Source basis:
- Current platform implementation scope
- firmware/src/main.cpp and app/src/App.tsx
- firmware/products/RELEASING.md
- Repository license inspection: only third-party Lua license found in firmware
- Proposed product qualification and commercial diligence—not current capabilities

## 14. Ask for a focused technical pilot

Close with one concrete request: select a useful, bounded local automation problem and a small joint evaluation team. The deliverables should be a working model, a walkthrough that the intended operator can understand, and an evidence record covering behavior, effort, limits and next steps. This makes the next decision proportionate to the current development stage. It is an invitation to prove fit, not a claim that every adoption or deployment requirement has already been met. The remaining slides provide capability, adoption and workflow discussion material.

Source basis:
- Proposed next step and pilot deliverables
- Implemented feature basis: evidence.md

## 15. Appendix: capability snapshot

Use this slide only when the audience asks for feature coverage. Sensor history is local and bounded; report data is a point-in-time record, not an enterprise historian or immutable audit system. The dependency graph is for inspecting declared relationships and moving diagram nodes; it is not a Node-RED-style graphical flow editor. The current BLE integration is the documented Prakiva JSON service. Procedures yield cooperatively and do not make the controller a hard real-time motion platform. Current source limits must guide the pilot rather than being generalized into fleet-scale claims.

Source basis:
- firmware/docs/events.md
- firmware/docs/procedures.md
- firmware/docs/ble-endpoints.md
- firmware/docs/debugger.md
- app/docs/reports.md
- app/src/services/dashboard-diagram.ts

## 16. Appendix: adoption boundaries

These are decision questions, not an extra feature roadmap promise. Native MQTT is implemented as an optional development transport; I2C endpoints remain unimplemented. A separate lean runtime-only deployment profile was discussed but is not the current bare/aquarium build-profile split. Central fleet management, enterprise provisioning and certification are not claimed. OTA public keys are compiled into each product image; private-key custody remains external. The source evidence records the implementation behind this briefing; the deck does not declare a release. Full traceability is in evidence.md.

Source basis:
- firmware/platformio.ini
- firmware/include/product/prakiva_endpoint_contract.h
- firmware/products/RELEASING.md
- firmware/docs/ble-endpoints.md
- app/src/App.tsx
- Implementation source record in evidence.md

## 17. MQTT interoperability update

MQTT is selectable in build.json. An IN endpoint subscribes into a typed cache; OUT publishes supplied JSON arguments. Connections are reusable broker IDs. This first implementation uses MQTT 3.1.1 / QoS 0, two brokers maximum and 1024-byte payloads. There is no implicit request/reply, wildcard topic subscription, broker implementation or offline command replay. TLS verifies a supplied CA and hostname. Retained input/output is explicit opt-in. A local send is not proof of remote actuation. Host and mocked UI validation are distinct from broker/radio/TLS bench acceptance.

Source basis:
- firmware/docs/mqtt-endpoints.md
- firmware/src/transports/catalog.json
- firmware/src/transports/mqtt/prakiva_mqtt_provider.cpp
- app/src/components/MqttConnectionsPanel.tsx

## 18. Engineering workflow update

These features extend the engineering workflow. Standard workflows remain configurable without code; custom calculations and sequences use Lua. The hardware view derives active bindings, uses display names and pin numbers where published, and caches its model across dashboard view changes. It is a schematic rather than a board wiring drawing. The inspector separates captured data, derived input preparation and policy previews; it does not secretly dispatch physical actions. Build selection chooses capabilities, not a locked production-only access mode. Controlled pilot evidence and hardware reliability testing remain necessary.

Source basis:
- app/docs/quick-start.md
- app/docs/scripting-assistance.md
- app/docs/debugger.md
- app/docs/hardware-view.md
- firmware/products/BUILD_AND_RECOVERY.md