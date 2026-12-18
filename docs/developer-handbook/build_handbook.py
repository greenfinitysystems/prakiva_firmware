"""Generate the illustrated handbook, editable Markdown and example bundle."""
from pathlib import Path
import hashlib, json, shutil, zipfile
from xml.sax.saxutils import escape
from PIL import Image
from reportlab.pdfgen import canvas
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import Paragraph,Table,TableStyle
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.colors import HexColor,white
from handbook_content import PAGES,EXAMPLES

HERE=Path(__file__).resolve().parent;FW=HERE.parents[1];APP=FW.parent/'prakiva_app'
ASSETS=HERE/'assets';SCREENS=ASSETS/'screens';FOCUS=ASSETS/'focus'
FOCUS.mkdir(exist_ok=True)
for file in ['NotoSans-Regular.ttf','NotoSans-Bold.ttf','LICENSE.txt','prakiva-logo.png']:
    shutil.copyfile(FW/'docs/architecture/assets'/file,ASSETS/file)
for target,original in [('debug','app-debug.jpg'),('debug-detail','app-debug-detail.jpg')]:
    src=FW/'docs/executive-presentation/assets'/original
    shutil.copyfile(src,SCREENS/(target+'.jpg'))
pdfmetrics.registerFont(TTFont('Noto',str(ASSETS/'NotoSans-Regular.ttf')))
pdfmetrics.registerFont(TTFont('NotoBold',str(ASSETS/'NotoSans-Bold.ttf')))
INK='#252D30';GREEN='#247A5A';MINT='#8FD3B8';PAPER='#F6F5F0';LIGHT='#E7EEE7';MUTED='#626F6B';LINE='#D5DDD6';DARK='#22282B'
W,H=595.276,841.89;M=42;CW=W-2*M;GAP=22;COL=(CW-GAP)/2
STYLES={
 'body':ParagraphStyle('body',fontName='Noto',fontSize=9.6,leading=14.2,textColor=HexColor(INK)),
 'heading':ParagraphStyle('heading',fontName='NotoBold',fontSize=11.1,leading=15,textColor=HexColor(GREEN)),
 'small':ParagraphStyle('small',fontName='Noto',fontSize=7.4,leading=10.4,textColor=HexColor(MUTED)),
 'table':ParagraphStyle('table',fontName='Noto',fontSize=8,leading=11,textColor=HexColor(INK)),
}
LAYOUT=[]
def para(c,text,x,y,width,style='body'):
    p=Paragraph(escape(text).replace('\n','<br/>'),STYLES[style]);_,h=p.wrap(width,1000);p.drawOn(c,x,y-h);return y-h
def screenfile(name):
    for suffix in ['.png','.jpg']:
        p=SCREENS/(name+suffix)
        if p.exists():return p
    raise FileNotFoundError('Missing screenshot: '+name)
def focus(name):
    im=Image.open(screenfile(name)).convert('RGB');w,h=im.size
    # Focus crops, never redraw or fabricate controls. Full originals remain included.
    regions={
      'mqtt':(0,.32,1,.98),
      'mqtt-in':(.055,.06,.945,.91),
      'mqtt-out':(.055,.06,.945,.91),
      'hardware':(0,.28,1,.98),
      'quick-start':(0,.12,1,.84),
      'scripting':(0,.08,1,.84),
      'controls-sensors':(.01,.35,.99,.93),
      'editor-functions':(.055,.08,.945,.47),
      'editor-procedures':(.055,.08,.945,.49),
      'editor-events':(.055,.08,.945,.49),
      'editor-endpoint':(.055,.08,.945,.49),
      'curve':(0,.40,1,.88),
      'curve-switch':(.02,.34,.98,.83),
      'sensor-instrument':(.01,.20,.99,.68),
      'sensor-default':(.01,.20,.99,.68),
      'debug':(0,.18,1,.68),
      'debug-detail':(0,0,1,1),
      'diagnostics-system':(0,.08,1,.57),
    }
    x0,y0,x1,y1=regions.get(name,(0,0,1,.49))
    im=im.crop((round(w*x0),round(h*y0),round(w*x1),round(h*y1)))
    out=FOCUS/(name+'.jpg');im.save(out,quality=91,optimize=True);return out
