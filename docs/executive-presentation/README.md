> Video edition: the slides, footers and presentation metadata are version-neutral.
> The canonical files are Prakiva-Executive-Briefing.pptx and Prakiva-Executive-Briefing.pdf.
> Historical version-named exports are retained separately; use the canonical files below.
> Individual Full HD pages are in slides-png/ (slide-01.png through slide-18.png).

> Revised 17 December 2026: 0.1.0 baseline plus the current development update.
> Includes optional MQTT, build selection/recovery, guided assistance and the hardware schematic.
> This does not declare or retag a release. Source generators remain the editable masters.

# Prakiva 0.1.0 — Executive briefing

For technology leaders evaluating a local automation platform. Present the first
14 slides in roughly 12–15 minutes; slides 15–16 are optional discussion material.

- [Editable PowerPoint](Prakiva-Executive-Briefing.pptx)
- [Presentation PDF](Prakiva-Executive-Briefing.pdf)
- [Slide overview](slide-overview.png)
- [Presenter notes](speaker-notes.md) — also embedded in each PowerPoint slide
- [Source and claim evidence](evidence.md)

The narrative covers platform overhead, the local operating model, the integrated
app workflow, reusable automation concepts, connectivity, inspectability, product
extension, candidate pilots, maintenance and a bounded adoption proposal. The design
uses charcoal, warm white and green, native editable diagrams, and actual app captures.
No market statistics, customer results, savings percentages or performance guarantees
are invented. This is a development milestone pitch, not a public production release
or certification statement.

## Source snapshot

Historical baseline tags (the development update includes newer working-tree source):

| Repository | Tagged commit |
| --- | --- |
| Firmware | `d97279008800281dadf5794800376d077391d8c0` |
| App | `f181ade6a8e7015669b3b07ef9a6d6a32c17b6dc` |

This update includes optional MQTT and recent app workflows. Release identities and
signing keys are unchanged; no controller was flashed by the documentation build.

## Assets and screen provenance

`assets/` contains the exact local inputs needed to rebuild this deck. The logo is
the existing Prakiva logo. The four concept illustrations reuse the AI-generated
landing artwork already in the tagged app; generation provenance and prompts are
in the app's `docs/landing-page.md`. They are not photographs of a deployed system.

The Home and channel-editor captures come from the real app's browser checks at
this source revision. The debugger capture was regenerated from the actual tagged
app with `tools/check-debug-ui.mjs`, restricted to Aurora, desktop width and light
system mode. Controller responses are synthetic. No live controller was accessed,
reconfigured or actuated. The graph/inspector image is a crop of that capture.
Screens are explicitly labelled as demonstration data in the presentation/notes.

## Rebuild on Windows

The Python generator uses `python-pptx` and Pillow. The reviewer uses PyMuPDF.
LibreOffice is used only to export the editable deck to PDF. Segoe UI is resolved
from the installed Windows fonts; all assets are local. PowerPoint can also save
the `.pptx` as PDF directly after an edit.

For example, from this directory, using a disposable tools directory outside Git:

```powershell
$presentationTools = Join-Path $env:LOCALAPPDATA 'Prakiva/presentation-tools'
python -m pip install --target $presentationTools python-pptx pillow pymupdf
$env:PYTHONPATH = $presentationTools
python build_presentation.py
& 'C:\Program Files\LibreOffice\program\soffice.com' --headless --convert-to pdf --outdir . Prakiva-Executive-Briefing.pptx
python validate_presentation.py
python export_slides.py
```

`build_presentation.py` writes the PowerPoint, presenter notes and layout inventory.
`validate_presentation.py` checks slide/page counts, note coverage, PDF text bounds
and diagram/text editability, and regenerates the overview. Use `--render-dir` with
a disposable directory to render individual full-size slide previews for review.
The PowerPoint is the editable presentation; changing the PDF alone will not update it.

## Delivery checks

The generated deck has 18 slides and 18 sets of presenter notes. Its exported PDF
has 18 landscape pages. All pages were rendered and reviewed; the text-bound check
finds no content outside page bounds. Diagram shapes and slide text remain editable
in the PowerPoint. Native PowerPoint rendering can vary slightly from LibreOffice;
the supplied PDF is the reviewed fixed-layout version.

For Clipchamp, import the PNGs in numeric order. Each is 1920 x 1080, with the original
slide composition preserved. Prakiva-Presentation-PNGs.zip contains all 18 images.
The existing narration still follows the same slide order.
