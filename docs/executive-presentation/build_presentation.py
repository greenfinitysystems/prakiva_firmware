"""Build the self-contained Prakiva executive briefing. See README.md for tooling."""
from pathlib import Path
import json
import textwrap

from PIL import Image, ImageFont
from pptx import Presentation
from pptx.util import Inches, Pt
from pptx.dml.color import RGBColor
from pptx.enum.shapes import MSO_SHAPE, MSO_CONNECTOR
from pptx.enum.text import PP_ALIGN, MSO_ANCHOR
from pptx.oxml.xmlchemy import OxmlElement

HERE = Path(__file__).resolve().parent
ASSETS = HERE / 'assets'
OUT = HERE / 'Prakiva-Executive-Briefing.pptx'
prs = Presentation()
prs.slide_width, prs.slide_height = Inches(13.333333), Inches(7.5)
prs.core_properties.title = 'Prakiva | Local automation, thoughtfully connected'
prs.core_properties.subject = 'Executive briefing and proposed technical pilot'
prs.core_properties.author = 'Prakiva'
prs.core_properties.keywords = 'Prakiva, local automation, ESP32, executive briefing'
prs.core_properties.comments = 'Version-neutral executive briefing. Demonstration UI data.'

BG = 'F6F5F0'
WHITE = 'FFFFFF'
INK = '252D30'
DARK = '22282B'
PANEL = '2E373A'
MUTED = '626F6B'
DMUTED = 'B6C3BD'
GREEN = '247A5A'
MINT = '8FD3B8'
SOFT = 'E7EEE7'
LINE = 'D5DDD6'
AMBER = 'DFB978'
FONT = 'Segoe UI'
FONT_FILES = {False: Path('C:/Windows/Fonts/segoeui.ttf'), True: Path('C:/Windows/Fonts/segoeuib.ttf')}
notes = []
inventory = []


def rgb(color):
    return RGBColor.from_string(color)


def shape(s, x, y, w, h, fill=None, stroke=None, radius=False, kind=None, alpha=None):
    q = s.shapes.add_shape(kind or (MSO_SHAPE.ROUNDED_RECTANGLE if radius else MSO_SHAPE.RECTANGLE),
                           Inches(x), Inches(y), Inches(w), Inches(h))
    if fill:
        q.fill.solid()
        q.fill.fore_color.rgb = rgb(fill)
        if alpha is not None:
            c = q.fill._xPr.solidFill.srgbClr
            a = OxmlElement('a:alpha'); a.set('val', str(int(alpha * 100000))); c.append(a)
    else:
        q.fill.background()
    if stroke:
        q.line.color.rgb = rgb(stroke); q.line.width = Pt(1)
    else:
        q.line.fill.background()
    if radius:
        try: q.adjustments[0] = .055
        except (IndexError, ValueError): pass
    for effect in q._element.xpath('./p:style/a:effectRef'):
        effect.set('idx','0')
    q._element.spPr.append(OxmlElement('a:effectLst'))
    return q


def wrap(value, width, size, bold=False):
    font = ImageFont.truetype(str(FONT_FILES[bold]), round(size * 2))
    limit = width * 144 * .94
    result = []
    for para in str(value).split('\n'):
        line = ''
        for word in para.split():
            candidate = (line + ' ' + word).strip()
            if line and font.getlength(candidate) > limit:
                result.append(line); line = word
            else: line = candidate
        result.append(line)
    return result


def txt(s, value, x, y, w, h=None, size=20, color=INK, bold=False, align=None, leading=1.12):
    lines = wrap(value, w, size, bold)
    predicted = len(lines) * size / 72 * leading + .06
    if h is None: h = predicted
    if predicted > h + .12:
        raise ValueError(f'Text does not fit slide {len(prs.slides)}: {value!r}; need {predicted:.2f}, have {h:.2f}')
    box = s.shapes.add_textbox(Inches(x), Inches(y), Inches(w), Inches(h))
    tf = box.text_frame
    tf.clear(); tf.word_wrap = False
    tf.margin_left = tf.margin_right = tf.margin_top = tf.margin_bottom = 0
    for i, line in enumerate(lines):
        p = tf.paragraphs[0] if i == 0 else tf.add_paragraph()
        p.text = line
        p.font.name = FONT; p.font.size = Pt(size); p.font.bold = bold; p.font.color.rgb = rgb(color)
        p.line_spacing = leading
        p.space_before = p.space_after = Pt(0)
        if align is not None: p.alignment = align
    inventory.append({'slide':len(prs.slides),'text':str(value),'font_pt':size,'x':x,'y':y,'w':w,'h':h})
    return box


def line(s, x1, y1, x2, y2, color=LINE, width=1.4, arrow=False):
    q = s.shapes.add_connector(MSO_CONNECTOR.STRAIGHT, Inches(x1), Inches(y1), Inches(x2), Inches(y2))
    q.line.color.rgb = rgb(color); q.line.width = Pt(width)
    if arrow:
        end = OxmlElement('a:tailEnd'); end.set('type','triangle'); q.line._get_or_add_ln().append(end)
        if arrow == 'both':
            start = OxmlElement('a:headEnd'); start.set('type','triangle'); q.line._get_or_add_ln().append(start)
    return q


