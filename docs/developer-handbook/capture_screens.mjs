// Real tagged app UI, synthetic local data. Never contacts a physical controller.
import {readFileSync,writeFileSync,mkdirSync} from 'node:fs';
import {createRequire} from 'node:module';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
const here=path.dirname(fileURLToPath(import.meta.url));
const app=path.resolve(here,'../../../prakiva_app');
const require=createRequire(import.meta.url);
const {chromium}=require(process.env.PRAKIVA_PLAYWRIGHT_MODULE||path.join(app,'node_modules/.cache/handbook-browser/node_modules/playwright'));
const fixture=JSON.parse(readFileSync(path.join(here,'capture-fixture.json'),'utf8'));
const out=path.join(here,'assets/screens');mkdirSync(out,{recursive:true});
const browser=await chromium.launch({headless:true,executablePath:process.env.PRAKIVA_BROWSER||'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'});
const captures=[],errors=[];
async function fresh(route,skin='default',extra={}){
 const p=await browser.newPage({viewport:{width:1000,height:1100},deviceScaleFactor:1.5,colorScheme:'light',reducedMotion:'reduce'});
 p.on('console',m=>{if(m.type()==='error')console.log('CONSOLE',m.text())});
 p.on('pageerror',e=>{errors.push({route,message:e.message});console.log('PAGE ERROR',route,e.message);});
 await p.route('**/*',async r=>{
  const u=new URL(r.request().url());
  if(u.pathname==='/api/v1'){
   if(r.request().method()==='OPTIONS')return r.fulfill({status:204,headers:{'Access-Control-Allow-Origin':'*','Access-Control-Allow-Headers':'*'}});
   const q=JSON.parse(r.request().postData());let data={};const config=fixture.configuration.configuration;
   const common={clock_valid:true,unix_time:1797321600,rtc_available:true,sync_source:'rtc',last_sync_unix:1797321600,schedule_offset_minutes:330,schedule_unix_time:1797341400,wifi_sta_connected:true};
   if(q.operation==='get_capabilities')data=fixture.discovery;
   else if(q.operation==='get_configuration')data=fixture.configuration;
   else if(q.operation==='validate_session')data={session_valid:true};
   else if(q.operation==='get_setup_status')data={setup_state:'unclaimed',setup_required:true};
   else if(q.operation==='get_system_diagnostics')data=fixture.diagnostics;
   else if(q.operation==='get_last_boot_log')data={boot_log:fixture.boot};
   else if(q.operation==='get_alerts')data={alerts:[]};
   else if(q.operation==='get_time_status'||q.operation==='get_timestamp')data=common;
   else if(q.operation==='get_wifi_status')data={wifi_type:'STA',wifi_status:'connected',ssid:'Workshop WiFi',ip_address:'192.0.2.10'};
   else if(q.operation==='get_system_timing')data={controller_cycle_seconds:8,minimum_seconds:1,maximum_seconds:60,sensor_poll_interval_seconds:8,out_endpoint_flood_control_seconds:5,in_endpoint_flood_control_seconds:1};
   else if(q.operation==='get_capability'){
    const cap=fixture.discovery.capabilities.find(c=>c.id===q.capability_id),ch=cap?.channels.find(c=>c.id===q.channel_id);
    data={capability_id:q.capability_id,channel_id:q.channel_id,kind:cap?.kind||'sensor',available:true,measurement_valid:true,measurement_status:'OK',unit:ch?.unit||'C',timestamp:1797321600,value:{numeric_value:'25.4',value_type:'float64'},sample:{id:'42',age_ms:300,freshness_limit_ms:20000}};
   }else if(q.operation==='get_sensor_history')data={capability_id:q.capability_id,channel_id:q.channel_id,points:Array.from({length:144},(_,i)=>({timestamp:1797321600-(143-i)*300,value:25+Math.sin(i/15)*1.5}))};
   else if(q.operation==='get_resources')data={resources:Object.entries(config.user_resources).map(([id,v])=>({id,type:'endpoint',origin:'user',...v}))};
   else if(q.operation==='get_functions')data={functions:[],image_id:42,snapshot_timestamp:1797321600};
   else if(q.operation==='get_procedures')data={procedures:[]};
   else if(q.operation==='get_events')data={events:{}};
   else if(q.operation==='get_ble_status')data={contract_version:1,enabled:true,initialized:true,connections:{}};
   else if(q.operation==='get_debug')data={contract_version:1,active:false,state:'IDLE',physical_dispatch:false,lease_ms:300000};
   else if(q.operation==='get_ota_status')data={firmware_version:'0.1.0',firmware_build:'fw-201a',product_version:'0.1.0',hardware_family:'ESP32-S3',product_id:'prakiva_aquarium_rev1',hardware_revision:'1.0',staging_enabled:true,signed_manifest_required:true,health_state:'NOT_PENDING',running_image_state:4294967295,upgrade_enabled:true,ota_partition_available:true,release_sequence:11632,transfer_state:'IDLE',activation_pending:false};
   else if(q.operation.startsWith('set_')||q.operation.startsWith('invoke_')||q.operation.startsWith('start_'))throw Error('Capture attempted a mutating operation: '+q.operation);
   return r.fulfill({status:200,headers:{'Access-Control-Allow-Origin':'*'},contentType:'application/json',body:JSON.stringify({request_id:q.request_id,protocol_version:'0.1',status:'ok',data})});
  }
  if(u.hostname!=='127.0.0.1'&&u.hostname!=='localhost')return r.abort();
  return r.continue();
 });
 await p.addInitScript(({fixture,route,skin,extra})=>{
  const c=fixture.controller;
  localStorage.setItem('CapacitorStorage.prakiva.skin.v1',skin);
  localStorage.setItem('CapacitorStorage.prakiva.saved_controllers.v1',JSON.stringify([c]));
  localStorage.setItem(`CapacitorStorage.prakiva.controller-sync.v1.${c.deviceId}`,JSON.stringify({deviceId:c.deviceId,capabilities:fixture.discovery,configuration:fixture.configuration}));
  if(route!=='/controller-login'&&route!=='/controller-claim')localStorage.setItem(`CapacitorStorage.prakiva.session.v1.${c.deviceId}`,JSON.stringify({deviceId:c.deviceId,sessionToken:'b'.repeat(64),ownerUserId:'workshop'}));
  history.replaceState({usr:{controller:c,...extra},key:'handbook',idx:0},'',route==='/resources'||route.startsWith('/control-editor')||route.startsWith('/sensor-detail')?'/controller-dashboard':route);
 },{fixture,route,skin,extra});
 await p.goto(process.env.PRAKIVA_UI_URL||'http://127.0.0.1:5224');
 await p.locator('.ion-page').first().waitFor({state:'attached',timeout:15000});await p.waitForTimeout(700);
 if(route==='/resources'){await p.locator('#controller-menu-trigger').click();await p.locator('ion-popover').getByText('Resources',{exact:true}).click();}
 if(route.startsWith('/control-editor')){await p.locator('.actuator-tile').filter({hasText:'LIGHTING FIXTURE'}).click();}
 if(route.startsWith('/sensor-detail')){await p.locator('.sensor-tile').filter({hasText:'WATER TEMPERATURE'}).click();}
 await p.waitForTimeout(500);await p.evaluate(()=>document.fonts.ready);
 return p;
}
async function shot(p,name,selector){
 if(!(await p.locator('body').innerText()).trim())throw Error('Empty screenshot '+name);
 const notices=await p.locator('.settings-notice-error:visible').allTextContents();if(notices.length)throw Error('Unexpected error in '+name+': '+notices.join(' / '));
 await p.screenshot({path:path.join(out,name+'.png')});
 captures.push({file:name+'.png',route:new URL(p.url()).pathname,kind:'Actual app UI with synthetic controller responses',skin:await p.locator('html').getAttribute('data-prakiva-skin')});
 console.log(name);}
