# Executive briefing — evidence and claim boundaries

Prepared 15 December 2026 against the annotated `v0.1.0` tags. `firmware/` below means
this repository; `app/` means the sibling `prakiva_app` repository. These are source
references, not independent deployment certifications.

Resolved firmware commit: `d97279008800281dadf5794800376d077391d8c0`.
Resolved app commit: `f181ade6a8e7015669b3b07ef9a6d6a32c17b6dc`.

| Slides | Claim or distinction | Owning evidence |
| --- | --- | --- |
| 1–3, 6 | Local runtime; no mandatory app server/cloud for local control | `firmware/src/main.cpp`, `firmware/src/scheduler/prakiva_scheduler.cpp`; app local API in `app/src/services/controller-api.ts` |
| 3 | Current ESP32-S3 target and N16R8 configuration | `firmware/platformio.ini` |
| 4 | Unified local app workflow and saved-controller session reuse | `app/src/App.tsx`, `app/src/pages/Home.tsx`, `app/src/services/controller-session-store.ts` |
| 5–6 | Functions consume a process image without acquiring new data | `firmware/src/scripting/prakiva_lua_engine.cpp`, `firmware/docs/scripting.md`, `firmware/docs/events.md` |
| 5 | Sampled events and channel policies | `firmware/docs/events.md`, `firmware/docs/actuator-channels.md`, `firmware/src/scheduler/prakiva_scheduler.cpp` |
| 5, 15 | Yielding Lua/native procedures and owned output channels | `firmware/src/scripting/prakiva_procedures.cpp`, `firmware/docs/procedures.md`, `firmware/docs/native-procedures.md` |
| 7 | HTTP GET/POST and compatible BLE JSON endpoints; initiator defines IN/OUT | `firmware/include/product/prakiva_endpoint_contract.h`, `firmware/docs/endpoints.md`, `firmware/docs/ble-endpoints.md` |
| 7 | Stable saved BLE identity and peer replacement without endpoint renaming | `app/src/components/BleConnectionsPanel.tsx`, `firmware/docs/ble-endpoints.md` |
| 7, 9 | Developer-approved hardware catalogue and product-owned drivers | `firmware/products/BOARD_BUILDER.md`, `firmware/include/product/prakiva_hardware_contract.h`, `firmware/products/START_HERE.md` |
| 8 | Frozen-image debugging, normal control paused, existing outputs held | `firmware/src/core/prakiva_debug.cpp`, `firmware/docs/debugger.md`, `app/docs/debugger.md` |
| 9 | Selected product directory, separate product profiles and extensions | `firmware/platformio.ini`, `firmware/scripts/build_product.py`, `firmware/products/bare/`, `firmware/products/aquarium/` |
| 11 | Owner authentication and optional phone biometrics | `firmware/docs/authentication.md`, `app/src/services/controller-biometric-vault.ts`, `app/src/pages/ControllerLogin.tsx` |
| 11 | Diagnostics, retained boot logs and offline PDF report export | `firmware/docs/system-diagnostics.md`, `app/docs/reports.md` |
| 11, 16 | Product-specific public trust anchor, external private key, signed OTA and trial handling | `firmware/products/RELEASING.md`, `firmware/include/core/prakiva_firmware_identity.h` |
| 15 | Tiles/list/dependency-graph views are inspection and arrangement, not a visual flow editor | `app/src/components/controller-dashboard/DashboardViews.tsx`, `app/src/services/dashboard-diagram.ts` |

## Interpretive statements, not measured outcomes

The delivery-effort, deployment-footprint, maintainability and diagnostic benefits
are architectural rationale. No customer ROI, uptime percentage, execution latency,
deployment-time saving or installed fleet size is asserted. Candidate application
settings and the three-gate pilot plan are proposals, not customer case studies.
The aquarium and bare-board products are the concrete source examples.

## Explicit boundaries

- Local operation still needs the chosen hardware, power, drivers and connectivity.
  Remote-service dependencies need their own network/freshness/fallback design.
- A completed process image is not simultaneous physical sampling of all remote peers.
  Procedures yield cooperatively; no hard real-time precision is claimed.
- BLE expects the documented Prakiva JSON GATT service. It is not universal BLE
  profile interoperability. Saved peers, link slots and message sizes are bounded.
- Debug mode holds physical outputs. Explicit debug acquisition/OUT tests can cause
  real network/read interactions. Shadow policy evaluation is not physical execution.
- App access control and signed application OTA are not blanket network encryption,
  ESP32 Secure Boot or protection against an unrestricted physical USB attacker.
- The bare/aquarium build split is not the proposed lean, locked-runtime profile.
  Optional native MQTT is a development addition; I2C endpoints and central fleet management are not current claims.
- A platform-wide distribution license was not found in the inspected firmware root;
  the Lua third-party license does not establish platform licensing. Commercial terms,
  support ownership and product-specific qualification need explicit agreement.

## Documentation drift handled during preparation

Some older paragraphs in existing scripting/component reference files predate later
features (for example, an early statement that procedures are future work). This deck
uses the implemented procedure runtime, current app routes and the dedicated procedure,
event, hardware and release contracts to resolve those conflicts. The source reference
files were not silently rewritten as part of the presentation task. Reconciliation
belongs in the upcoming detailed architecture and user/developer handbook work.

## UI and image provenance

App captures use the actual app with synthetic browser-test controller responses.
No image is presented as a real customer deployment, and no displayed reading is used
as performance evidence. The concept artwork is reused from the app's generated
landing assets, with original prompts in `app/docs/landing-page.md`.

## 17 December 2026 development update

Slides 17?18 and updated connection/boundary descriptions follow current working-tree
source, beyond the original 0.1.0 tags. See docs/mqtt-endpoints.md and app docs/quick-start.md,
scripting-assistance.md, debugger.md and hardware-view.md. MQTT is optional and uses
a broker; no cloud is required. Broker/TLS/radio acceptance remains a hardware check.