def photo(s, filename, x, y, w, h, focus=.5, contain=False):
    path = ASSETS / filename
    iw, ih = Image.open(path).size
    if contain:
        scale = min(w / iw, h / ih)
        ww, hh = iw * scale, ih * scale
        return s.shapes.add_picture(str(path), Inches(x + (w-ww)/2), Inches(y+(h-hh)/2), Inches(ww), Inches(hh))
    q = s.shapes.add_picture(str(path), Inches(x), Inches(y), Inches(w), Inches(h))
    a, target = iw/ih, w/h
    if a > target:
        crop = 1 - target/a
        q.crop_left = crop * focus; q.crop_right = crop * (1-focus)
    else:
        crop = 1 - a/target
        q.crop_top = crop/2; q.crop_bottom = crop/2
    return q


def pill(s, text, x, y, w, dark=False, color=None):
    shape(s,x,y,w,.34,PANEL if dark else SOFT,radius=True)
    txt(s,text,x+.1,y+.06,w-.2,.23,10.5,color or (MINT if dark else GREEN),True)


def icon(s, kind, x, y, scale=.65, color=GREEN):
    u = scale
    if kind == 'chip':
        shape(s,x+.12*u,y+.12*u,.76*u,.76*u,None,color,True)
        shape(s,x+.3*u,y+.3*u,.4*u,.4*u,None,color)
        for d in [.3,.5,.7]:
            line(s,x+d*u,y,x+d*u,y+.12*u,color,1.3); line(s,x+d*u,y+.88*u,x+d*u,y+u,color,1.3)
            line(s,x,y+d*u,x+.12*u,y+d*u,color,1.3); line(s,x+.88*u,y+d*u,x+u,y+d*u,color,1.3)
    elif kind == 'phone':
        shape(s,x+.21*u,y,.58*u,1.0*u,None,color,True)
        line(s,x+.39*u,y+.12*u,x+.61*u,y+.12*u,color)
        shape(s,x+.46*u,y+.86*u,.08*u,.08*u,color,kind=MSO_SHAPE.OVAL)
    elif kind == 'network':
        for a,b in [((.18,.72),(.5,.18)),((.5,.18),(.82,.72)),((.18,.72),(.82,.72))]:
            line(s,x+a[0]*u,y+a[1]*u,x+b[0]*u,y+b[1]*u,color)
        for a,b in [(.18,.72),(.5,.18),(.82,.72)]:
            shape(s,x+(a-.09)*u,y+(b-.09)*u,.18*u,.18*u,color,kind=MSO_SHAPE.OVAL)
    elif kind == 'chart':
        line(s,x+.1*u,y+.05*u,x+.1*u,y+.9*u,color)
        line(s,x+.1*u,y+.9*u,x+.95*u,y+.9*u,color)
        for a,b in [((.2,.7),(.42,.4)),((.42,.4),(.65,.55)),((.65,.55),(.88,.18))]:
            line(s,x+a[0]*u,y+a[1]*u,x+b[0]*u,y+b[1]*u,color,2)
    elif kind == 'shield':
        q = shape(s,x+.12*u,y,.76*u,.9*u,None,color,kind=MSO_SHAPE.PENTAGON); q.rotation = 180
        line(s,x+.29*u,y+.42*u,x+.44*u,y+.56*u,color,2)
        line(s,x+.44*u,y+.56*u,x+.73*u,y+.25*u,color,2)
    elif kind == 'layers':
        for yy in [0,.22,.44]:
            shape(s,x+.12*u,y+yy*u,.76*u,.42*u,None,color,kind=MSO_SHAPE.PARALLELOGRAM)
    elif kind == 'function':
        txt(s,'f(x)',x,y+.1*u,u,.6*u,24*u,color,True)
    elif kind == 'clock':
        shape(s,x+.08*u,y+.08*u,.84*u,.84*u,None,color,kind=MSO_SHAPE.OVAL)
        line(s,x+.5*u,y+.2*u,x+.5*u,y+.5*u,color,1.5)
        line(s,x+.5*u,y+.5*u,x+.73*u,y+.62*u,color,1.5)


def base(section, title=None, subtitle=None, dark=False):
    s = prs.slides.add_slide(prs.slide_layouts[6])
    s.background.fill.solid(); s.background.fill.fore_color.rgb = rgb(DARK if dark else BG)
    fg, muted = (WHITE,DMUTED) if dark else (INK,MUTED)
    txt(s,section.upper(),.62,.33,10,.24,10.5,MINT if dark else GREEN,True)
    if title: txt(s,title,.62,.84,12.05,1.34,36,fg,True)
    if subtitle: txt(s,subtitle,.64,2.06,11.9,.5,17,muted)
    line(s,.62,7.04,12.7,7.04,'43504D' if dark else LINE,.7)
    txt(s,'PRAKIVA  /  EXECUTIVE BRIEFING',.64,7.16,7,.18,9.2,muted)
    txt(s,f'{len(prs.slides):02}',9.05,7.16,3.65,.18,9.2,muted,align=PP_ALIGN.RIGHT)
    return s


def note(s, title, body, sources):
    full = f'{title}\n\n{body}\n\nSource basis:\n' + '\n'.join('- '+v for v in sources)
    s.notes_slide.notes_text_frame.text = full
    notes.append({'slide':len(prs.slides),'title':title,'talk_track':body,'sources':sources})