def flow(c,items,y):
    count=len(items);gap=10;bw=(CW-gap*(count-1))/count;bh=39
    for i,t in enumerate(items):
        x=M+i*(bw+gap);c.setFillColor(HexColor(LIGHT));c.setStrokeColor(HexColor(LINE));c.roundRect(x,y-bh,bw,bh,5,fill=1,stroke=1)
        p=Paragraph(escape(t),ParagraphStyle('f',fontName='NotoBold',fontSize=8,leading=10,alignment=1,textColor=HexColor(GREEN)));_,h=p.wrap(bw-9,100);p.drawOn(c,x+4.5,y-bh/2-h/2)
        if i<count-1:
            c.setStrokeColor(HexColor(GREEN));c.line(x+bw,y-bh/2,x+bw+gap-2,y-bh/2);c.line(x+bw+gap-5,y-bh/2+2,x+bw+gap-2,y-bh/2);c.line(x+bw+gap-5,y-bh/2-2,x+bw+gap-2,y-bh/2)
    return y-bh-16
def frame(c,p,num,total):
    c.setFillColor(HexColor(PAPER));c.rect(0,0,W,H,fill=1,stroke=0);c.setFillColor(HexColor(GREEN));c.rect(M,H-44,24,3,fill=1,stroke=0);c.setFont('NotoBold',8);c.drawString(M+33,H-44,'P R A K I V A  /  DEVELOPER HANDBOOK');c.setFillColor(HexColor(MUTED));c.setFont('Noto',7.5);c.drawRightString(W-M,H-44,p['part'].upper());c.setStrokeColor(HexColor(LINE));c.line(M,47,W-M,47);c.setFont('Noto',7);c.drawString(M,32,'0.1.0  /  17 DECEMBER 2026');c.drawRightString(W-M,32,f'{num:02d} / {total:02d}')
