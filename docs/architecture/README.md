> Revised 17 December 2026: 0.1.0 baseline plus the current development update.
> Includes optional MQTT, build selection/recovery, guided assistance and the hardware schematic.
> This does not declare or retag a release. Source generators remain the editable masters.

# Prakiva 0.1.0 — architecture reference

Open **Prakiva-0.1.0-Architecture.pdf** for the illustrated firmware architecture book.
It uses the Prakiva charcoal, warm-white and green report palette, two-column prose,
full-width vector diagrams/tables, embedded Noto Sans fonts and PDF bookmarks.

The intended readers are architects, senior developers and system designers.
The executive presentation is in the adjacent `executive-presentation` directory.
The app/developer handbook is in the adjacent `developer-handbook` directory.

Revised **17 December 2026**: the 67-page book adds three UML use-case diagrams,
nine class diagrams and detailed UC-01 through UC-08 contracts. New reference pages
describe driver interfaces, registry ownership, capability resolution, endpoint
state, policy evaluators, image types, the Lua host/engine, native procedures and
events. Procedural modules are identified as function interfaces rather than
invented classes. Method lists are selected public operations; cited headers give
complete signatures and defaults.

The architecture describes the platform independently of any application product.
Product build inventories, peripheral-specific dependency lists, fixed pin maps and
developer workstation serial assignments are excluded. Hardware, history policy,
driver selection and signing identity are described as product/deployment contracts.
Flash capacities are explicitly labelled as the tagged reference target's layout.

## Editable files

- `build_architecture.py`: authored content, page composition and diagram generation.
- `architecture_reference.py`: use cases, interface/class descriptions and new UML diagrams.
- `class-reference.md`: generated standalone class/interface/use-case reference.
- `content.md`: generated readable text and diagram links.
- `diagrams/*.svg`: generated vector diagrams, usable independently.
- `source-baseline.json`: cited source hashes and exact release commits.
- `layout-inventory.json`: page titles and checked content boundaries.
- `validation.json` and `page-overview.png`: artifact validation and all-page overview.
- `assets/`: logo and embedded font files, with font license.

Source references are relative to the firmware root; `../prakiva_app` references
the sibling app repository. The implemented source is authoritative where older
developer notes describe superseded behavior. This document changes no runtime code.
The reference now includes the working-tree development update after `v0.1.0`.
Exact current source hashes are recorded; release tag commits remain historical context.

## Rebuild on Windows

Run from the firmware repository root, with Python and the following packages
available: `reportlab`, `pymupdf`, `Pillow`. The build also reads the sibling app's
report fonts and the adjacent executive presentation's prepared logo asset.

```powershell
python -m pip install reportlab pymupdf Pillow
python docs/architecture/build_architecture.py
python docs/architecture/validate_architecture.py
```

In this workspace the packages were installed into the ignored app cache instead
of changing either project's dependencies. To use that installation:

```powershell
$env:PYTHONPATH = Join-Path (Resolve-Path ../prakiva_app) 'node_modules/.cache/presentation-python'
python docs/architecture/build_architecture.py
python docs/architecture/validate_architecture.py
```

Validation renders every page, checks page text bounds, source paths/hashes,
bookmark count and authored layout boundaries. Full-size render images are written
only to the ignored app cache. Visual review remains necessary for diagram clarity.
No firmware compilation, flashing or hardware acceptance is implied by PDF validation.