def card(s, x, y, w, h, title, body, number=None, dark=False, glyph=None):
    shape(s,x,y,w,h,PANEL if dark else WHITE,'44524E' if dark else LINE,True)
    if glyph:
        icon(s,glyph,x+.23,y+.25,.55,MINT if dark else GREEN)
    if number:
        txt(s,number,x+.23,y+.23,.55,.35,20,MINT if dark else GREEN,True)
    top = y+.95 if (glyph or number) else y+.3
    txt(s,title,x+.24,top,w-.48,.8,22,WHITE if dark else INK,True)
    txt(s,body,x+.24,top+.9,w-.48,h-(top-y)-1.05,17,DMUTED if dark else MUTED)


# 01 — Cover: product, proposition, stage.
s = base('LOCAL AUTOMATION • EXECUTIVE BRIEFING',dark=True)
photo(s,'hero-aurora.jpg',5.4,0,7.94,7.02,.93)
shape(s,0,0,5.55,7.03,DARK)
for i in range(36):
    shape(s,5.55+i*.055,0,.057,7.03,DARK,alpha=1-i/36)
photo(s,'prakiva-logo.png',.64,.63,.75,.52,contain=True)
txt(s,'P R A K I V A',1.52,.75,3,.3,16,WHITE,True)
txt(s,'Practical automation.\nOn your terms.',.65,2.02,7.1,2.0,46,WHITE,True)
txt(s,'A complete local control workflow\non an ESP32 and a smartphone.',.69,4.25,5.8,1.0,22,DMUTED)
pill(s,'LOCAL CONTROL',.69,5.69,1.65,True)
pill(s,'A FOUNDATION FOR A FOCUSED PILOT',2.52,5.69,3.72,True)
note(s,'Practical automation. On your terms.',
     'Prakiva brings the device runtime and its configuration app into one local automation platform. The executive proposition is choice: useful automation need not begin with a mandatory cloud service or a separate application server. This is an implemented development platform suitable for a bounded technical evaluation. We will show the workflow, what it enables, where the boundaries are, and how to test it against one real business problem. The artwork is conceptual; app screenshots later in the briefing use demonstration data.',
     ['Firmware and app implementation references listed in evidence.md','firmware/src/main.cpp','app/src/App.tsx','app/docs/landing-page.md'])

# 02 — Pain framed as a decision, not unsupported market statistics.
s = base('THE OPPORTUNITY','The control task can be small.\nThe surrounding stack often isn’t.')
for x,n,t,b,g in [(.65,'01','Integration effort','Every new device can create another driver, UI and operating workflow.','network'),(4.9,'02','Deployment overhead','A local process may not need a server or a mandatory cloud service.','layers'),(9.15,'03','Opaque behavior','Troubleshooting is harder when readings, rules and outputs live in different tools.','chart')]:
    card(s,x,2.6,3.53,3.42,t,b,number=n)
txt(s,'Reuse the local platform. Focus engineering effort on the product.',.7,6.39,11.9,.43,19,GREEN,True)
note(s,'The platform overhead around a small control task',
     'Frame this as an adoption question, not as a claim that every alternative has these problems. For a self-contained environment or piece of equipment, ask how much of the delivery effort is actually control logic and how much is supporting infrastructure. Prakiva is intended to consolidate the device model, app workflow, rules, scripts and diagnosis. The potential gains are fewer bespoke integration surfaces and a smaller mandatory deployment footprint. No commercial saving, benchmark or development-time percentage is asserted in this briefing.',
     ['Platform composition in firmware/src/main.cpp','app/src/App.tsx and app/src/pages/ResourcesPage.tsx','firmware/products/START_HERE.md'])

# 03 — Minimum operating topology.
s = base('THE PLATFORM','One controller. One app.\nA complete local workflow.',dark=True)
for x,title,sub,glyph in [(1.0,'Your devices','Local I/O and connected peers','network'),(5.0,'Prakiva runtime','ESP32-S3 controller','chip'),(9.0,'Prakiva app','Configure, inspect and operate','phone')]:
    shape(s,x,2.85,3.32,2.45,PANEL,'46534F',True)
    icon(s,glyph,x+1.3,3.12,.7,MINT)
    txt(s,title,x+.2,4.08,2.92,.4,23,WHITE,True,PP_ALIGN.CENTER)
    txt(s,sub,x+.18,4.65,2.96,.55,15,DMUTED,align=PP_ALIGN.CENTER)
line(s,4.32,4.0,5.0,4.0,MINT,2,'both'); line(s,8.32,4.0,9.0,4.0,MINT,2,'both')
txt(s,'GPIO / HTTP / BLE',3.6,5.55,2.4,.3,13,DMUTED,align=PP_ALIGN.CENTER)
txt(s,'LOCAL WI-FI',7.88,5.55,1.75,.3,13,DMUTED,align=PP_ALIGN.CENTER)
txt(s,'Local control needs no separate server or internet service.',.75,6.24,11.85,.45,20,MINT,True,PP_ALIGN.CENTER)
note(s,'One controller, one app',
     'The controller owns acquisition, evaluation and actuation. The React/Ionic app supplies the human workflow over the controller’s local Wi-Fi API. Compatible BLE peers connect to the controller, not to the phone’s BLE radio through this app. The current target is ESP32-S3-N16R8. Local automation can continue without the phone remaining connected. Internet access is optional for genuinely local integrations; an external HTTP service or internet time synchronization naturally requires its own connectivity. This is a local-system model, not a claim of a centrally managed enterprise fleet.',
     ['firmware/platformio.ini','firmware/src/main.cpp::loop','firmware/docs/ble-endpoints.md','app/src/services/controller-api.ts','app/src/pages/WifiConfiguration.tsx'])

