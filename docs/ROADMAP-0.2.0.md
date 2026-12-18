# Prakiva 0.2.0 roadmap

Agreed direction: 16 December 2026. Applies to the firmware and companion app.
The sections below define planned outcomes; implementation evidence and remaining
acceptance work are recorded at the end. This is not a release-date commitment.

## Release goal

A new user can build a local automation, understand why it behaves as it does,
and recover from configuration mistakes without assistance from the platform's
authors. Preserve the existing coherent-image, declared-dependency and channel
ownership model while improving the complete experience.

Prakiva is the platform. Hardware maps, device drivers and application-specific
models belong to products. Examples and templates must identify their assumptions.

## Delivery order and acceptance criteria

### 1. Actionable validation and navigation

- Explain which object/field failed and why, including relevant references and types.
- Provide **Open and fix** navigation to the affected editor with controller context.
- Preserve draft edits when validation or controller communication fails.
- Acceptance: users can resolve missing references, incompatible types and invalid
  policy settings without manually searching every configuration page.

### 2. Apply review and activation status

- Show the changes being applied and distinguish local draft, controller-saved
  configuration and active runtime.
- Identify changes that activate live versus those requiring explicit reboot.
- Keep pending activation visible after an acknowledged save; resolve uncertain
  results through revision/read-back information.
- Acceptance: users can explain what was saved, what is running and the next action
  required after successful, rejected, conflicted or interrupted Apply.

### 3. Explain current actuator behavior

- Provide an on-demand channel inspector showing the last evaluated input and its
  quality, policy decision, desired command, procedure ownership and delivery result.
- Explain safe fallback, stale data, suppressed dispatch and pending delivery in
  plain language; include evaluation/snapshot timing.
- Reuse bounded recorded evaluation information rather than acquiring data during
  inspection or continually polling every dashboard tile.
- Acceptance: a user can distinguish "policy requests OFF", "procedure owns this
  output" and "ON requested but delivery pending".

### 4. Guided creation workflows

- Start from goals: display a measurement, display a calculated measurement, control
  an output, run a sequence, or connect another controller.
- Guide creation and binding of the necessary existing objects; keep them editable
  through the normal Controls, Resources and Connectivity screens afterward.
- Acceptance: a new user can create a calculated sensor and a controlled bench
  output without first learning the full object model.

### 5. Script authoring assistance

- Offer reference insertion using actual controller IDs, fields and types.
- Offer explicit dependency additions for user review; preserve declared access
  rather than silently inferring runtime permissions.
- Provide syntax feedback, return-table starters, small examples and explicit
  conversion suggestions for incompatible input/command types.
- Acceptance: a user can select a valid input, declare its dependency, return the
  intended fields and diagnose a script mistake from the editor.

### 6. Reusable automation templates

- Reuse calculations, procedures and automation patterns with declared inputs,
  outputs, units, permissions and hardware assumptions.
- Require a binding review that maps template references to the destination
  controller's available objects and capabilities.
- Acceptance: a template can be reused on a differently named model without hidden
  references to the original product, pins or controller.

### 7. Focused hardware starter library

- Select a small set of common input/output drivers according to pilot needs.
- Supply working declarations, wiring examples, supported settings and failure
  behavior for each selected driver.
- Keep product-specific dependencies out of unrelated product builds.
- Acceptance: an unfamiliar developer can integrate a documented device and verify
  normal, disconnected and startup behavior using the supplied material.

## Pilot feedback and completion evidence

- Have someone unfamiliar with Prakiva build an automation/product using the app
  and handbook; record where assistance is needed.
- Measure time to first working reading/output, successful recovery from a
  configuration error, and understanding of saved-versus-active state.
- Exercise power loss, invalid sensors, unavailable peers, procedure cleanup and
  update recovery on the relevant hardware; retain diagnostics and reproduction steps.
- Update the handbook and architecture alongside changed workflows/contracts.
- Establish the baseline before setting numerical usability targets.

## Scope discipline

First implementation cycle: priorities 1-3, followed by guided creation and script
assistance. Templates and driver coverage complete the broader release goals.
This sequence can be adjusted using pilot evidence.