try{
 if(process.argv.includes('--sensors-only')){
  captures.push(...JSON.parse(readFileSync(path.join(here,'screenshot-provenance.json'),'utf8')).captures.filter(c=>c.file!=='controls-sensors.png'));
  const p=await fresh('/controls-configuration');await p.locator('ion-segment-button').filter({hasText:'Sensors'}).click();await p.waitForTimeout(300);await shot(p,'controls-sensors');await p.close();
 }else{
 for(const [name,route] of [['home','/home'],['dashboard','/controller-dashboard'],['controls','/controls-configuration'],['resources','/resources'],['connectivity','/connectivity'],['wifi','/wifi-configuration'],['time','/time-configuration'],['timing','/system-timing'],['diagnostics','/controller-diagnostics'],['reports','/controller-reports'],['maintenance','/controller-maintenance'],['firmware','/controller-firmware-update'],['login','/controller-login'],['owner','/controller-claim']]){
  const p=await fresh(route);await shot(p,name);if(name==='diagnostics'){await p.locator('ion-segment-button').filter({hasText:'System'}).click();await p.waitForTimeout(400);await shot(p,'diagnostics-system');}await p.close();
 }
 for(const tab of ['functions','procedures','events']){
  const p=await fresh('/resources');await p.locator('ion-segment-button').filter({hasText:new RegExp(tab,'i')}).click();await p.waitForTimeout(350);await shot(p,'resources-'+tab);
  await p.locator(`.resource-tab-panel[aria-label="${tab[0].toUpperCase()+tab.slice(1)}"] details.settings-section summary`).filter({hasText:tab==='procedures'?'blink':tab==='functions'?'remote_environment':'Water cold'}).first().click();
  const edit=p.locator('.resource-tab-panel:not([hidden])').getByRole('button',{name:'Edit',exact:true}).first();if(await edit.count()){await edit.click();await p.waitForTimeout(350);await shot(p,'editor-'+tab);}
  await p.close();
 }
 const ep=await fresh('/resources');await ep.locator('.resource-tab-panel:not([hidden]) details.settings-section summary').first().click();await ep.getByRole('button',{name:'Edit',exact:true}).first().click();await ep.waitForTimeout(300);await shot(ep,'editor-endpoint');await ep.close();
 for(const skin of ['instrument','digital','aurora']){
  const p=await fresh('/home',skin);await shot(p,'home-'+skin);await p.close();
 }
 const cap=fixture.discovery.capabilities.find(c=>c.id==='water_temperature');
 for(const skin of ['default','instrument']){
  const p=await fresh('/sensor-detail/water_temperature/value',skin,{capability:cap,channel:cap.channels[0],capabilities:fixture.discovery.capabilities});await shot(p,'sensor-'+skin);await p.close();
 }
 const p=await fresh('/control-editor/lighting', 'instrument',{capability:fixture.discovery.capabilities.find(c=>c.id==='lighting'),capabilities:fixture.discovery.capabilities});await shot(p,'curve');await p.locator('.curve-individual-card').scrollIntoViewIfNeeded();await p.waitForTimeout(200);await shot(p,'curve-switch');await p.close();
 }
 writeFileSync(path.join(here,'screenshot-provenance.json'),JSON.stringify({source_tag:'v0.1.0',data:'Synthetic workshop model, documentation only; no live controllers accessed.',captures,errors},null,2));
 console.log(JSON.stringify({captures:captures.length,errors}));
}finally{writeFileSync(path.join(here,'screenshot-provenance.json'),JSON.stringify({captures,errors},null,2));await browser.close();}