# 04 — Actual UI as evidence.
s = base('THE EXPERIENCE','A working environment, not just firmware.',
         'One app spans adoption, configuration, operation and troubleshooting.')
shape(s,.65,2.7,7.45,3.86,DARK,radius=True)
photo(s,'app-home.jpg',.77,2.81,7.21,3.64,.5)
for y,n,t,b in [(2.76,'1','Adopt & connect','Keep several controllers in one local workspace.'),(4.0,'2','Build & operate','Configure sensors, channels, resources and reusable behavior.'),(5.3,'3','Inspect & maintain','Follow dependencies, diagnose the controller and export reports.')]:
    shape(s,8.52,y,.38,.38,SOFT,radius=True)
    txt(s,n,8.61,y+.05,.2,.25,14,GREEN,True)
    txt(s,t,9.07,y,3.45,.4,21,INK,True)
    txt(s,b,9.07,y+.48,3.4,.72,16,MUTED)
txt(s,'Actual Prakiva app • representative demonstration configuration',.78,6.69,8,.22,10.5,MUTED)
note(s,'A complete human workflow',
     'This is a real capture of the tagged app, using controlled demonstration controller records. It is not a customer deployment. Show how a user moves from a controller’s local identity into its automation workspace. Home provides connection/session readiness, not a certification of automation health. The same app contains Controls, Resources, Connectivity, diagnostics, debugger and report export. Existing per-controller sessions are reused after validation rather than forcing credentials for every navigation. The screen is intentionally illustrative; the architecture and handbook will document the precise setup steps separately.',
     ['app/src/pages/Home.tsx','app/src/App.tsx','app/src/services/controller-session-store.ts','app/src/components/controller-dashboard/ControllerMenu.tsx','assets/app-home.jpg'])

# 05 — Operating model, kept deliberately light.
s = base('THE AUTOMATION MODEL','Separate information, decisions and actions.',
         'A shared vocabulary makes behavior reusable and easier to understand.')
cols=[(.7,'INFORMATION',GREEN,[('Sensors','Readings with meaning'),('Endpoints','Cached external data')]),(4.95,'DECISIONS',GREEN,[('Functions','Read-only Lua calculations'),('Events','Reusable conditions and timing')]),(9.2,'ACTIONS',GREEN,[('Actuator channels','Policies and destinations'),('Procedures','Cooperative action sequences')])]
for x,label,col,items in cols:
    txt(s,label,x,2.75,3.42,.3,12,col,True)
    for i,(title,body) in enumerate(items):
        y=3.25+i*1.25
        shape(s,x,y,3.42,1.02,WHITE,LINE,True)
        txt(s,title,x+.18,y+.14,3.06,.36,21,INK,True)
        txt(s,body,x+.18,y+.61,3.06,.26,14,MUTED)
line(s,4.14,4.25,4.8,4.25,GREEN,1.8,True); line(s,8.39,4.25,9.05,4.25,GREEN,1.8,True)
txt(s,'One model for configuration, dependency views and debugging.',.78,6.25,11.8,.44,20,GREEN,True,PP_ALIGN.CENTER)
note(s,'Separate information, decisions and actions',
     'This is a conceptual grouping, not a UML execution sequence. Endpoints define exchanges initiated by the controller (OUT) or an external caller (IN); either direction can provide cached business data. Sensors expose measurements, including derived values. Functions are bounded, read-only Lua calculations with named returns and declared dependencies. Events are shared sampled occurrences. Actuator-channel policies select commands and destinations. Procedures can run sequences across cycles while yielding during waits and owning their declared channels. Saving an unused object does not itself make it run. The detailed architecture document will show the exact runtime ordering.',
     ['firmware/docs/endpoints.md','firmware/docs/events.md','firmware/docs/procedures.md','firmware/src/scripting/prakiva_lua_engine.cpp','firmware/docs/actuator-channels.md'])

# 06 — Local runtime and benefits.
s = base('LOCAL EXECUTION','Keep decisions close to the process.',dark=True)
shape(s,.72,2.15,8.0,3.83,PANEL,'4A5A53',True)
pill(s,'ON THE CONTROLLER',1.0,2.43,2.45,True)
for x,n,t,b in [(1.04,'01','Acquire','Local readings + endpoint caches'),(3.55,'02','Evaluate','One completed process image'),(6.05,'03','Act','Policies + procedure servicing')]:
    txt(s,n,x,3.1,1,.65,38,MINT,True)
    txt(s,t,x,3.94,2.15,.5,26,WHITE,True)
    txt(s,b,x,4.62,2.1,.85,16,DMUTED)
