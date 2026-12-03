// The clock's own web page. Plain HTML/CSS/JS, talks to /api/*.
#pragma once
#include <Arduino.h>

const char UI_HTML[] PROGMEM = R"ZPUI(<!doctype html><html lang=en><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>ZeroPixel</title>
<link rel=icon href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 8 8'%3E%3Crect width='8' height='8' rx='1.5' fill='%2312151c'/%3E%3Crect x='1' y='2' width='2' height='4' fill='%233ee0a1'/%3E%3Crect x='5' y='2' width='2' height='4' fill='%233ee0a1'/%3E%3C/svg%3E">
<style>
:root{--bg:#0a0c10;--p:#11141b;--p2:#161a23;--l:#222837;--l2:#2c3445;--t:#e7eaf0;--m:#8790a3;--d:#5b6377;--a:#3ee0a1;--bad:#ff4d5e;color-scheme:dark;font-family:ui-sans-serif,system-ui,-apple-system,"Segoe UI",Roboto,Arial,sans-serif}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--t);font-size:14px}button,input,select{font:inherit;color:inherit}
.wrap{max-width:900px;margin:0 auto;padding:22px 18px 60px;display:flex;flex-direction:column;gap:16px}
.top{display:flex;align-items:center;gap:12px}.top h1{font-size:19px;margin:0;flex:1}.muted{color:var(--m)}.mono{font-family:ui-monospace,Menlo,Consolas,monospace}
.card{background:var(--p);border:1px solid var(--l);border-radius:14px;padding:16px}.card h3{margin:0 0 12px;font-size:14px}
.hero{display:grid;grid-template-columns:auto 1fr;gap:20px;align-items:center}.frame{background:#050608;border-radius:14px;padding:12px 14px;border:1px solid #1a1f2a}
.frame canvas{display:block;max-width:100%;height:auto}
.stats{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}.stat{background:var(--p2);border:1px solid var(--l);border-radius:9px;padding:7px 10px}
.stat span{display:block;font-size:11px;color:var(--m)}.stat b{font-size:14px;font-variant-numeric:tabular-nums}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}.sp{flex:1}
a.btn{color:inherit;text-decoration:none}.btn{border:1px solid var(--l2);background:var(--p2);padding:8px 13px;border-radius:9px;cursor:pointer;white-space:nowrap}.btn:hover{border-color:#39425a}
.btn.pr{background:var(--a);color:#04110b;border-color:var(--a);font-weight:600}.btn.dn{color:var(--bad)}.btn.sm{padding:5px 9px;font-size:12.5px}
.tabs{display:flex;gap:4px;border-bottom:1px solid var(--l)}.tabs a{padding:9px 13px;color:var(--m);cursor:pointer;border-bottom:2px solid transparent;margin-bottom:-1px}
.tabs a.on{color:var(--t);border-color:var(--a)}
.app{display:grid;grid-template-columns:auto 1fr auto;gap:12px;align-items:center;background:var(--p);border:1px solid var(--l);border-radius:12px;padding:10px 12px;margin-bottom:8px}
.app.off{opacity:.5}.app b{display:block}.app span{font-size:12.5px;color:var(--m)}.err{color:var(--bad)!important}
.ord{display:flex;flex-direction:column;gap:2px}.ord button{background:none;border:0;color:var(--d);cursor:pointer;padding:0 4px;line-height:1}
.form{display:grid;gap:12px}.two{display:grid;grid-template-columns:1fr 1fr;gap:12px}.f{display:grid;gap:5px}.f>label{font-size:12px;color:var(--m)}
.fi{display:flex;justify-content:space-between;align-items:center;background:var(--p2);border:1px solid var(--l);border-radius:9px;padding:8px 11px}
input[type=text],input[type=number],input[type=password],input[type=datetime-local],select{background:#0c0f15;border:1px solid var(--l2);border-radius:9px;padding:8px 10px;width:100%;outline:none}
input:focus,select:focus{border-color:var(--a)}input[type=color]{width:100%;height:36px;border:1px solid var(--l2);border-radius:9px;background:#0c0f15;padding:3px}
input[type=range]{accent-color:var(--a)}
.sw{position:relative;width:38px;height:22px;display:inline-block;flex:none}.sw input{opacity:0;width:0;height:0;position:absolute}
.sw i{position:absolute;inset:0;background:#2a3142;border-radius:99px;cursor:pointer}.sw i:after{content:'';position:absolute;width:16px;height:16px;left:3px;top:3px;border-radius:50%;background:#cfd5e1;transition:.15s}
.sw input:checked+i{background:var(--a)}.sw input:checked+i:after{transform:translateX(16px);background:#fff}
.icons{display:flex;flex-wrap:wrap;gap:5px;max-height:120px;overflow:auto}.icons button{padding:4px;border-radius:7px;border:1px solid var(--l);background:#07090c;cursor:pointer;line-height:0}
.icons button.on{border-color:var(--a)}.icons canvas{width:22px;height:22px;image-rendering:pixelated}.icons .no{font-size:11px;line-height:1;color:var(--m);padding:0 7px}
.modal{position:fixed;inset:0;background:#000a;display:none;align-items:center;justify-content:center;padding:20px;z-index:9}.modal.open{display:flex}
.mbox{background:var(--p);border:1px solid var(--l2);border-radius:16px;width:min(560px,100%);max-height:100%;overflow:auto;padding:18px}
.toast{position:fixed;bottom:16px;right:16px;background:var(--p2);border:1px solid var(--l2);border-left:3px solid var(--a);padding:9px 13px;border-radius:9px}
progress{width:100%;accent-color:var(--a)}
@media(max-width:700px){.hero,.two{grid-template-columns:1fr}.stats{grid-template-columns:repeat(2,1fr)}}
</style></head><body><div class=wrap>
<div class=top><h1 id=title>ZeroPixel</h1><span class="muted mono" id=ver></span><a class="btn sm" id=nas style="display:none" target=_blank>Open NAS app</a></div>
<div class="card hero"><div class=frame><canvas id=led></canvas></div><div class=form>
<div class=stats id=stats></div>
<div class=row><button class="btn" onclick="post('/api/previousapp')">&#9664;</button><button class=btn id=pwr>Screen off</button><button class="btn" onclick="post('/api/nextapp')">&#9654;</button>
<span class=sp></span><span class=muted>&#9728;</span><input type=range min=2 max=255 id=bri style="width:130px"></div></div></div>
<div class=tabs><a data-t=apps class=on>Apps</a><a data-t=notify>Notify</a><a data-t=alarms>Alarms</a><a data-t=settings>Settings</a><a data-t=update>Update</a></div>
<div id=body></div></div>
<div class=modal id=modal><div class=mbox id=mbox></div></div>
<script>
const $=(s,r=document)=>r.querySelector(s),$$=(s,r=document)=>[...r.querySelectorAll(s)];
const esc=s=>String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'})[c]);
let S=null,ICONS={},tab='apps';
async function api(m,u,b){const r=await fetch(u,{method:m,headers:b?{'Content-Type':'application/json'}:{},body:b?JSON.stringify(b):undefined});const j=await r.json().catch(()=>({}));if(!r.ok)throw new Error(j.error||'HTTP '+r.status);return j}
const post=(u,b)=>api('POST',u,b||{}).catch(e=>toast(e.message));
function toast(t){const d=document.createElement('div');d.className='toast';d.textContent=t;document.body.append(d);setTimeout(()=>d.remove(),3000)}
const hex=n=>'#'+(n&0xffffff).toString(16).padStart(6,'0');
function leds(cv,px,s,W=32,H=8){cv.width=W*s;cv.height=H*s;const g=cv.getContext('2d');const p=s*.12,r=s*.24,w=s-2*p;
for(let i=0;i<W*H;i++){const x=i%W,y=i/W|0,c=px?px[i]:0;g.fillStyle=c?hex(c):'#12151d';g.shadowBlur=c?s*.6:0;g.shadowColor=g.fillStyle;g.beginPath();g.roundRect(x*s+p,y*s+p,w,w,r);g.fill()}}
function icon(cv,px){cv.width=cv.height=8;const g=cv.getContext('2d'),im=g.createImageData(8,8);(px||[]).forEach((c,i)=>{if(c<0)return;im.data.set([c>>16&255,c>>8&255,c&255,255],i*4)});g.putImageData(im,0,0)}
const COLOR=[['colorMode','Colour','select',[['solid','Solid'],['gradient','Gradient'],['rainbow','Rainbow']]],['color','Main colour','color'],['color2','Gradient end','color']];
const TYPES={
clock:['Clock','Synced clock in your time zone',[['style','Style','select',[['big','Big digits'],['classic','Classic'],['seconds','With seconds'],['calendar','Calendar + time']]],['h24','24-hour','bool'],['blink','Blinking colon','bool'],['weekday','Weekday bar','bool'],...COLOR,['accent','Accent colour','color']]],
date:['Date','Today\'s date',[['format','Format','select',[['dmon','3 DEC'],['dm','03.12'],['md','12/03'],['wd','THU 03'],['iso','26-12-03']]],['showIcon','Calendar icon','bool'],...COLOR]],
text:['Text','Your own text with an icon',[['text','Text','text'],['icon','Icon','icon'],...COLOR]],
weather:['Weather','Open-Meteo, no key needed',[['lat','Latitude','number'],['lon','Longitude','number'],['unit','Unit','select',[['celsius','°C'],['fahrenheit','°F']]],['color','Text colour','color']]],
countdown:['Countdown','Counts down to a date',[['target','Target','datetime'],['done','Text when reached','text'],['icon','Icon','icon'],['color','Colour','color']]],
http:['HTTP / JSON value','Any value from a JSON API',[['url','URL','text'],['path','JSON path (e.g. data.amount)','text'],['template','Text ({value} = the value)','text'],['round','Round numbers','bool'],['every','Refresh (seconds)','number'],['icon','Icon','icon'],['color','Colour','color']]],
minecraft:['Minecraft server','Players online (Java)',[['host','Host','text'],['port','Port','number'],['showMax','Show max players','bool'],['hideOffline','Hide when offline','bool'],['color','Colour','color']]],
source:['Source game server','GMod / CS:S players',[['host','Host','text'],['port','Port','number'],['showMap','Show map','bool'],['countBots','Count bots','bool'],['hideOffline','Hide when offline','bool'],['icon','Icon','icon'],['color','Colour','color']]],
candle:['Christmas candle','Calendar candle that burns down one mark a day',[['start','Starts (month-day)','text'],['days','Days','number'],['mode','Burning','select',[['step','One mark at midnight'],['smooth','Slowly through each day']]],['showNumber','Show today\'s number','bool'],['pine','Pine holder','bool'],['body','Candle colour','color'],['marks','Mark colour','color']]],
scoreboard:['Scoreboard','2-4 players. On the clock: OK on it to play, OK picks the player, left/right change the score, hold OK for the menu',[['players','Players','select',[[2,'2'],[3,'3'],[4,'4']]],['c0','Player 1 colour','color'],['c1','Player 2 colour','color'],['c2','Player 3 colour','color'],['c3','Player 4 colour','color']]],
sandtimer:['Sand timer','An hourglass, no numbers. On the clock: OK starts/pauses, left refills, right refills and starts, hold OK for the menu',[['minutes','Minutes','number'],['sound','Sound when it runs out','bool'],['sand','Sand colour','color']]],
timer:['Timer','Counts down and rings. On the clock: OK on it, left/right set the time, OK starts/pauses, hold OK for the menu',[['seconds','Seconds','number'],['sound','Sound when done','bool']]],
stopwatch:['Stopwatch','On the clock: OK starts/pauses, left resets, right shows a lap time',[]],
pomodoro:['Pomodoro','Focus / break rounds. On the clock: OK starts/pauses, left resets, right skips to the next part',[['work','Focus minutes','number'],['short','Break minutes','number'],['long','Long break minutes','number'],['rounds','Focus sessions before a long break','number'],['sound','Sounds','bool']]],
pixelart:['Pixel art','Draw a picture or an animation, or import a GIF',[['fps','Frames per second','number']]],
sensor:['Sensor','Temperature, humidity or battery',[['which','Show','select',[['temp','Temperature'],['hum','Humidity'],['bat','Battery']]],['color','Colour','color']]]};
const TZ=[['Europe/Copenhagen','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Berlin','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Stockholm','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Oslo','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Amsterdam','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Paris','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Madrid','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Rome','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/Warsaw','CET-1CEST,M3.5.0,M10.5.0/3'],['Europe/London','GMT0BST,M3.5.0/1,M10.5.0'],['Europe/Dublin','GMT0IST,M3.5.0/1,M10.5.0'],['Europe/Lisbon','WET0WEST,M3.5.0/1,M10.5.0'],['Europe/Helsinki','EET-2EEST,M3.5.0/3,M10.5.0/4'],['Europe/Athens','EET-2EEST,M3.5.0/3,M10.5.0/4'],['Europe/Istanbul','<+03>-3'],['Europe/Moscow','MSK-3'],['America/New_York','EST5EDT,M3.2.0,M11.1.0'],['America/Chicago','CST6CDT,M3.2.0,M11.1.0'],['America/Denver','MST7MDT,M3.2.0,M11.1.0'],['America/Phoenix','MST7'],['America/Los_Angeles','PST8PDT,M3.2.0,M11.1.0'],['America/Anchorage','AKST9AKDT,M3.2.0,M11.1.0'],['Pacific/Honolulu','HST10'],['America/Sao_Paulo','<-03>3'],['America/Mexico_City','CST6'],['Asia/Dubai','<+04>-4'],['Asia/Kolkata','IST-5:30'],['Asia/Bangkok','<+07>-7'],['Asia/Shanghai','CST-8'],['Asia/Singapore','<+08>-8'],['Asia/Tokyo','JST-9'],['Asia/Seoul','KST-9'],['Australia/Perth','AWST-8'],['Australia/Brisbane','AEST-10'],['Australia/Sydney','AEST-10AEDT,M10.1.0,M4.1.0/3'],['Pacific/Auckland','NZST-12NZDT,M9.5.0,M4.1.0/3'],['Africa/Johannesburg','SAST-2'],['UTC','UTC0']];
function field(k,l,t,o,v){
 if(t==='bool')return `<div class=fi><label>${l}</label><label class=sw><input type=checkbox data-k=${k} ${v?'checked':''}><i></i></label></div>`;
 let i;if(t==='select')i=`<select data-k=${k}>${o.map(([a,b])=>`<option value="${a}" ${a==v?'selected':''}>${b}</option>`).join('')}</select>`;
 else if(t==='color')i=`<input type=color data-k=${k} value="${esc(v||'#ffffff')}">`;
 else if(t==='number')i=`<input type=number step=any data-k=${k} value="${esc(v)}">`;
 else if(t==='datetime')i=`<input type=datetime-local data-k=${k} value="${esc(v)}">`;
 else if(t==='icon')i=`<input type=hidden data-k=${k} value="${esc(v||'')}"><div class=icons data-for=${k}><button type=button class="no ${v?'':'on'}" data-v="">None</button>${Object.keys(ICONS).map(n=>`<button type=button title="${esc(n)}" data-v="${esc(n)}" class="${n===v?'on':''}"><canvas data-i="${esc(n)}"></canvas></button>`).join('')}</div>`;
 else i=`<input type=${t==='password'?'password':'text'} data-k=${k} value="${esc(v)}">`;
 return `<div class=f data-f=${k}><label>${l}</label>${i}</div>`}
function wire(root){$$('canvas[data-i]',root).forEach(c=>icon(c,ICONS[c.dataset.i]));
 $$('.icons',root).forEach(s=>$$('button',s).forEach(b=>b.onclick=()=>{$$('button',s).forEach(x=>x.classList.toggle('on',x===b));$(`[data-k=${s.dataset.for}]`,root).value=b.dataset.v}))}
function collect(root){const o={};$$('[data-k]',root).forEach(e=>o[e.dataset.k]=e.type==='checkbox'?e.checked:e.type==='number'?(e.value===''?0:+e.value):e.value);return o}
function modal(h){$('#mbox').innerHTML=h;$('#modal').classList.add('open');$$('[data-x]',$('#mbox')).forEach(b=>b.onclick=close)}
function close(){$('#modal').classList.remove('open')}$('#modal').onclick=e=>{if(e.target.id==='modal')close()};
async function load(){S=await api('GET','/api/state');render()}
function render(){const st=S.stats,s=S.settings;$('#title').textContent=s.name;$('#ver').textContent='v'+st.version;document.title=s.name;
 const nas=$('#nas');if(s.nasUrl){nas.style.display='';nas.href=s.nasUrl}else nas.style.display='none';
 const up=st.uptime,ut=up>86400?`${up/86400|0}d ${up/3600%24|0}h`:up>3600?`${up/3600|0}h ${up/60%60|0}m`:`${up/60|0}m`;
 $('#stats').innerHTML=[['Time',st.timeSynced?new Date(st.time*1000).toLocaleTimeString('en-GB',{timeZone:TZ.find(t=>t[0]===s.tzName)?s.tzName:undefined}):'not synced'],['Battery',st.bat+'%'],['Wi-Fi',st.wifi_signal+' dBm'],['Temp',st.temp!=null?st.temp+'°':'–'],['Humidity',st.hum!=null?st.hum+'%':'–'],['Uptime',ut]].map(([a,b])=>`<div class=stat><span>${a}</span><b>${esc(b)}</b></div>`).join('');
 $('#pwr').textContent=st.matrix?'Screen off':'Screen on';if(document.activeElement!==$('#bri'))$('#bri').value=s.brightness;
 if(tab==='apps'&&!$('#modal.open'))renderApps()}
$('#pwr').onclick=()=>post('/api/power',{power:!S.stats.matrix}).then(load);
let bt;$('#bri').oninput=e=>{clearTimeout(bt);bt=setTimeout(()=>post('/api/settings',{brightness:+e.target.value}),150)};
$$('.tabs a').forEach(a=>a.onclick=()=>{tab=a.dataset.t;$$('.tabs a').forEach(x=>x.classList.toggle('on',x===a));({apps:renderApps,notify:renderNotify,alarms:renderAlarms,settings:renderSettings,update:renderUpdate})[tab]()});
function renderApps(){const b=$('#body');
 b.innerHTML=`<div class=row style="margin-bottom:10px"><span class=muted>The first app is home. Left/right on the clock browse apps in this order, OK opens an app's settings, and after a while without presses it cycles through the apps marked for the cycle.</span><span class=sp></span><button class=btn id=addf>+ Folder</button><button class="btn pr" id=add>+ Add app</button></div>`+
 S.apps.map((a,i)=>`<div class="app ${a.enabled?'':'off'}"><div class=ord><button data-up=${i}>&#9650;</button><button data-dn=${i}>&#9660;</button></div>
 <div><b>${esc(a.name)}</b><span class="${a.error?'err':''}">${esc((TYPES[a.type]||[a.type])[0])}${a.folder?' · in '+esc((S.folders.find(f=>f.id===a.folder)||{}).name||'folder'):''}${a.inRotation===false?' · not in cycle':''}${a.type==='scoreboard'?' · '+(a.cfg.scores||[]).slice(0,a.cfg.players||2).join(' : '):''}${a.error?' · '+esc(a.error):a.hidden?' · hidden (nothing to show)':a.text?' · '+esc(a.text):''}</span></div>
 <div class=row><button class="btn sm" data-show="${a.id}">Show</button><button class="btn sm" data-ed=${i}>Edit</button><button class="btn sm dn" data-del=${i}>&#10005;</button><label class=sw><input type=checkbox data-tg=${i} ${a.enabled?'checked':''}><i></i></label></div></div>`).join('')+
 (S.folders.length?`<div class=card style="margin-bottom:8px"><h3>Folders</h3>${S.folders.map(f=>`<div class=row style="margin:4px 0"><canvas data-i="${esc(f.icon||'folder')}" style="width:16px;height:16px;image-rendering:pixelated"></canvas><b>${esc(f.name)}</b><span class=muted>${S.apps.filter(a=>a.folder===f.id).length} apps</span><span class=sp></span><button class="btn sm" data-rf="${f.id}">Rename</button><button class="btn sm dn" data-df="${f.id}">&#10005;</button></div>`).join('')}</div>`:'')+
 (S.pushed.length?`<div class=card><h3>Sent by other tools</h3>${S.pushed.map(p=>`<div class=row style="margin:4px 0"><span class=mono>${esc(p.name)}</span><span class=muted>${p.frame?'picture':esc(p.text)}</span><span class=sp></span><button class="btn sm" data-sp="${esc(p.name)}">Show</button></div>`).join('')}</div>`:'');
 $('#add').onclick=gallery;
 $$('canvas[data-i]',b).forEach(c=>icon(c,ICONS[c.dataset.i]));
 $('#addf').onclick=()=>{const n=prompt('Folder name');if(n)api('POST','/api/folders/save',{name:n}).then(load)};
 $$('[data-rf]').forEach(x=>x.onclick=()=>{const n=prompt('New name');if(n)api('POST','/api/folders/save',{id:x.dataset.rf,name:n}).then(load)});
 $$('[data-df]').forEach(x=>x.onclick=()=>{if(confirm('Delete this folder? Its apps move back to the top level.'))api('POST','/api/folders/delete',{id:x.dataset.df}).then(load)});
 const order=ids=>api('POST','/api/apps/order',{ids}).then(load);
 $$('[data-up]').forEach(x=>x.onclick=()=>{const i=+x.dataset.up;if(!i)return;const ids=S.apps.map(a=>a.id);[ids[i-1],ids[i]]=[ids[i],ids[i-1]];order(ids)});
 $$('[data-dn]').forEach(x=>x.onclick=()=>{const i=+x.dataset.dn,ids=S.apps.map(a=>a.id);if(i>=ids.length-1)return;[ids[i+1],ids[i]]=[ids[i],ids[i+1]];order(ids)});
 $$('[data-ed]').forEach(x=>x.onclick=()=>editor(S.apps[+x.dataset.ed].type,S.apps[+x.dataset.ed]));
 $$('[data-del]').forEach(x=>x.onclick=()=>{const a=S.apps[+x.dataset.del];if(confirm('Remove '+a.name+'?'))api('POST','/api/apps/delete',{id:a.id}).then(load)});
 $$('[data-tg]').forEach(x=>x.onchange=()=>api('POST','/api/apps/save',{id:S.apps[+x.dataset.tg].id,enabled:x.checked}).then(load));
 $$('[data-show]').forEach(x=>x.onclick=()=>post('/api/switch',{name:'a:'+x.dataset.show}));
 $$('[data-sp]').forEach(x=>x.onclick=()=>post('/api/switch',{name:'p:'+x.dataset.sp}))}
function gallery(){modal(`<div class=row><h3 style="margin:0">Add an app</h3><span class=sp></span><button class="btn sm" data-x>&#10005;</button></div><div class=form style="margin-top:12px">${Object.entries(TYPES).map(([k,[n,d]])=>`<button class=btn style="text-align:left;display:block" data-ty=${k}><b>${n}</b> <span class=muted>${d}</span></button>`).join('')}</div>`);
 $$('[data-ty]',$('#mbox')).forEach(b=>b.onclick=()=>editor(b.dataset.ty))}
function editor(type,app){const [n,,fields]=TYPES[type]||[type,'',[]],c={...(app?app.cfg:{})};
 if(type==='scoreboard'&&c.colors)c.colors.forEach((x,i)=>c['c'+i]=x);
 modal(`<div class=row><h3 style="margin:0">${app?'Edit':'Add'} · ${n}</h3><span class=sp></span><button class="btn sm" data-x>&#10005;</button></div>
 <div class=form id=ef style="margin-top:12px"><div class=two><div class=f><label>Name</label><input type=text id=an value="${esc(app?app.name:n)}"></div><div class=f><label>Seconds on screen (0 = default)</label><input type=number id=ad value="${app?app.duration:0}"></div></div>
 <div class=two><div class=f><label>Folder</label><select id=afo><option value="">None (top level)</option>${S.folders.map(f=>`<option value="${f.id}" ${app&&app.folder===f.id?'selected':''}>${esc(f.name)}</option>`).join('')}</select></div>
 <div class=fi><label>In the idle cycle</label><label class=sw><input type=checkbox id=acy ${!app||app.inRotation!==false?'checked':''}><i></i></label></div></div>
 ${fields.map(([k,l,t,o])=>field(k,l,t,o,c[k]??({h24:true,blink:true,weekday:true,showIcon:true,round:true,showMax:true,port:type==='source'?27015:25565,every:60,color:'#ffffff',color2:'#3d9bff',accent:'#ff3b30',style:'big',unit:'celsius',template:'{value}',lat:55.68,lon:12.57,start:'12-01',days:24,players:2,minutes:5,sound:true,sand:'#ffcf6b',c0:'#ff3b30',c1:'#3d9bff',c2:'#2bd96b',c3:'#ffc400',mode:'step',showNumber:true,pine:true,body:'#f2eee4',marks:'#d01818',seconds:300,work:25,short:5,long:15,rounds:4,fps:4})[k])).join('')}
 ${type==='pixelart'?'<div id=pxed class=form></div>':''}
 <div class=row><span class=sp></span><button class=btn data-x>Cancel</button><button class="btn pr" id=sv>${app?'Save':'Add'}</button></div></div>`);
 const ef=$('#ef');wire(ef);
 const px=type==='pixelart'?pxEditor($('#pxed'),app):null;
 const show=()=>{const v=collect(ef);const g=$('[data-f=color2]',ef);if(g)g.style.display=v.colorMode==='gradient'?'':'none'};ef.oninput=show;show();
 $('#sv').onclick=async()=>{try{const v=collect(ef);const r=await api('POST','/api/apps/save',{id:app?.id,type,name:$('#an').value,duration:+$('#ad').value||0,folder:$('#afo').value,inRotation:$('#acy').checked,cfg:fixCfg(type,{...v})});
 if(px)await px.upload(r.id||app?.id,+v.fps||4);close();toast('Saved');load()}catch(e){toast(e.message)}}}
// ---- pixel art editor ----
const PAL=['#ffffff','#9aa5b1','#000000','#ff3b30','#ff9f1c','#ffc400','#2bd96b','#3ee0a1','#22d3ee','#3d9bff','#2f4dff','#8b5cf6','#ff2d95','#8b5a2b'];
function pxEditor(root,app){const P={w:+(app?.cfg.w||32),h:+(app?.cfg.h||8),f:[],cur:0,col:'#ff3b30',tool:'pen',timer:null};
 const blank=()=>new Array(P.w*P.h).fill(0);P.f=[blank()];
 root.innerHTML=`<div class=f><label>Shape</label><select id=pxo><option value=32x8>Lying (32×8)</option><option value=8x32 ${P.h>P.w?'selected':''}>Standing (8×32)</option></select></div>
 <canvas id=pxc style="touch-action:none;cursor:crosshair;max-width:100%;border-radius:8px;background:#050608;justify-self:start"></canvas>
 <div class=row><input type=color id=pxcol value="${P.col}" style="width:52px">${PAL.map(c=>`<button class=btn style="background:${c};width:24px;height:24px;padding:0" data-pc="${c}"></button>`).join('')}</div>
 <div class=row>${[['pen','Pen'],['erase','Erase'],['fill','Fill']].map(([k,l])=>`<button class="btn sm" data-tool=${k}>${l}</button>`).join('')}<span class=sp></span><button class="btn sm" id=pxclr>Clear frame</button></div>
 <div class=row id=pxfr style="gap:5px"></div>
 <div class=row><button class="btn sm" id=pxadd>+ Frame</button><button class="btn sm" id=pxdup>Duplicate</button><button class="btn sm dn" id=pxdel>Delete frame</button><button class="btn sm" id=pxplay>&#9654; Play</button><button class="btn sm" id=pximp>Import image / GIF…</button><input type=file id=pxfile accept="image/*" hidden></div>
 <p class=muted style="margin:0" id=pxinfo></p>`;
 const cv=$('#pxc',root),g=cv.getContext('2d');
 const cell=()=>P.w>P.h?16:12;
 const hex2=c=>parseInt(c.slice(1),16),css=n=>'#'+(n&0xffffff).toString(16).padStart(6,'0');
 function draw(fr=P.f[P.cur]){const s=cell();cv.width=P.w*s;cv.height=P.h*s;g.fillStyle='#050608';g.fillRect(0,0,cv.width,cv.height);
  for(let i=0;i<P.w*P.h;i++){const x=i%P.w,y=i/P.w|0;g.fillStyle=fr[i]?css(fr[i]):'#14171f';g.fillRect(x*s+1,y*s+1,s-2,s-2)}}
 function strip(){$('#pxfr',root).innerHTML=P.f.map((fr,i)=>`<canvas data-fr=${i} style="cursor:pointer;border-radius:4px;outline:${i===P.cur?'2px solid var(--a)':'1px solid var(--l)'};image-rendering:pixelated;height:${P.w>P.h?24:48}px"></canvas>`).join('');
  $$('[data-fr]',root).forEach(c=>{const fr=P.f[+c.dataset.fr];c.width=P.w;c.height=P.h;const x=c.getContext('2d'),im=x.createImageData(P.w,P.h);fr.forEach((v,i)=>im.data.set([v>>16&255,v>>8&255,v&255,255],i*4));x.putImageData(im,0,0);c.onclick=()=>{P.cur=+c.dataset.fr;draw();strip()}});
  $('#pxinfo',root).textContent=`${P.f.length} frame${P.f.length>1?'s':''} (up to 60)`}
 function at(e){const r=cv.getBoundingClientRect(),s=r.width/P.w;const x=Math.floor((e.clientX-r.left)/s),y=Math.floor((e.clientY-r.top)/s);return x>=0&&y>=0&&x<P.w&&y<P.h?y*P.w+x:-1}
 function paint(i){if(i<0)return;const fr=P.f[P.cur];const c=P.tool==='erase'?0:(hex2(P.col)||1);
  if(P.tool==='fill'){const from=fr[i];if(from===c)return;const st=[i];while(st.length){const k=st.pop();if(k<0||k>=fr.length||fr[k]!==from)continue;fr[k]=c;const x=k%P.w;st.push(k-P.w,k+P.w);if(x>0)st.push(k-1);if(x<P.w-1)st.push(k+1)}}
  else fr[i]=c;draw()}
 let down=false;cv.onpointerdown=e=>{down=true;cv.setPointerCapture(e.pointerId);paint(at(e))};cv.onpointermove=e=>{if(down&&P.tool!=='fill')paint(at(e))};cv.onpointerup=()=>{down=false;strip()};
 $('#pxcol',root).oninput=e=>{P.col=e.target.value};
 $$('[data-pc]',root).forEach(b=>b.onclick=()=>{P.col=b.dataset.pc;$('#pxcol',root).value=P.col;if(P.tool==='erase')P.tool='pen'});
 $$('[data-tool]',root).forEach(b=>b.onclick=()=>{P.tool=b.dataset.tool;$$('[data-tool]',root).forEach(x=>x.style.borderColor=x===b?'var(--a)':'')});
 $('#pxclr',root).onclick=()=>{P.f[P.cur]=blank();draw();strip()};
 $('#pxadd',root).onclick=()=>{if(P.f.length>=60)return;P.f.splice(P.cur+1,0,blank());P.cur++;draw();strip()};
 $('#pxdup',root).onclick=()=>{if(P.f.length>=60)return;P.f.splice(P.cur+1,0,[...P.f[P.cur]]);P.cur++;draw();strip()};
 $('#pxdel',root).onclick=()=>{if(P.f.length<2)return;P.f.splice(P.cur,1);P.cur=Math.max(0,P.cur-1);draw();strip()};
 $('#pxplay',root).onclick=e=>{if(P.timer){clearInterval(P.timer);P.timer=null;e.target.innerHTML='&#9654; Play';draw();return}
  let i=0;const fps=+(collect($('#ef')).fps)||4;P.timer=setInterval(()=>{if(!$('#pxc'))return clearInterval(P.timer);draw(P.f[i++%P.f.length])},1000/fps);e.target.textContent='■ Stop'};
 $('#pxo',root).onchange=e=>{const [w,h]=e.target.value.split('x').map(Number);if(w===P.w)return;
  P.f=P.f.map(fr=>{const o=new Array(w*h).fill(0);for(let y=0;y<P.h;y++)for(let x=0;x<P.w;x++){const nx=P.h-1-y,ny=x;o[ny*w+nx]=fr[y*P.w+x]}return o});P.w=w;P.h=h;draw();strip()};
 function grab(src,sw,sh){const c=document.createElement('canvas');c.width=P.w;c.height=P.h;const x=c.getContext('2d');x.imageSmoothingQuality='high';
  const sc=Math.max(P.w/sw,P.h/sh),dw=sw*sc,dh=sh*sc;x.drawImage(src,(P.w-dw)/2,(P.h-dh)/2,dw,dh);const d=x.getImageData(0,0,P.w,P.h).data;
  return Array.from({length:P.w*P.h},(_,i)=>d[i*4+3]<110?0:(d[i*4]<<16|d[i*4+1]<<8|d[i*4+2])||0x010101)}
 $('#pximp',root).onclick=()=>$('#pxfile',root).click();
 $('#pxfile',root).onchange=async e=>{const file=e.target.files[0];if(!file)return;
  try{if(file.type==='image/gif'&&'ImageDecoder' in window){const dec=new ImageDecoder({data:await file.arrayBuffer(),type:file.type});await dec.tracks.ready;
    const n=Math.min(60,dec.tracks.selectedTrack.frameCount),out=[];let dur=0;
    for(let i=0;i<n;i++){const {image}=await dec.decode({frameIndex:i});out.push(grab(image,image.displayWidth,image.displayHeight));dur+=image.duration||100000;image.close()}
    P.f=out;P.cur=0;const fps=Math.max(1,Math.min(30,Math.round(n*1e6/dur)));const fi=$('[data-k=fps]',$('#ef'));if(fi)fi.value=fps;toast(n+' frames imported')}
   else{const img=new Image();img.src=URL.createObjectURL(file);await img.decode();P.f[P.cur]=grab(img,img.naturalWidth,img.naturalHeight);URL.revokeObjectURL(img.src)}
   draw();strip()}catch(err){toast('Could not read that image: '+err.message)}};
 if(app&&app.cfg.frames>0)fetch('/api/pixelart?id='+app.id).then(r=>r.arrayBuffer()).then(b=>{const u=new Uint8Array(b),n=P.w*P.h*3;if(!u.length)return;P.f=[];
  for(let o=0;o+n<=u.length;o+=n){const fr=[];for(let i=0;i<P.w*P.h;i++)fr.push(u[o+i*3]<<16|u[o+i*3+1]<<8|u[o+i*3+2]);P.f.push(fr)}P.cur=0;draw();strip()}).catch(()=>{});
 draw();strip();$('[data-tool=pen]',root).style.borderColor='var(--a)';
 return {async upload(id,fps){const n=P.w*P.h,b=new Uint8Array(P.f.length*n*3);P.f.forEach((fr,k)=>fr.forEach((v,i)=>{b.set([v>>16&255,v>>8&255,v&255],(k*n+i)*3)}));
  const fd=new FormData();fd.append('frames',new Blob([b]),'frames.bin');
  const r=await fetch(`/api/pixelart?id=${id}&w=${P.w}&h=${P.h}&fps=${fps}`,{method:'POST',body:fd});if(!r.ok){const j=await r.json().catch(()=>({}));throw new Error(j.error||'Upload failed')}}}}
function fixCfg(type,v){if(type==='scoreboard'){v.colors=[v.c0,v.c1,v.c2,v.c3];v.players=+v.players;['c0','c1','c2','c3'].forEach(k=>delete v[k])}return v}
function renderNotify(){$('#body').innerHTML=`<div class=card><div class=form id=nf>${field('text','Message','text',0,'Hello!')}${field('icon','Icon','icon',0,'bell')}
 <div class=two>${field('color','Colour','color',0,'#ffffff')}${field('duration','Seconds','number',0,6)}</div>
 <div class=two>${field('sound','Sound','select',[['','None'],['beep','Beep'],['chime','Chime'],['rise','Rise'],['alert','Alert']],'')}<div></div></div>
 <div class=two>${field('rainbow','Rainbow text','bool',0,false)}${field('hold','Stay until the middle button','bool',0,false)}</div>
 <div class=row><button class="btn pr" id=sn>Send</button><button class=btn id=dn>Dismiss</button></div>
 <p class=muted>From anything on your network: <span class=mono>POST http://${location.host}/api/notify</span> with <span class=mono>{"text":"Hi","icon":"bell","sound":"chime"}</span>, or <span class=mono>http://${location.host}/api/notify?text=Hi</span></p></div></div>`;
 wire($('#nf'));$('#sn').onclick=()=>post('/api/notify',collect($('#nf'))).then(()=>toast('Sent'));$('#dn').onclick=()=>post('/api/notify/dismiss')}
const DAYN=['M','T','W','T','F','S','S'];
const tm=(h,m)=>String(h).padStart(2,'0')+':'+String(m).padStart(2,'0');
function renderAlarms(){const s=S.settings;let A=JSON.parse(JSON.stringify(s.alarms||[]));const N={...s.night};
 const SOUNDS=[['rise','Rise'],['chime','Chime'],['beep','Beep'],['alert','Alert']];
 function draw(){$('#body').innerHTML=`<div class=two><div class=card><h3>Alarms</h3><div class=form>
  ${A.map((a,i)=>`<div class=card style="padding:12px;background:var(--p2)"><div class=row><input type=time data-at=${i} value="${tm(a.h,a.m)}" style="width:auto;background:#0c0f15;border:1px solid var(--l2);border-radius:9px;padding:7px 9px">
   <span class=sp></span><label class=sw><input type=checkbox data-on=${i} ${a.on?'checked':''}><i></i></label><button class="btn sm dn" data-rm=${i}>&#10005;</button></div>
   <div class=row style="margin-top:8px">${DAYN.map((d,k)=>`<button class="btn sm" data-day="${i},${k}" style="min-width:32px;${a.days>>k&1?'background:var(--a);color:#04110b;border-color:var(--a)':''}">${d}</button>`).join('')}</div>
   <div class=two style="margin-top:8px"><select data-snd=${i}>${SOUNDS.map(([v,l])=>`<option value=${v} ${a.sound===v?'selected':''}>${l}</option>`).join('')}</select><input type=text data-lb=${i} placeholder="Label (optional)" value="${esc(a.label||'')}"></div></div>`).join('')||'<p class=muted style="margin:0">No alarms yet.</p>'}
  <div class=row><button class=btn id=aadd ${A.length>=8?'disabled':''}>+ Alarm</button><span class=sp></span><span class=muted>Snooze</span><input type=number id=snz value="${s.snooze||9}" style="width:70px"><span class=muted>min</span></div>
  <div class=row><button class="btn pr" id=asave>Save alarms</button></div>
  <p class=muted style="margin:0">When it rings: OK snoozes, left/right or holding OK stops it. It stops by itself after 10 minutes.</p></div></div>
  <div class=card><h3>Night mode</h3><div class=form id=nf2>
  ${field('on','Night mode','bool',0,N.on)}
  <div class=two><div class=f><label>From</label><input type=time id=nfrom value="${tm(N.start/60|0,N.start%60)}" style="background:#0c0f15;border:1px solid var(--l2);border-radius:9px;padding:8px 10px"></div>
  <div class=f><label>To</label><input type=time id=nto value="${tm(N.end/60|0,N.end%60)}" style="background:#0c0f15;border:1px solid var(--l2);border-radius:9px;padding:8px 10px"></div></div>
  ${field('style','During the night','select',[[0,'Dim clock'],[1,'Dim red clock'],[2,'Screen off']],N.style)}
  ${field('bri','Night brightness (1-80)','number',0,N.bri)}
  <div class=row><button class="btn pr" id=nsave>Save night mode</button></div>
  <p class=muted style="margin:0">Only the clock is shown, without the cycle. A button press brings the normal screen back for 30 seconds. Alarms still ring.</p></div></div></div>`;
  const rd=()=>{$$('[data-at]').forEach(e=>{const [h,m]=e.value.split(':').map(Number);A[+e.dataset.at].h=h||0;A[+e.dataset.at].m=m||0});
   $$('[data-on]').forEach(e=>A[+e.dataset.on].on=e.checked);$$('[data-snd]').forEach(e=>A[+e.dataset.snd].sound=e.value);$$('[data-lb]').forEach(e=>A[+e.dataset.lb].label=e.value)};
  $$('[data-day]').forEach(b=>b.onclick=()=>{rd();const [i,k]=b.dataset.day.split(',').map(Number);A[i].days^=1<<k;draw()});
  $$('[data-rm]').forEach(b=>b.onclick=()=>{rd();A.splice(+b.dataset.rm,1);draw()});
  $('#aadd').onclick=()=>{rd();A.push({h:7,m:0,days:127,on:true,sound:'rise',label:''});draw()};
  $('#asave').onclick=()=>{rd();post('/api/settings',{alarms:A,snooze:+$('#snz').value||9}).then(()=>{toast('Alarms saved');load()})};
  $('#nsave').onclick=()=>{const v=collect($('#nf2'));const t=x=>{const [h,m]=x.split(':').map(Number);return (h||0)*60+(m||0)};
   post('/api/settings',{night:{on:v.on,start:t($('#nfrom').value),end:t($('#nto').value),style:+v.style,bri:+v.bri||6}}).then(()=>{toast('Night mode saved');load()})}}
 draw()}
function renderSettings(){const s=S.settings;const tzKnown=TZ.some(t=>t[0]===s.tzName);
 $('#body').innerHTML=`<div class=two><div class=card><h3>Clock</h3><div class=form id=sf>
 ${field('name','Name','text',0,s.name)}
 <div class=f><label>Time zone</label><select id=tzs>${TZ.map(([n])=>`<option ${n===s.tzName?'selected':''}>${n}</option>`).join('')}<option value=custom ${tzKnown?'':'selected'}>Other (POSIX rule)</option></select></div>
 <div class=f id=tzc style="display:${tzKnown?'none':''}"><label>POSIX time zone rule</label><input type=text id=tzp class=mono value="${esc(s.tz)}"></div>
 ${field('appSeconds','Seconds per app','number',0,s.appSeconds)}
 ${field('rotation','Orientation','select',[[0,'Horizontal'],[1,'Vertical (turned left)'],[2,'Vertical (turned right)'],[3,'Upside down']],s.rotation)}
 ${field('transition','Transition','select',[[0,'None'],[1,'Slide'],[2,'Fade']],s.transition)}
 ${field('tempOffset','Temperature correction (°, the case warms the sensor)','number',0,s.tempOffset)}
 ${field('autoSwitch','Cycle through apps when idle','bool',0,s.autoSwitch)}
 ${field('idleSeconds','Start cycling after (seconds without a button press)','number',0,s.idleSeconds)}
 ${field('autoBrightness','Automatic brightness (slider sets the maximum)','bool',0,s.autoBrightness)}
 ${field('sound','Sounds','bool',0,s.sound)}
 ${field('nasUrl','ZeroPixel on the NAS (address, for the button at the top)','text',0,s.nasUrl)}
 <div class=row><button class="btn pr" id=ss>Save</button></div></div></div>
 <div class=card><h3>Wi-Fi</h3><div class=form id=wf><p class=muted style="margin:0">Connected to <b>${esc(s.ssid||'—')}</b>. The clock restarts after saving.</p>
 ${field('ssid','Network name','text',0,'')}${field('pass','Password','password',0,'')}<div class=row><button class="btn pr" id=sw>Save Wi-Fi</button></div></div>
 <h3 style="margin-top:22px">iPhone notifications</h3><div class=form id=bf>
 <p class=muted style="margin:0">${s.ble?'Status: <b>'+esc(s.bleStatus||'')+'</b>. ':''}Shows your iPhone's notifications on the clock over Bluetooth. Turn it on (the clock restarts), then on the iPhone open Settings → Bluetooth, tap <b>${esc(s.name)}</b>, pair, and allow it to show notifications.</p>
 ${field('ble','iPhone notifications','bool',0,s.ble)}${field('bleCalls','Show incoming calls','bool',0,s.bleCalls)}
 <div class=row><button class="btn pr" id=bsave>Save</button></div></div>
 <h3 style="margin-top:22px">Device</h3><div class=row><button class=btn id=rb>Restart clock</button></div>
 <p class=muted>Buttons: left/right browse apps · OK opens an app's settings, a folder or Settings · hold OK goes back (on home it turns the screen off) · double-press OK shows the IP.</p></div></div>`;
 $('#tzs').onchange=e=>$('#tzc').style.display=e.target.value==='custom'?'':'none';
 $('#ss').onclick=()=>{const v=collect($('#sf'));const n=$('#tzs').value;if(n==='custom'){v.tz=$('#tzp').value;v.tzName='custom'}else{v.tz=TZ.find(t=>t[0]===n)[1];v.tzName=n}v.transition=+v.transition;v.rotation=+v.rotation;post('/api/settings',v).then(()=>{toast('Saved');load()})};
 $('#sw').onclick=()=>{const v=collect($('#wf'));if(!v.ssid)return toast('Enter the network name');post('/api/wifi',v);toast('Restarting…')};
 $('#bsave').onclick=()=>{const v=collect($('#bf'));post('/api/settings',v).then(()=>toast(v.ble!==s.ble?'Saved — the clock restarts':'Saved'))};
 $('#rb').onclick=()=>{if(confirm('Restart the clock?'))post('/api/reboot')}}
async function renderUpdate(){const u=await api('GET','/api/update').catch(()=>({}));const st=S.stats;
 $('#body').innerHTML=`<div class=card><h3>Updates from GitHub</h3><p class=muted>Running v${esc(u.current||st.version)} · ${esc(u.status||'')}</p>
 <p class=muted>Last start: <b>${esc(st.resetReason||'?')}</b>${st.crashes?` · ${st.crashes} crash${st.crashes>1?'es':''} in a row`:''} · free memory ${Math.round((st.ram||0)/1024)} KB (lowest ${Math.round((st.ramMin||0)/1024)} KB)</p>
 <div class=form>${field('auto','Install updates automatically','bool',0,u.auto)}
 <div class=row><button class=btn id=chk>Check now</button>${u.available?`<button class="btn pr" id=ins>Install ${esc(u.available)}</button>`:''}</div>
 <p class=muted style="margin:0">With automatic updates off, a new version shows up as UPDATE on the clock (also in the idle cycle) and can be installed there from Settings.</p></div></div>
 <div class=card><h3>Upload a file</h3><p class=muted>Or install <span class=mono>zeropixel-clock.bin</span> from the <a style="color:var(--a)" href="https://github.com/MightyX3N/ZeroPixel/releases/tag/firmware-latest" target=_blank>firmware-latest release</a> yourself. Settings and apps are kept.</p>
 <div class=form><input type=file id=fw accept=.bin><button class="btn pr" id=go style="justify-self:start">Upload</button><progress id=pg max=100 value=0></progress><span class=muted id=res></span></div></div>`;
 $('[data-k=auto]').onchange=e=>post('/api/settings',{autoUpdate:e.target.checked}).then(()=>toast('Saved'));
 $('#chk').onclick=()=>post('/api/update/check').then(()=>{toast('Checking…');setTimeout(()=>tab==='update'&&renderUpdate(),5000)});
 if($('#ins'))$('#ins').onclick=()=>post('/api/update/install').then(()=>toast('Installing — the clock shows the progress and restarts'));
 $('#go').onclick=()=>{const f=$('#fw').files[0];if(!f)return;const x=new XMLHttpRequest(),d=new FormData();d.append('firmware',f);
 x.upload.onprogress=e=>$('#pg').value=e.loaded/e.total*100;x.onload=()=>{$('#res').textContent=x.status===200?'Done — the clock is restarting.':x.responseText;if(x.status===200)setTimeout(()=>location.reload(),9000)};
 x.onerror=()=>$('#res').textContent='Upload failed, try again.';x.open('POST','/update');x.send(d)}}
let busy=false;setInterval(async()=>{if(busy||document.hidden)return;busy=true;try{const v=await api('GET','/api/view');leds($('#led'),v.px,v.w<v.h?9:16,v.w,v.h)}catch{}busy=false},300);
setInterval(()=>{if(!$('#modal.open')&&tab==='apps')load().catch(()=>{})},5000);
(async()=>{leds($('#led'),null,16);ICONS=await api('GET','/api/icons').catch(()=>({}));await load()})();
</script></body></html>)ZPUI";
