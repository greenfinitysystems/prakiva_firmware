> Revised 17 December 2026: 0.1.0 baseline plus the current development update.
> Includes optional MQTT, build selection/recovery, guided assistance and the hardware schematic.
> This does not declare or retag a release. Source generators remain the editable masters.

# Prakiva 0.1.0 — Developer & User Handbook

Open **Prakiva-0.1.0-Developer-Handbook.pdf** for the illustrated guide.

It follows the executive presentation and architecture book's charcoal, warm-white
and green palette, with two-column explanations, focus screenshots, workflow
diagrams, code panels, tables, page numbers and PDF bookmarks.

## Contents and companion files

- Quick start: Windows firmware installation, adoption, ownership, Wi-Fi/time,
  first calculated reading and the Accept / Save Locally / Apply / Reboot workflow.
- App workflows: dashboard, themes, sensors, gauges/calibration, actuator channels,
  curves, events, functions, procedures, HTTP and the two-controller BLE workshop.
- Lua reference and ten copyable examples, including status checks, random test
  data, volume calculation, command conversion and cooperative LED sequences.
- Debugging, diagnostics, reports, applied-configuration backup/restore,
  product-driver scaffolding, Android builds, OTA keys/signing and troubleshooting.

`handbook.md` is the readable generated text. `handbook_content.py` owns the editable
content; `build_handbook.py` owns layout and exports the PDF, Markdown, example files
and `Prakiva-0.1.0-Handbook-Examples.zip`. `examples/README.md` lists permissions and
return declarations. `page-overview.png` previews every page.

## Screenshot provenance

`assets/screens/` retains full captures; `assets/focus/` contains crop-only views
used in the PDF. `capture_screens.mjs` renders the app against
`capture-fixture.json`, a synthetic workshop model. Requests to physical controllers
are intercepted; external network requests are blocked. Capture refuses ordinary
mutating set/invoke/start operations. UI page errors are recorded in
`screenshot-provenance.json`. This is a documentation capture, not an end-to-end
hardware acceptance suite.

The debugger full/detail screenshots reuse the actual-app, synthetic-data captures
from `docs/executive-presentation/assets/`. Those came from the app debugger browser
suite at the original baseline. New MQTT, Hardware, Quick Start and scripting captures
come from the current app browser suites; their source is recorded in provenance. The logo and Noto Sans fonts come from the existing product
assets; the font license is included. No new generated UI or fabricated screenshot
controls are used. Focus images are only cropped/resized, never redrawn.

## Rebuild on Windows

From the firmware root, with the sibling app checkout and existing architecture /
executive asset directories available:

```powershell
python -m pip install reportlab pymupdf Pillow
python docs/developer-handbook/build_handbook.py
python docs/developer-handbook/validate_handbook.py
```

This workspace already has the Python packages in an ignored cache:

```powershell
$env:PYTHONPATH = Join-Path (Resolve-Path ../prakiva_app) 'node_modules/.cache/presentation-python'
python docs/developer-handbook/build_handbook.py
python docs/developer-handbook/validate_handbook.py
```

Optional fresh screenshot capture: start the app locally on `127.0.0.1:5224`, then
run `node docs/developer-handbook/capture_screens.mjs` from the firmware root.
`PRAKIVA_UI_URL`, `PRAKIVA_BROWSER` and `PRAKIVA_PLAYWRIGHT_MODULE` can override the
local URL, Chromium/Edge executable and existing Playwright installation. The
workspace default resolves Playwright from the app's ignored
`node_modules/.cache/handbook-browser/node_modules/playwright` tools installation.
No Playwright dependency was added to the app package.

## Verification scope

`source-baseline.json` records the firmware/app tag commits and cited file hashes.
`validate_handbook.py` renders every page and checks text bounds, bookmarks,
evidence paths, screenshot coverage and example result evidence.

`python docs/developer-handbook/validate_examples.py` compiles the **production Lua
engine** with a synthetic read/command/action host and runs 14 cases over all ten
published Lua examples. It checks normal outputs, invalid-source behavior,
clamping/fallback, clock invalidity, yields and the blink command sequence. It uses
the project's pinned Lua sources and cached host compiler, so first build the
firmware to populate `.pio/runtime-sources/` and library dependencies.

The example check does not test physical GPIO, network delivery, configuration
admission, driver ownership or ESP32 timing. Those remain commissioning tasks.
No app/firmware runtime source, release identity, signing key or live controller was
changed for the handbook. The architecture document's procedure-image wording was
corrected to state that each resume reads the latest completed process image.

The current development handbook has 70 pages, including optional build selection,
MQTT broker/IN/OUT setup, scripting assistance and the cached Hardware schematic.