line(s,3.06,4.13,3.41,4.13,MINT,1.8,True);line(s,5.59,4.13,5.93,4.13,MINT,1.8,True)
txt(s,'The phone can disconnect.\nLocal policies keep running.',9.1,2.9,3.38,1.7,27,WHITE,True)
txt(s,'External services remain optional dependencies of the model you choose.',9.12,5.0,3.25,.85,17,DMUTED)
txt(s,'Local decisions need no cloud round trip.',.83,6.38,11.8,.4,21,MINT,True)
note(s,'Keep decisions close to the process',
     'The firmware’s owner loop continues independently of the mobile app. Acquisition publishes a completed image on the configured controller cycle, and policy evaluation consumes that image. Cached endpoint values are not necessarily sampled at the same physical instant, so do not describe this as simultaneous remote sampling or a hard real-time controller. Functions cannot initiate fresh acquisition. Procedures and output servicing continue independently of controller-cycle publication. The benefit is that a purely local control path does not require an app-server-cloud round trip. Models that depend on remote data still need deliberate stale-data and fallback policies.',
     ['firmware/src/main.cpp::loop','firmware/docs/events.md::Cycle and condition semantics','firmware/docs/scripting.md::Frozen process image','firmware/docs/procedures.md','firmware/docs/endpoints.md'])

# 07 — Integration surfaces, bounded transport claim.
s = base('CONNECTIVITY','Change the connection.\nKeep the automation model.')
for x,title,sub,g in [(.8,'Local hardware','Approved GPIO resources and supplied drivers','chip'),(4.95,'HTTP endpoints','GET / POST, incoming and outgoing exchanges','network'),(9.1,'Compatible BLE','Prakiva JSON service, stable connection identities','network')]:
    icon(s,g,x+.12,2.65,.65,GREEN)
    txt(s,title,x,3.65,3.44,.6,23,INK,True)
    txt(s,sub,x,4.38,3.43,.85,17,MUTED)
    line(s,x+1.7,5.4,x+1.7,5.85,GREEN,1.6)
shape(s,.8,5.85,11.75,.62,SOFT,radius=True)
txt(s,'SOURCES & DESTINATIONS  →  FUNCTIONS, EVENTS & POLICIES',1.05,6.02,11.25,.3,14,GREEN,True,PP_ALIGN.CENTER)
note(s,'Keep transport separate from automation logic',
     'The central integration idea is a stable declaration rather than a hardwired policy. A saved BLE connection can be replaced without renaming each endpoint or rewriting its consuming automation. HTTP and BLE share typed endpoint fields, cache semantics and flood control. Local hardware resources are supplied and restricted by the product developer; the app can instantiate supported generic drivers on approved pins. BLE is not arbitrary profile interoperability: it expects the documented Prakiva JSON GATT service. Optional native MQTT now adds broker-based JSON subscriptions/publications; I2C endpoint transport remains unimplemented. A translating gateway is an architectural option, not a shipped enterprise connector product.',
     ['firmware/docs/ble-endpoints.md','firmware/products/BOARD_BUILDER.md','firmware/include/product/prakiva_endpoint_contract.h','firmware/include/product/prakiva_hardware_contract.h','app/src/components/BleConnectionsPanel.tsx'])

# 08 — Debugging as a differentiated workflow.
s = base('INSPECTABILITY','See why the system would act.',
         'A controlled debugging workflow connects inputs, dependencies and policy outcomes.')
shape(s,.65,2.75,7.62,3.85,DARK,radius=True)
photo(s,'app-debug-detail.jpg',.77,2.87,7.38,3.6,.5)
for y,n,t in [(2.78,'1','Capture an input image'),(3.62,'2','Edit and recompute inputs'),(4.46,'3','Evaluate policies'),(5.3,'4','Inspect inputs and outcomes')]:
    shape(s,8.68,y,.38,.38,SOFT,radius=True)
    txt(s,n,8.79,y+.05,.18,.23,13,GREEN,True)
    txt(s,t,9.24,y+.02,3.2,.61,19,INK,True)
txt(s,'Actual app with demonstration data. Debug mode pauses normal control and holds outputs.',.78,6.72,11.8,.22,10.5,MUTED)
note(s,'Inspect behavior before physical execution',
     'The debugger captures a baseline and a working image, supports selected overrides and dependency recomputation, then evaluates policies in shadow state. It is valuable because engineers can inspect the chain from a reading to an outcome without turning every exploratory evaluation into a physical command. Entry pauses normal automatic control and holds existing physical outputs; it is not an automatic shutdown. Explicit debug acquisition and OUT endpoint test calls can perform real reads/network interactions, so the test boundary must be understood. Procedures are not executed in shadow policy previews. The screenshot is the actual app with mocked demonstration responses, not measured field operation.',
     ['firmware/docs/debugger.md','firmware/src/core/prakiva_debug.cpp','app/docs/debugger.md','app/tools/check-debug-ui.mjs','assets/app-debug-detail.jpg'])

# 09 — Product extension boundary.
s = base('PLATFORM REUSE','Build different products\non one platform foundation.')
shape(s,.75,2.6,5.1,3.82,WHITE,LINE,True)
txt(s,'PRODUCT-OWNED',1.02,2.87,4.55,.3,12,GREEN,True)
for i,t in enumerate(['Hardware & product definition','Custom C++ drivers','Native procedures','Product release & OTA trust key']):
    txt(s,t,1.05,3.48+i*.58,4.45,.39,19,INK)