def render(c,p,num,total):
    frame(c,p,num,total);c.bookmarkPage(f'p{num}');c.addOutlineEntry(p['title'],f'p{num}',0,False)
    title=Paragraph(escape(p['title']),ParagraphStyle('title',fontName='NotoBold',fontSize=24,leading=28,textColor=HexColor(INK)));_,th=title.wrap(CW,100);title.drawOn(c,M,H-79-th)
    y=para(c,p['subtitle'],M,H-88-th,CW,'small')-16
    if p.get('flow'):y=flow(c,p['flow'],y)
    if p.get('screen'):
        img=focus(p['screen']);im=Image.open(img);iw,ih=im.size
        dh=min(235,CW*ih/iw);dw=dh*iw/ih;x=M+(CW-dw)/2
        c.setFillColor(white);c.setStrokeColor(HexColor(LINE));c.roundRect(x-3,y-dh-3,dw+6,dh+6,5,fill=1,stroke=1)
        c.drawImage(str(img),x,y-dh,dw,dh);y-=dh+12
        y=para(c,'APP VIEW / actual interface, demonstration data / focus crop',M,y,CW,'small')-13
    if p.get('code'):
        lines=p['code'].splitlines();maxlen=max(map(len,lines));fs=min(8.6,(CW-25)/(maxlen*.6));leading=fs*1.4
        ch=len(lines)*leading+26;c.setFillColor(HexColor(DARK));c.roundRect(M,y-ch,CW,ch,6,fill=1,stroke=0)
        c.setFillColor(HexColor('#DDECE3'));c.setFont('Courier',fs)
        for i,line in enumerate(lines):c.drawString(M+12,y-17-i*leading,line)
        y-=ch+17
    if p.get('table'):
        data=[[Paragraph(escape(str(t)),STYLES['table']) for t in row] for row in p['table']]
        n=len(data[0]);widths=[CW/n]*n
        if n==2:widths=[CW*.40,CW*.60]
        tab=Table(data,colWidths=widths);tab.setStyle(TableStyle([('VALIGN',(0,0),(-1,-1),'TOP'),('BACKGROUND',(0,0),(-1,0),HexColor(LIGHT)),('TOPPADDING',(0,0),(-1,-1),5),('BOTTOMPADDING',(0,0),(-1,-1),5),('LINEBELOW',(0,0),(-1,-1),.35,HexColor(LINE))]));_,hh=tab.wrap(CW,1000);tab.drawOn(c,M,y-hh);y-=hh+17
    heights=[]
    for h,t in p['sections']:
        heights.append(Paragraph(escape(h),STYLES['heading']).wrap(COL,900)[1]+Paragraph(escape(t),STYLES['body']).wrap(COL,900)[1]+20)
    split=min(range(1,len(heights)),key=lambda n:abs(sum(heights[:n])-sum(heights[n:]))) if len(heights)>1 else 1
    bottom=y
    for i,sections in enumerate([p['sections'][:split],p['sections'][split:]]):
        cy=y;x=M+i*(COL+GAP)
        for h,t in sections:cy=para(c,h,x,cy,COL,'heading')-5;cy=para(c,t,x,cy,COL)-15
        bottom=min(bottom,cy)
    if p.get('note'):
        pp=Paragraph(escape(p['note']),STYLES['small']);_,hh=pp.wrap(CW-24,800);bottom-=9;c.setFillColor(HexColor(LIGHT));c.roundRect(M,bottom-hh-20,CW,hh+20,5,fill=1,stroke=0);pp.drawOn(c,M+12,bottom-hh-10);bottom-=hh+20
    sourcekeys=' / '.join(dict.fromkeys(Path(s).name.replace('prakiva_','') for s in p['sources']))
    para(c,'SOURCE  '+sourcekeys,M,76,CW,'small')
    if bottom<91:raise RuntimeError(f'Overflow page {num}: {p["title"]}; bottom {bottom:.1f}')
    LAYOUT.append({'page':num,'title':p['title'],'content_bottom':round(bottom,2),'screen':p.get('screen')})
    c.showPage()
def navigation():
    groups=[]
    for i,p in enumerate(PAGES,3):
        if not groups or groups[-1][0]!=p['part']:groups.append([p['part'],i,i])
        else:groups[-1][2]=i
    return dict(part='Reader map',title='Find your next step',subtitle='Follow the quick start, or jump directly to the tool you need.',sections=[('Read by task','Follow Quick Start, then Controls and Resources. Page numbers match the PDF; bookmarks open each topic.'),('Use the examples','Use examples/ with matching IDs, dependencies and permissions. Screenshots show real app controls with synthetic data.')],table=[['Chapter','Pages']]+[[part,str(a) if a==b else f'{a}-{b}'] for part,a,b in groups],sources=['../prakiva_app/src/App.tsx','products/START_HERE.md'])
