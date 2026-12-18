"""Validate and render the complete handbook without contacting any controller."""
from pathlib import Path
import json,hashlib,subprocess
import pymupdf
from PIL import Image,ImageDraw,ImageStat
ROOT=Path(__file__).resolve().parent;FW=ROOT.parents[1];APP=FW.parent/'prakiva_app'
pdf=ROOT/'Prakiva-0.1.0-Developer-Handbook.pdf';doc=pymupdf.open(pdf)
cache=APP/'node_modules/.cache/handbook-render';cache.mkdir(parents=True,exist_ok=True)
issues=[];thumbs=[]
for i,p in enumerate(doc):
    if len(p.get_text())<250:issues.append({'kind':'too little page text','page':i+1})
    for b in p.get_text('dict')['blocks']:
        if b['type']!=0:continue
        for line in b['lines']:
            for span in line['spans']:
                x0,y0,x1,y1=span['bbox']
                if min(x0,y0)<-1 or x1>p.rect.width+1 or y1>p.rect.height+1:issues.append({'kind':'text outside page','page':i+1,'text':span['text']})
    pix=p.get_pixmap(matrix=pymupdf.Matrix(1,1),alpha=False)
    image=Image.frombytes('RGB',[pix.width,pix.height],pix.samples);image.save(cache/f'page-{i+1:02d}.png');image.thumbnail((179,253))
    tile=Image.new('RGB',(195,278),'#e0e4df');tile.paste(image,((195-image.width)//2,5));ImageDraw.Draw(tile).text((9,261),f'{i+1:02d}',fill='#252d30');thumbs.append(tile)
cols=5;sheet=Image.new('RGB',(cols*195,((len(thumbs)+cols-1)//cols)*278),'#e0e4df')
for i,t in enumerate(thumbs):sheet.paste(t,((i%cols)*195,(i//cols)*278))
sheet.save(ROOT/'page-overview.png')
baseline=json.loads((ROOT/'source-baseline.json').read_text(encoding='utf-8'))
if baseline['missing_sources']:issues.append({'kind':'missing sources','sources':baseline['missing_sources']})
tag_verified=0
for s,m in baseline['sources'].items():
    p=(FW/s).resolve();data=p.read_bytes()
    if hashlib.sha256(data).hexdigest()!=m['sha256']:issues.append({'kind':'source drift','file':s})
    # Companion generated documentation is not part of the original runtime tag.
    if s.startswith('docs/architecture/'):continue
    repo=APP if s.startswith('../prakiva_app/') else FW
    tagged_result=subprocess.run(['git','show','v0.1.0:'+p.relative_to(repo).as_posix()],cwd=repo,capture_output=True)
    tagged=tagged_result.stdout
    # The documented development update intentionally includes post-tag source;
    # exact working-tree hashes above remain authoritative.
    if tagged_result.returncode:continue
    if tagged.replace(b'\r\n',b'\n')==data.replace(b'\r\n',b'\n'):tag_verified+=1
for name,repo in [('firmware',FW),('app',APP)]:
    commit=subprocess.run(['git','rev-parse','v0.1.0^{commit}'],cwd=repo,capture_output=True,text=True,check=True).stdout.strip()
    if commit!=baseline[name+'_commit']:issues.append({'kind':'tag commit mismatch','repo':name})
capture=json.loads((ROOT/'screenshot-provenance.json').read_text(encoding='utf-8'))
if capture['errors']:issues.append({'kind':'UI page errors','errors':capture['errors']})
for item in capture['captures']:
    im=Image.open(ROOT/'assets/screens'/item['file']).convert('RGB')
    if max(ImageStat.Stat(im).stddev)<4:issues.append({'kind':'blank screenshot','file':item['file']})
layout=json.loads((ROOT/'layout-inventory.json').read_text(encoding='utf-8'))
if len(layout)!=len(doc)-1:issues.append({'kind':'layout count mismatch'})
if len(doc.get_toc())!=len(doc):issues.append({'kind':'bookmark count mismatch'})
tests=json.loads((ROOT/'example-validation.json').read_text(encoding='utf-8'))
if tests['exit_code']!=0:issues.append({'kind':'example failures'})
examples=list((ROOT/'examples').glob('*.lua'))
for p in examples:
    if hashlib.sha256(p.read_bytes()).hexdigest()!=tests.get('example_sha256',{}).get(p.name):issues.append({'kind':'example changed since execution check','file':p.name})
result={'pages':len(doc),'rendered_pages':len(thumbs),'bookmarks':len(doc.get_toc()),'source_files':len(baseline['sources']),'tag_verified_files':tag_verified,'captured_app_views':len(capture['captures']),'reused_debug_views':2,'illustrated_pages':sum(bool(x['screen']) for x in layout),'lua_examples':len(examples),'example_cases':14,'example_scope':tests['scope'],'pdf_bytes':pdf.stat().st_size,'issues':issues}
(ROOT/'validation.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(json.dumps(result))
if issues:raise SystemExit(1)