line(s,5.96,4.36,6.52,4.36,GREEN,2,True)
shape(s,6.68,2.6,5.9,3.82,DARK,radius=True)
txt(s,'SHARED PRAKIVA CORE',6.97,2.87,5.3,.3,12,MINT,True)
txt(s,'Acquisition • scheduling • Lua\nEndpoints • ownership • storage\nDiagnostics • authentication • OTA',6.98,3.53,5.22,1.65,23,WHITE,True)
txt(s,'One app discovers the selected product’s capabilities.',6.98,5.55,5.2,.5,17,DMUTED)
note(s,'Reuse the platform; isolate the product',
     'The build selects a complete products/<name> directory with product.json, registration, drivers and procedures. The current repository includes aquarium and bare-board products, with separate build profiles. The bare profile deliberately omits aquarium-specific sensor libraries. The selected product advertises its capability and allowed hardware catalogue to the app. Platform version/build and product version/release sequence are distinct. This is a maintainable extension seam, not evidence that unlimited products or every board is already supported. The architectural value is that customization is product-owned rather than scattered through platform internals.',
     ['firmware/products/START_HERE.md','firmware/platformio.ini','firmware/products/aquarium/product.json','firmware/products/bare/product.json','firmware/products/RELEASING.md','firmware/scripts/build_product.py'])

# 10 — Candidate adoption contexts, clearly not customer case studies.
s = base('WHERE TO START','Choose a problem with a clear local boundary.',
         'Candidate pilot settings—not claims of certified or proven customer deployments.')
for x,art,title,body in [(.72,'hero-default.jpg','Environmental control','Aquatic systems, growing environments or small monitored spaces.'),(4.98,'hero-analog.jpg','Engineering & test rigs','Reusable measurements, scripts and coordinated output sequences.'),(9.24,'hero-digital.jpg','Connected equipment','Local devices exchanging typed values and commands over HTTP or BLE.')]:
    photo(s,art,x,2.78,3.36,1.48,.85)
    txt(s,title,x,4.57,3.36,.76,24,INK,True)
    txt(s,body,x,5.47,3.36,.98,17,MUTED)
note(s,'Select a bounded local use case',
     'These are candidate application areas, not customer references or qualification statements. The aquarium and bare-board definitions provide concrete implementation starting points. A greenhouse, test bench or equipment integration still needs the correct sensors, electrical design, drivers and operating model. Prefer a pilot with observable inputs, limited outputs, clear failure behavior and a human owner. Prakiva is a platform to evaluate and adapt; it should not be represented as a certified safety controller or a replacement for every industrial control system.',
     ['firmware/products/aquarium/product.json','firmware/products/bare/product.json','firmware/docs/procedures.md','firmware/products/BOARD_BUILDER.md','Existing project-generated concept artwork: app/docs/landing-page.md'])

# 11 — Lifecycle.
s = base('OPERATIONS & MAINTENANCE','Designed for more than the first demo.',dark=True)
for x,title,body,g in [(.78,'Access','Controller ownership, session validation and optional phone biometrics.','shield'),(4.96,'Inspect','Device diagnostics, boot logs, alerts and exportable PDF reports.','chart'),(9.14,'Update','Signed firmware packages, product compatibility and trial/rollback handling.','layers')]:
    card(s,x,2.67,3.42,3.55,title,body,dark=True,glyph=g)
txt(s,'These mechanisms support disciplined operation. They do not replace product qualification.',.79,6.57,11.8,.32,16,DMUTED,align=PP_ALIGN.CENTER)
note(s,'Access, inspect and update',
     'The platform includes operational mechanisms often omitted from an early control prototype. Owner authentication and saved sessions are controller-scoped; optional biometrics are a phone-side convenience. Diagnostic reports can provide a retained record of system state, and definition reports document the saved automation model. OTA uses signed manifests and product compatibility checks, with trial/rollback handling. This is an application OTA mechanism, not ESP32 Secure Boot or an assertion that physical USB access is restricted. HTTP network protection, key custody, rollback behavior and operational recovery must be reviewed for the intended deployment.',
     ['firmware/docs/authentication.md','firmware/products/RELEASING.md','firmware/docs/system-diagnostics.md','app/docs/reports.md','app/src/services/controller-biometric-vault.ts'])

# 12 — Pilot plan instead of invented ROI.
s = base('THE ADOPTION PATH','Start with a pilot that produces evidence.',
         'One environment. One accountable team. Acceptance criteria agreed before deployment.')
stages=[(.75,'01','Bench validation','Prove the model and its intended outputs.'),(4.98,'02','Supervised operation','Observe workload, connectivity and recovery.'),(9.21,'03','Adoption decision','Assess fit, effort and remaining product work.')]
for x,n,title,body in stages:
    shape(s,x,2.78,.56,.56,GREEN,radius=True)
    txt(s,n,x+.1,2.89,.4,.3,18,WHITE,True)
    line(s,x+.72,3.06,x+3.35,3.06,LINE,2)
    txt(s,title,x,3.72,3.35,.83,24,INK,True)
    txt(s,body,x,4.72,3.35,.85,18,MUTED)
shape(s,.75,6.02,11.8,.59,SOFT,radius=True)
txt(s,'MEASURE: setup effort • repeatable behavior • fault recovery • operator understanding',1.0,6.19,11.3,.28,15,GREEN,True,PP_ALIGN.CENTER)
note(s,'An evidence-producing pilot',
     'Ask for a scoped technical evaluation rather than a broad platform commitment. Establish the hardware boundary, physical output limits, network assumptions, ownership and review team. Gate one proves the model on the bench. Gate two observes a supervised system through connectivity loss, restart and realistic workload. Gate three records engineering effort, operator clarity, limits and remaining deployment work. There are deliberately no invented calendar promises, ROI percentages or resource benchmarks. Targets and duration should be agreed with the evaluating organization and measured on its actual hardware and model.',
     ['Proposed adoption plan—not a released platform capability or measured outcome','Firmware limits: docs/ble-endpoints.md, docs/procedures.md, docs/memory.md','Operational visibility: firmware/docs/system-diagnostics.md and app/docs/reports.md'])