def build():
    pages=[navigation()]+PAGES;total=len(pages)+1
    pdf=HERE/'Prakiva-0.1.0-Developer-Handbook.pdf';c=canvas.Canvas(str(pdf),pagesize=(W,H),pageCompression=1)
    c.setTitle('Prakiva 0.1.0 | Developer & User Handbook');c.setAuthor('Prakiva');c.setSubject('Quick start, app workflows, Lua reference, examples, connected controllers and troubleshooting')
    c.setFillColor(HexColor(DARK));c.rect(0,0,W,H,fill=1,stroke=0);c.setFillColor(HexColor(GREEN));c.rect(0,0,12,H,fill=1,stroke=0)
    c.drawImage(str(ASSETS/'prakiva-logo.png'),W-200,H-197,150,110,preserveAspectRatio=True,mask='auto')
    c.setFillColor(HexColor(MINT));c.setFont('NotoBold',11);c.drawString(M,H-87,'P R A K I V A');c.setFont('Noto',9);c.drawString(M,H-110,'DEVELOPER & USER HANDBOOK / 0.1.0')
    c.setFillColor(white);c.setFont('NotoBold',42);c.drawString(M,505,'From first reading');c.drawString(M,451,'to a working system.')
    st=ParagraphStyle('cover',fontName='Noto',fontSize=14,leading=23,textColor=HexColor('#DCE5DF'));p=Paragraph('A practical guide to configuring, scripting, connecting<br/>and diagnosing your own local automation.',st);_,hh=p.wrap(CW,130);p.drawOn(c,M,350)
    for i,(a,b) in enumerate([('START','Connect, claim and commission'),('CREATE','Sensors, policies and Lua examples'),('EXTEND','Products, drivers and signed updates')]):
        yy=248-i*54;c.setStrokeColor(HexColor('#4A5652'));c.line(M,yy+25,W-M,yy+25);c.setFillColor(HexColor(MINT));c.setFont('NotoBold',8);c.drawString(M,yy+8,a);c.setFillColor(white);c.setFont('Noto',10);c.drawString(M+92,yy+8,b)
    c.setFillColor(HexColor('#BDCAC2'));c.setFont('Noto',8);c.drawString(M,55,'17 DECEMBER 2026 / PRACTICAL WORKFLOWS · REAL APP VIEWS · COPYABLE EXAMPLES');c.bookmarkPage('cover');c.addOutlineEntry('Prakiva handbook','cover',0,False);c.showPage()
    for i,p in enumerate(pages,2):render(c,p,i,total)
    c.save()
    (HERE/'layout-inventory.json').write_text(json.dumps(LAYOUT,indent=2),encoding='utf-8')
    prose=['# Prakiva 0.1.0 — Developer & User Handbook','Prepared 17 December 2026, Asia/Kolkata.','']
    for i,p in enumerate(pages,2):
        prose.extend([f'## {i:02d}. {p["title"]}',p['subtitle'],''])
        if p.get('screen'):prose.append(f'![Actual app view, synthetic data](assets/screens/{screenfile(p["screen"]).name})')
        if p.get('flow'):prose.append(' → '.join(p['flow']))
        if p.get('code'):prose.extend(['```',p['code'],'```',''])
        if p.get('table'):
            for n,row in enumerate(p['table']):
                prose.append('| '+' | '.join(row)+' |')
                if n==0:prose.append('| '+' | '.join(['---']*len(row))+' |')
        for h,t in p['sections']:prose.extend([f'### {h}',t,''])
        if p.get('note'):prose.append(p['note'])
        prose.append('Sources: '+', '.join(p['sources'])+'\n')
    (HERE/'handbook.md').write_text('\n'.join(prose),encoding='utf-8')
    examples=HERE/'examples';examples.mkdir(exist_ok=True)
    for name,src in EXAMPLES.items():(examples/name).write_text(src,encoding='utf-8')
    with zipfile.ZipFile(HERE/'Prakiva-0.1.0-Handbook-Examples.zip','w',zipfile.ZIP_DEFLATED) as z:
        for p in sorted(examples.iterdir()):z.write(p,'examples/'+p.name)
    sources={};missing=[]
    for s in sorted({s for p in PAGES for s in p['sources']}):
        p=FW/s
        if not p.exists():missing.append(s);continue
        data=p.read_bytes();sources[s]={'sha256':hashlib.sha256(data).hexdigest(),'lines':len(data.splitlines())}
    baseline={'firmware_commit':'d97279008800281dadf5794800376d077391d8c0','app_commit':'f181ade6a8e7015669b3b07ef9a6d6a32c17b6dc','tag':'v0.1.0','prepared':'2026-12-17','reference_basis':'development update after v0.1.0','timezone':'Asia/Kolkata','sources':sources,'missing_sources':missing}
    (HERE/'source-baseline.json').write_text(json.dumps(baseline,indent=2),encoding='utf-8')
    print(json.dumps({'pages':total,'bytes':pdf.stat().st_size,'examples':len(EXAMPLES),'missing_sources':missing}))
if __name__=='__main__':build()
