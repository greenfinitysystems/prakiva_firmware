"""Render and inspect every PDF page; require no missing evidence paths."""
from pathlib import Path
import json, hashlib, subprocess
import pymupdf
from PIL import Image, ImageOps, ImageDraw
ROOT=Path(__file__).resolve().parent
pdf=ROOT/'Prakiva-0.1.0-Architecture.pdf'
doc=pymupdf.open(pdf)
cache=ROOT.parents[2]/'prakiva_app/node_modules/.cache/architecture-render'
cache.mkdir(parents=True,exist_ok=True)
issues=[]; thumbs=[]; sizes=[]; local_differences=[]
for i,page in enumerate(doc):
    blocks=page.get_text('dict')['blocks']
    for block in blocks:
        if block['type']!=0:continue
        for line in block['lines']:
            for span in line['spans']:
                x0,y0,x1,y1=span['bbox']
                if min(x0,y0)<-1 or x1>page.rect.width+1 or y1>page.rect.height+1:
                    issues.append({'page':i+1,'kind':'text outside page','text':span['text']})
    pix=page.get_pixmap(matrix=pymupdf.Matrix(1,1),alpha=False)
    im=Image.frombytes('RGB',[pix.width,pix.height],pix.samples)
    im.save(cache/f'page-{i+1:02d}.png')
    im.thumbnail((179,253));tile=Image.new('RGB',(195,278),'#e0e4df');tile.paste(im,((195-im.width)//2,5));ImageDraw.Draw(tile).text((9,261),f'{i+1:02d}',fill='#252d30');thumbs.append(tile)
    sizes.append(len(page.get_text()))
cols=5;rows=(len(thumbs)+cols-1)//cols
sheet=Image.new('RGB',(cols*195,rows*278),'#e0e4df')
for i,im in enumerate(thumbs):sheet.paste(im,((i%cols)*195,(i//cols)*278))
sheet.save(ROOT/'page-overview.png')
baseline=json.loads((ROOT/'source-baseline.json').read_text(encoding='utf-8'))
if baseline['missing_sources']:issues.append({'kind':'missing source paths','paths':baseline['missing_sources']})
for source,meta in baseline['sources'].items():
    source_path=(ROOT.parents[1]/source).resolve()
    data=source_path.read_bytes()
    repo=ROOT.parents[2]/'prakiva_app' if source.startswith('../prakiva_app/') else ROOT.parents[1]
    relative=source_path.relative_to(repo).as_posix()
    tagged_result=subprocess.run(['git','show','v0.1.0:'+relative],cwd=repo,capture_output=True)
    tagged=tagged_result.stdout
    if meta.get('basis')=='v0.1.0':
        if hashlib.sha256(tagged).hexdigest()!=meta['sha256']:issues.append({'kind':'release source hash mismatch','source':source})
    elif hashlib.sha256(data).hexdigest()!=meta['sha256']:issues.append({'kind':'source drift','source':source})
    # Git stores LF while the working tree may use CRLF.
    if tagged.replace(b'\r\n',b'\n')!=data.replace(b'\r\n',b'\n'):local_differences.append(source)
for name in ['firmware','app']:
    repo=ROOT.parents[1] if name=='firmware' else ROOT.parents[2]/'prakiva_app'
    commit=subprocess.run(['git','rev-parse','v0.1.0^{commit}'],cwd=repo,capture_output=True,text=True,check=True).stdout.strip()
    if commit!=baseline[name+'_commit']:issues.append({'kind':'tag mismatch','repository':name})
layout=json.loads((ROOT/'layout-inventory.json').read_text(encoding='utf-8'))
assert len(layout)==len(doc)-1
assert min(sizes)>250
assert len(doc.get_toc())==len(doc)
diagrams=list((ROOT/'diagrams').glob('*.svg'))
result={'pages':len(doc),'rendered_pages':len(thumbs),'vector_figures':len(diagrams),'class_diagrams':sum('-class-' in p.name for p in diagrams),'use_case_diagrams':sum('-uc-' in p.name for p in diagrams),'bookmarks':len(doc.get_toc()),'embedded_fonts':sorted({f[3] for p in doc for f in p.get_fonts() if f[1]!='n/a'}),'source_files':len(baseline['sources']),'release_basis':'0.1.0 plus 17 December development update','working_tree_changes_included_in_reference':local_differences,'pdf_bytes':pdf.stat().st_size,'issues':issues}
(ROOT/'validation.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
print(json.dumps(result))
if issues:raise SystemExit(1)