# 13 — Honest readiness.
s = base('READINESS','A substantial local foundation.\nA deliberate route to deployment.')
shape(s,.76,2.78,5.63,3.82,WHITE,LINE,True)
pill(s,'PLATFORM CAPABILITIES',1.03,3.04,2.62)
txt(s,'App + firmware workflow\nLocal policies and scripting\nHTTP + compatible BLE\nDebugging, reports + OTA',1.04,3.75,5.05,2.28,23,INK,True)
shape(s,6.65,2.78,5.91,3.82,SOFT,LINE,True)
pill(s,'VALIDATE FOR YOUR PRODUCT',6.92,3.04,3.21)
txt(s,'Hardware and load behavior\nNetwork and failure recovery\nMemory / radio soak tests\nSecurity, licensing and support',6.94,3.75,5.33,2.28,23,INK,True)
note(s,'Readiness without overclaiming',
     'Prakiva provides a functional development foundation, not a public general-availability or production-certification claim. The left column names implemented features, grounded in source and app routes. The right column identifies adoption work that belongs to each real product and organization. Commercial distribution/licensing and support arrangements should be explicitly agreed; this briefing does not assert an open-source license where the repository has no platform-wide LICENSE file. Likewise, no fleet-scale, hard real-time or safety-certification claim is made. The purpose is to turn a promising working platform into an informed adoption decision.',
     ['Current platform implementation scope','firmware/src/main.cpp and app/src/App.tsx','firmware/products/RELEASING.md','Repository license inspection: only third-party Lua license found in firmware','Proposed product qualification and commercial diligence—not current capabilities'])

# 14 — Close with a specific ask.
s = base('THE NEXT STEP',dark=True)
photo(s,'hero-default.jpg',6.82,0,6.52,7.02,.95)
shape(s,0,0,7.0,7.02,DARK)
for i in range(24): shape(s,7+i*.045,0,.047,7.02,DARK,alpha=1-i/24)
photo(s,'prakiva-logo.png',.69,.6,.78,.55,contain=True)
txt(s,'P R A K I V A',1.62,.75,3,.3,16,WHITE,True)
txt(s,'Prove one useful system.\nThen decide how far\nto take it.',.7,2.0,7.15,2.65,41,WHITE,True)
txt(s,'The proposal: a focused technical pilot.',.76,5.17,6.5,.55,23,MINT,True)
txt(s,'A working model. An operator walkthrough.\nA clear record of fit, limits and next steps.',.77,5.96,6.5,.76,18,DMUTED)
note(s,'Ask for a focused technical pilot',
     'Close with one concrete request: select a useful, bounded local automation problem and a small joint evaluation team. The deliverables should be a working model, a walkthrough that the intended operator can understand, and an evidence record covering behavior, effort, limits and next steps. This makes the next decision proportionate to the current development stage. It is an invitation to prove fit, not a claim that every adoption or deployment requirement has already been met. The remaining slides provide capability, adoption and workflow discussion material.',
     ['Proposed next step and pilot deliverables','Implemented feature basis: evidence.md'])

# 15 — Optional appendix: compact capability matrix.
s = base('APPENDIX A • CAPABILITY SNAPSHOT','What the current platform includes.')
items=[('Local control','Sensor acquisition, curves, manual control and event-driven channel policies.'),('Reusable logic','Read-only Lua functions; yielding Lua/native procedures with channel ownership.'),('Connections','Local approved I/O, HTTP endpoints, BLE JSON peers and optional MQTT brokers.'),('User workflow','Controls, Resources, Connectivity and tiles/list/graph/hardware views.'),('Inspection','Frozen-image debugging, device diagnostics, history, alerts and PDF reports.'),('Product lifecycle','Product-scoped extensions, ownership/session access and signed OTA packages.')]
for i,(title,body) in enumerate(items):
    col,row=i%2,i//2; x=.77+col*6.13; y=2.55+row*1.35
    shape(s,x,y,5.8,1.25,WHITE,LINE,True)
    txt(s,title,x+.18,y+.14,5.42,.36,21,GREEN,True)
    txt(s,body,x+.18,y+.59,5.42,.55,15,MUTED)
note(s,'Appendix: capability snapshot',
     'Use this slide only when the audience asks for feature coverage. Sensor history is local and bounded; report data is a point-in-time record, not an enterprise historian or immutable audit system. The dependency graph is for inspecting declared relationships and moving diagram nodes; it is not a Node-RED-style graphical flow editor. The current BLE integration is the documented Prakiva JSON service. Procedures yield cooperatively and do not make the controller a hard real-time motion platform. Current source limits must guide the pilot rather than being generalized into fleet-scale claims.',
     ['firmware/docs/events.md','firmware/docs/procedures.md','firmware/docs/ble-endpoints.md','firmware/docs/debugger.md','app/docs/reports.md','app/src/services/dashboard-diagram.ts'])

