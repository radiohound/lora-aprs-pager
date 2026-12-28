// The T-Beam's phone setup page, served at http://192.168.4.1 while Phone setup is open. The symbol sheets are the pager's.
#pragma once
static const char SETUP_PAGE[] = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>T-Beam setup</title><style>
:root{--bg:#10161d;--card:#1a232d;--fg:#e8eef4;--mute:#8da0b2;--ac:#35c46f;--bad:#ff6b5e;--line:#2c3947}
@media (prefers-color-scheme:light){:root{--bg:#f2f5f8;--card:#fff;--fg:#14202b;--mute:#5a6b7b;--ac:#12803f;--bad:#c62828;--line:#d3dbe3}}
*{box-sizing:border-box}body{margin:0 auto;background:var(--bg);color:var(--fg);font:16px/1.4 system-ui,sans-serif;padding:16px;max-width:560px}
h1{font-size:1.3rem;margin:.2em 0 .6em}h2{font-size:1rem;margin:0 0 .6em;color:var(--mute);text-transform:uppercase}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px;margin-bottom:14px}
label{display:block;margin:.7em 0 .2em;font-weight:600}small{color:var(--mute);display:block;margin-top:.2em}
input[type=text],input[type=number],select{width:100%;padding:10px;border-radius:8px;border:1px solid var(--line);background:var(--bg);color:var(--fg);font:inherit}
.row{display:flex;gap:10px}.row>div{flex:1}.chk{display:flex;align-items:center;gap:10px;margin:.7em 0}.chk input{width:22px;height:22px}.chk label{margin:0}
button{font:inherit;padding:12px 18px;border-radius:10px;border:0;background:var(--ac);color:#fff;font-weight:700;width:100%}
#msg{margin-top:10px;min-height:1.4em;font-weight:600}.ok{color:var(--ac)}.err{color:var(--bad)}
.tabs{display:flex;gap:8px;margin-bottom:8px}.tabs button{background:var(--bg);color:var(--fg);border:1px solid var(--line);padding:8px;flex:1}
.tabs button.on{border-color:var(--ac);border-width:2px}#grid{display:flex;flex-wrap:wrap;gap:4px;padding:3px}
/* the sheets are 384x144 pixels, 24 per symbol; shown at 1.5 times, so one symbol fills the 36px square (without this every button is wrong) */
#grid i,#curi{width:36px;height:36px;display:inline-block;background-color:#fff;background-size:576px 216px;border-radius:4px;outline:2px solid transparent}
#grid i.sel{outline-color:var(--ac);background-color:#cfeedd}#cur{display:flex;align-items:center;gap:10px;margin-bottom:8px}
</style></head><body><h1>T-Beam 1W setup</h1>
<form onsubmit="return save(event)">
<div class="card"><h2>Station</h2>
<label for="call">Call sign</label><input type="text" id="call" maxlength="9" autocapitalize="characters" autocomplete="off" spellcheck="false">
<small>With an SSID, like W1AW-7. Nothing is transmitted while this is N0CALL.</small>
<label for="comment">Comment</label><input type="text" id="comment" maxlength="43" autocomplete="off">
<label for="comev">Send the comment every ... beacons</label><input type="number" id="comev" min="1" max="100">
<label for="status">Status text</label><input type="text" id="status" maxlength="62" autocomplete="off"><small>Optional. Sent as a packet of its own. Empty: none.</small>
<label for="stmin">Status at most every ... minutes</label><input type="number" id="stmin" min="10" max="1440">
<label for="path">Digipeater path</label><input type="text" id="path" maxlength="20" autocapitalize="characters" autocomplete="off" spellcheck="false"><small>Usually WIDE1-1.</small></div>
<div class="card"><h2>Radio</h2>
<label for="preset">Preset</label><select id="preset" onchange="preset()"><option value="0">SF12 standard: 433.775 MHz, 125 kHz</option><option value="1">SF7 standard: 433.775 MHz, 125 kHz</option><option value="-1">Custom</option></select>
<small>You only hear stations using the same settings. Ask your local network.</small>
<div class="row"><div><label for="sf">Spreading factor</label><select id="sf" onchange="shown()"><option>5</option><option>6</option><option>7</option><option>8</option><option>9</option><option>10</option><option>11</option><option>12</option></select></div>
<div><label for="bw">Bandwidth (kHz)</label><select id="bw" onchange="shown()"><option>31.25</option><option>62.5</option><option>125</option><option>250</option><option>500</option></select></div></div>
<label for="freq">Frequency (MHz)</label><input type="number" id="freq" min="420" max="450" step="0.0025" oninput="shown()"><small>Check that you may use it.</small>
<label for="tbpwr">TX power at the antenna</label><select id="tbpwr"><option value="0">Low: 10 dBm (10 mW)</option><option value="1">Medium: 22 dBm (160 mW)</option><option value="2">High: 30 dBm (1 W)</option></select>
<small>Never transmit without an antenna.</small></div>
<div class="card"><h2>Map symbol</h2><div id="cur"><i id="curi"></i><span id="curt"></span></div>
<div class="tabs"><button type="button" id="t0" onclick="tab(0)">Primary</button><button type="button" id="t1" onclick="tab(1)">Alternate</button></div><div id="grid"></div>
<div id="ovl" style="display:none"><label for="ov">Overlay character (optional)</label><input type="text" id="ov" maxlength="1" autocapitalize="characters" autocomplete="off" oninput="ovInput()"></div></div>
<div class="card"><h2>Beacon</h2>
<div class="chk"><input type="checkbox" id="auto"><label for="auto">Automatic beacons (also after a restart)</label></div>
<div class="chk"><input type="checkbox" id="smart"><label for="smart">Smart beaconing</label></div>
<small>Faster when you go faster, and an extra beacon after a turn.</small>
<div class="row"><div><label for="moving">While moving (s)</label><input type="number" id="moving" min="30" max="3600"></div>
<div><label for="stationary">Standing still (min)</label><input type="number" id="stationary" min="1" max="120"></div></div>
<label for="movem">Counts as moved after (metres)</label><input type="number" id="movem" min="20" max="5000">
<label for="bfmt">Position format</label><select id="bfmt"><option value="1">Compressed, with course and speed (the usual)</option><option value="0">Plain text</option></select>
<div class="chk"><input type="checkbox" id="balt"><label for="balt">Send the altitude</label></div></div>
<div class="card"><h2>LACF (experimental)</h2>
<div class="chk"><input type="checkbox" id="txlacf"><label for="txlacf">Send my packets as LACF 3.0.0-dev.2</label></div>
<small>A draft format under test. Radios and iGates without it cannot read these packets. Received LACF is always read.</small></div>
<div class="card"><h2>Power saving</h2><div class="chk"><input type="checkbox" id="gpssl"><label for="gpssl">Save power while the screen is off</label></div>
<small>The GPS is switched off while standing still and checks now and then, and the radio listens in short bursts where the settings allow it.</small></div>
<div class="card"><h2>Bluetooth</h2>
<label for="bton">Bluetooth</label><select id="bton"><option value="0">Off</option><option value="1">On: pass all packets heard to the phone</option><option value="2">On: pass only my messages</option></select>
<label for="bletx">What a phone app may have the T-Beam transmit</label><select id="bletx"><option value="0">Nothing</option><option value="1">Messages from my call sign</option><option value="2">Any packet from my call sign</option><option value="3">iGate: also internet messages</option></select>
<small>The choice is saved. It needs a call sign.</small></div>
<div class="card"><h2>Screen and clock</h2>
<label for="off">Turn the screen off after</label><select id="off"><option value="0">Never</option><option value="30">30 seconds</option><option value="60">1 minute</option><option value="300">5 minutes</option></select>
<label for="bright">Screen brightness</label><select id="bright"><option value="255">High</option><option value="160">Medium</option><option value="10">Low</option></select>
<label for="tz">Time zone (hours from UTC)</label><input type="number" id="tz" min="-12" max="14">
<div class="chk"><input type="checkbox" id="dst"><label for="dst">Add an hour in US daylight saving time</label></div></div>
<button type="submit">Save</button><div id="msg"></div></form>
<script>
const $=id=>document.getElementById(id);let T=0,tbl='/',code='[';
const TEXT=['call','comment','comev','status','stmin','path','sf','bw','freq','tbpwr','moving','stationary','movem','bfmt','off','tz','bletx','bright','bton'],TICK=['auto','smart','balt','dst','gpssl','txlacf'];
function ic(el,t,c){const i=c.charCodeAt(0)-33;el.style.backgroundImage='url(sym'+t+'.png)';el.style.backgroundPosition='-'+((i%16)*36)+'px -'+(Math.floor(i/16)*36)+'px'}
function show(){$('curt').textContent='Table '+tbl+'  Symbol '+code;ic($('curi'),tbl=='/'?0:1,code);document.querySelectorAll('#grid i').forEach(e=>e.classList.toggle('sel',e.dataset.c==code&&(T==0?tbl=='/':tbl!='/')))}
function tab(t){T=t;$('t0').classList.toggle('on',t==0);$('t1').classList.toggle('on',t==1);$('ovl').style.display=t?'block':'none';if(t==0)tbl='/';else if(tbl=='/')tbl='\\';build();show()}
function build(){const g=$('grid');g.innerHTML='';for(let n=0;n<94;n++){const c=String.fromCharCode(33+n),e=document.createElement('i');e.dataset.c=c;e.title=c;ic(e,T,c);e.onclick=()=>{code=c;if(T==0)tbl='/';else if(!/[0-9A-Z]/.test(tbl))tbl='\\';show()};g.appendChild(e)}}
const PRE=[[12,125,433.775],[7,125,433.775]];
function shown(){$('preset').value=String(PRE.findIndex(p=>p[0]==$('sf').value&&p[1]==$('bw').value&&Math.abs(p[2]-$('freq').value)<1e-6))}
function preset(){const k=+$('preset').value;if(k>=0){$('sf').value=PRE[k][0];$('bw').value=PRE[k][1];$('freq').value=PRE[k][2].toFixed(4)}}
function ovInput(){const v=$('ov').value.toUpperCase();$('ov').value=v;tbl=/^[0-9A-Z]$/.test(v)?v:'\\';show()}
function load(){fetch('settings.json').then(r=>r.json()).then(s=>{TEXT.forEach(k=>$(k).value=String(s[k]));TICK.forEach(k=>$(k).checked=!!s[k]);$('freq').value=Number(s.freq).toFixed(4);shown();
 tbl=s.table;code=s.sym;T=tbl=='/'?0:1;$('ov').value=/^[0-9A-Z]$/.test(tbl)?tbl:'';tab(T)}).catch(()=>{$('msg').textContent='Could not load the settings';$('msg').className='err'})}
async function save(ev){ev.preventDefault();const m=$('msg');m.className='';m.textContent='Saving...';const p=new URLSearchParams({table:tbl,sym:code});
 TEXT.forEach(k=>p.set(k,$(k).value));TICK.forEach(k=>p.set(k,$(k).checked?1:0));
 try{const j=await(await fetch('save',{method:'POST',body:p})).json();m.textContent=j.ok?'Saved. Hold IO17 on the T-Beam to close setup.':j.error;m.className=j.ok?'ok':'err'}catch(e){m.textContent='Could not reach the T-Beam';m.className='err'}return false}
load();
</script></body></html>)HTML";