Additional transports such as MQTT, a desktop package, more themes, general hot
reload and a separate restricted deployment profile remain separate proposals;
they are not prerequisites for this usability-focused release. This roadmap does
not change release versions, OTA sequences or signing keys.

## Implementation evidence, 16 December 2026

Guided Quick Start creation and offline Lua assistance (controller-aware completion,
explicit declaration prompts, reference insertion, local checks and theme-aware syntax
colouring) are implemented in the app; remaining usability acceptance still needs pilot
feedback. Item 7 now has a build-selection foundation: per-product build.json, generated
factory/source/library selection, optional BLE, mandatory HTTP/RTC, capability ceilings
and an HTTP-only bare profile. Configuration conflicts enter owner-accessible Recovery
Mode with private export, quarantine, one-boot bypass and separate reboot. This does not
claim hundreds of drivers or complete the broader starter-library/wiring coverage goal.
See products/BUILD_AND_RECOVERY.md and the app's docs/quick-start.md,
docs/scripting-assistance.md and docs/configuration-recovery.md.

## Current progress assessment, 16 December 2026

| Goal | Evidence/status | Remaining work |
| --- | --- | --- |
| 1. Actionable validation/navigation | Validation and owner-accessible recovery exist | Review complete object/field error routing and Open and fix navigation |
| 2. Apply review/activation | Apply preview and saved/active revision handling exist | Verify the full success/conflict/interruption experience with unfamiliar users |
| 3. Explain actuator behavior | Guided debug object inspector, source/back navigation, recorded decision explanations and preview comparisons implemented | Review ordinary live channel explanations and independent-user acceptance |
| 4. Guided creation | Seven Quick Start workflows implemented | Independent-user acceptance and real-device coverage |
| 5. Script assistance | Controller-aware completion, insertion, declarations, local checks and syntax colouring implemented | Independent-user acceptance; checks are advisory, not a full Lua language server |
| 6. Reusable templates | Quick Start recipes provide starting patterns | Portable automation packages and explicit destination binding review remain open |
| 7. Starter library | Platform/custom driver catalogues, selective builds and HTTP/BLE transport providers implemented | More pilot-selected devices, settings documentation, wiring examples and bench evidence |

Configuration recovery, selective source/dependency discovery, and reusable transport
providers strengthen extensibility and repair without changing the automation object model.
Native procedure registration now follows one predictable product entry point. These are
foundations, not evidence of broader driver coverage or completion of pilot acceptance.
A synthetic third provider is a host test, not an implemented MQTT transport.

Prioritize reusable templates, independent-user trials, and targeted fixes to the observed
validation/activation/inspection gaps. Do not infer a completion percentage or release
readiness from implemented code alone. The new BLE/provider work still needs real-device
regression testing. No release version, signing key or OTA sequence is changed here.

## Debug assistance evidence, 17 December 2026

The app adds guided inspection using the existing firmware traces: functions, events,
actuator channels, frozen sensors/endpoints and procedure declarations. Source/back
navigation is read-only. Recorded reads are distinguished from declarations; stale
results and isolated tests retain their original meaning. Frozen state is not confused
with proposed commands, and named return fields are not mistaken for quality metadata.
This advances item 3 inside the debugger. It does not claim a new ordinary live inspector,
procedure simulation, line stepping, portable templates or completed pilot acceptance.

## 17 December development update: connectivity and usability

Implemented optional MQTT transport selection, stable broker connections in Connectivity,
typed MQTT IN caches and publish-only OUT endpoints. Current ceiling is MQTT 3.1.1 /
QoS 0, two brokers and 1024-byte payloads, with verified TLS and retained flags opt-in.
Full/HTTP-only builds and deterministic contract/cache tests pass; broker, TLS, radio
coexistence and heap/OTA stress acceptance remain physical bench tasks.

Recent app work includes guided creation, Lua completion/highlighting, dependency-aware
debug inspection, per-controller debugger isolation and the cached active Hardware
schematic. The executive briefing, architecture book and handbook now include these
development additions. No new release tag is declared.