# 16 — Optional appendix: nuanced boundary.
s = base('APPENDIX B • ADOPTION BOUNDARIES','Keep the next decision grounded.')
for x,title,body,g in [(.78,'Deployment fit','Which outputs, recovery behavior and local dependencies must be proven?','chip'),(4.96,'Integration scope','Which protocols and peer services are already compatible, and which need engineering?','network'),(9.14,'Product ownership','Who owns hardware validation, signing keys, distribution terms and ongoing support?','shield')]:
    card(s,x,2.62,3.42,3.57,title,body,glyph=g)
txt(s,'Not claimed: I2C endpoints, locked-runtime build, central fleet management or certification.',.81,6.5,11.7,.36,14,MUTED)
note(s,'Appendix: adoption boundaries',
     'These are decision questions, not an extra feature roadmap promise. Native MQTT is implemented as an optional development transport; I2C endpoints remain unimplemented. A separate lean runtime-only deployment profile was discussed but is not the current bare/aquarium build-profile split. Central fleet management, enterprise provisioning and certification are not claimed. OTA public keys are compiled into each product image; private-key custody remains external. The source evidence records the implementation behind this briefing; the deck does not declare a release. Full traceability is in evidence.md.',
     ['firmware/platformio.ini','firmware/include/product/prakiva_endpoint_contract.h','firmware/products/RELEASING.md','firmware/docs/ble-endpoints.md','app/src/App.tsx','Implementation source record in evidence.md'])



# Development update: optional integration without outsourcing control.
s = base('CONNECTIVITY / MQTT','Connect infrastructure. Keep decisions local.', 'MQTT extends interoperability; it is optional in the firmware build.')
for x,title,body,g in [(.78,'One endpoint model','HTTP, BLE and MQTT keep the same typed caches, consumers and control policies.','network'),(4.96,'Local broker option','Connect to an existing LAN broker. Cloud and internet remain optional; MQTT needs a broker.','layers'),(9.14,'Deliberate delivery','Bounded JSON, verified TLS and no offline command replay. Feedback confirms physical results.','shield')]:
    card(s,x,2.72,3.42,3.78,title,body,glyph=g)
note(s,'MQTT interoperability update','MQTT is selectable in build.json. An IN endpoint subscribes into a typed cache; OUT publishes supplied JSON arguments. Connections are reusable broker IDs. This first implementation uses MQTT 3.1.1 / QoS 0, two brokers maximum and 1024-byte payloads. There is no implicit request/reply, wildcard topic subscription, broker implementation or offline command replay. TLS verifies a supplied CA and hostname. Retained input/output is explicit opt-in. A local send is not proof of remote actuation. Host and mocked UI validation are distinct from broker/radio/TLS bench acceptance.', ['firmware/docs/mqtt-endpoints.md','firmware/src/transports/catalog.json','firmware/src/transports/mqtt/prakiva_mqtt_provider.cpp','app/src/components/MqttConnectionsPanel.tsx'])
s = base('ENGINEERING WORKFLOW','Make a small system easier to engineer.', 'Recent improvements connect setup, understanding and diagnosis.')
for x,title,body,g in [(.78,'Create confidently','Guided workflows and Lua completion/highlighting reduce repetitive setup.','layers'),(4.96,'See the whole system','A physical schematic complements the dependency graph and guided debug inspector.','chip'),(9.14,'Choose the footprint','Select platform/custom drivers and optional transports; repair invalid configurations explicitly.','shield')]:
    card(s,x,2.72,3.42,3.78,title,body,glyph=g)
note(s,'Engineering workflow update','These features extend the engineering workflow. Standard workflows remain configurable without code; custom calculations and sequences use Lua. The hardware view derives active bindings, uses display names and pin numbers where published, and caches its model across dashboard view changes. It is a schematic rather than a board wiring drawing. The inspector separates captured data, derived input preparation and policy previews; it does not secretly dispatch physical actions. Build selection chooses capabilities, not a locked production-only access mode. Controlled pilot evidence and hardware reliability testing remain necessary.', ['app/docs/quick-start.md','app/docs/scripting-assistance.md','app/docs/debugger.md','app/docs/hardware-view.md','firmware/products/BUILD_AND_RECOVERY.md'])


def validate_geometry():
    width, height = 13.333333, 7.5
    for item in inventory:
        if item['x'] < 0 or item['y'] < 0 or item['x']+item['w'] > width+.03 or item['y']+item['h'] > height+.03:
            raise ValueError(f'Text outside slide: {item}')
    assert len(prs.slides) == 18
    assert len(notes) == 18


validate_geometry()
prs.save(OUT)
(HERE/'speaker-notes.md').write_text('# Prakiva — presenter notes\n\nPresent slides 1–14 in about 12–15 minutes. Slides 15–18 are optional discussion material.\n\n' + '\n\n'.join(f"## {n['slide']:02}. {n['title']}\n\n{n['talk_track']}\n\nSource basis:\n"+'\n'.join('- '+v for v in n['sources']) for n in notes),encoding='utf-8')
(HERE/'layout-inventory.json').write_text(json.dumps(inventory,indent=2,ensure_ascii=False),encoding='utf-8')
print(f'Created {OUT.name}: {len(prs.slides)} slides, {len(notes)} speaker notes, {len(inventory)} text boxes.')
