"""Check the exported briefing and optionally render all pages for visual review."""
from pathlib import Path
from argparse import ArgumentParser
from zipfile import ZipFile
import json
import xml.etree.ElementTree as ET

import pymupdf
from PIL import Image, ImageDraw
from pptx import Presentation

HERE = Path(__file__).resolve().parent
parser = ArgumentParser()
parser.add_argument('--render-dir', type=Path)
args = parser.parse_args()
pptx_file = HERE/'Prakiva-Executive-Briefing.pptx'
pdf_file = HERE/'Prakiva-Executive-Briefing.pdf'
deck = Presentation(pptx_file)
pdf = pymupdf.open(pdf_file)
assert len(deck.slides) == len(pdf) == 18
assert all(s.notes_slide.notes_text_frame.text.strip() for s in deck.slides)
assert sum(len(s.shapes) for s in deck.slides) > 250, 'Expected native editable graphics and text.'

out_of_bounds = []
thumbs = []
all_text = []
for i, page in enumerate(pdf):
    assert abs(page.rect.width/page.rect.height - 16/9) < .01
    all_text.append(page.get_text())
    for block in page.get_text('dict')['blocks']:
        for line in block.get('lines', []):
            for span in line['spans']:
                x0,y0,x1,y1 = span['bbox']
                if x0 < -.5 or y0 < -.5 or x1 > page.rect.width+.5 or y1 > page.rect.height+.5:
                    out_of_bounds.append((i+1, span['text'], span['bbox']))
    pix = page.get_pixmap(matrix=pymupdf.Matrix(1.6,1.6), alpha=False)
    image = Image.frombytes('RGB', [pix.width,pix.height], pix.samples)
    if args.render_dir:
        args.render_dir.mkdir(parents=True, exist_ok=True)
        image.save(args.render_dir/f'{i+1:02}.png')
    tile = Image.new('RGB', (500,302), '#e4e7e2')
    tile.paste(image.resize((480,270)), (10,22))
    ImageDraw.Draw(tile).text((12,4), f'{i+1:02}', fill='#34483a')
    thumbs.append(tile)
assert not out_of_bounds, out_of_bounds
assert all(len(text.strip()) > 100 for text in all_text)
assert 'Prakiva runtime' in all_text[2]
assert 'PLATFORM CAPABILITIES' in all_text[12]
assert all('0.1.0' not in text for text in all_text), 'Release version must not appear on slides.'
assert all('17 DEC' not in text and '2026' not in text for text in all_text), 'Fixed preparation dates must not appear on slides.'
assert 'Native MQTT' not in all_text[2], 'No invented transport on the core architecture slide.'

with ZipFile(pptx_file) as package:
    assert len([n for n in package.namelist() if n.startswith('ppt/notesSlides/notesSlide') and n.endswith('.xml')]) == 18
    # All figures are embedded rather than depending on a remote image URL.
    for name in package.namelist():
        if name.endswith('.rels'):
            root = ET.fromstring(package.read(name))
            assert not any(x.get('TargetMode') == 'External' and 'image' in x.get('Type','') for x in root)

overview = Image.new('RGB', (2000,1510), '#e4e7e2')
for i, tile in enumerate(thumbs):
    overview.paste(tile, ((i%4)*500,(i//4)*302))
overview.save(HERE/'slide-overview.png')
summary = {
    'slides':18, 'pdf_pages':18, 'speaker_note_sets':18,
    'editable_shapes':sum(len(s.shapes) for s in deck.slides),
    'out_of_bounds_pdf_text':0, 'external_image_dependencies':0,
    'pptx_bytes':pptx_file.stat().st_size, 'pdf_bytes':pdf_file.stat().st_size,
    'visual_review':'All pages rendered; preview in slide-overview.png. Automated bounds checks supplement visual review.'
}
(HERE/'validation.json').write_text(json.dumps(summary,indent=2),encoding='utf-8')
print(json.dumps(summary,indent=2))
