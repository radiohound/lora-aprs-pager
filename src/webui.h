// The phone setup page, served by the pager at http://192.168.4.1 while the setup screen is open.
// One self-contained page: no external files except the two symbol sheets (sym0.png, sym1.png, embedded in the firmware).
#pragma once
static const char SETUP_PAGE[] = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Pager setup</title>
<style>
:root{--bg:#10161d;--card:#1a232d;--fg:#e8eef4;--mute:#8da0b2;--ac:#35c46f;--bad:#ff6b5e;--line:#2c3947}
@media (prefers-color-scheme:light){:root{--bg:#f2f5f8;--card:#fff;--fg:#14202b;--mute:#5a6b7b;--ac:#12803f;--bad:#c62828;--line:#d3dbe3}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:16px/1.4 system-ui,sans-serif;padding:16px;max-width:560px;margin:auto}
h1{font-size:1.3rem;margin:.2em 0 .6em}h2{font-size:1rem;margin:0 0 .6em;color:var(--mute);text-transform:uppercase;letter-spacing:.05em}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px;margin-bottom:14px}
label{display:block;margin:.7em 0 .2em;font-weight:600}small{color:var(--mute);display:block;margin-top:.2em}
input[type=text],input[type=number],select{width:100%;padding:10px;border-radius:8px;border:1px solid var(--line);background:var(--bg);color:var(--fg);font:inherit}
input[type=range]{width:100%}.row{display:flex;gap:10px}.row>div{flex:1}
.chk{display:flex;align-items:center;gap:10px;margin:.7em 0}.chk input{width:22px;height:22px}.chk label{margin:0}
summary{font-weight:700;color:var(--mute);text-transform:uppercase;letter-spacing:.05em;cursor:pointer}details[open] summary{margin-bottom:.6em}
button{font:inherit;padding:12px 18px;border-radius:10px;border:0;background:var(--ac);color:#fff;font-weight:700;width:100%}
#msg{margin-top:10px;min-height:1.4em;font-weight:600}.ok{color:var(--ac)}.err{color:var(--bad)}
.tabs{display:flex;gap:8px;margin-bottom:8px}.tabs button{background:var(--bg);color:var(--fg);border:1px solid var(--line);padding:8px;width:auto;flex:1;font-weight:600}
.tabs button.on{background:var(--ac);color:#fff;border-color:var(--ac)}
#grid{display:flex;flex-wrap:wrap;gap:3px;max-height:260px;overflow:auto;padding:4px;background:#c9d3dc;border-radius:8px}
#grid i{width:36px;height:36px;display:block;background-size:576px 216px;border-radius:4px;cursor:pointer;outline:2px solid transparent}
#grid i.sel{outline-color:#e53935;background-color:#fff}
#cur{display:flex;align-items:center;gap:10px;margin:8px 0}#cur i{width:36px;height:36px;background-size:576px 216px;background-color:#c9d3dc;border-radius:4px}
</style></head><body>
<h1>T-LoRa Pager setup</h1>
<form id="f" onsubmit="return save(event)">
<div class="card"><h2>Station</h2>
<label for="call">Call sign</label><input type="text" id="call" maxlength="9" autocapitalize="characters" autocomplete="off" spellcheck="false">
<small>With an SSID, like W1AW-7. The pager will not transmit while this is N0CALL.</small>
<label for="comment">Comment</label><input type="text" id="comment" maxlength="43" autocomplete="off"><small>Up to 43 characters, shown next to your position.</small>
<label for="comev">Send the comment every ... beacons</label><input type="number" id="comev" min="1" max="100" inputmode="numeric"><small>1 sends it with every beacon. 5 sends it with the first, the 6th, the 11th and so on. The other beacons are shorter.</small>
<label for="status">Status text</label><input type="text" id="status" maxlength="62" autocomplete="off"><small>Optional. Sent as an APRS status report, a packet of its own, so each one is one more transmission. Empty: none is sent.</small>
<label for="stmin">Status at most every ... minutes</label><input type="number" id="stmin" min="10" max="1440" inputmode="numeric"><small>It follows a beacon, 20 seconds later; the first one after the pager has been on for 10 minutes. Without beacons none is sent.</small>
<label for="path">Digipeater path</label><input type="text" id="path" maxlength="20" autocapitalize="characters" autocomplete="off" spellcheck="false"><small>Usually WIDE1-1.</small>
</div>

<div class="card"><h2>Radio</h2>
<label for="preset">Preset</label><select id="preset" onchange="preset()"><option value="0">SF12 standard: 433.775 MHz, 125 kHz</option><option value="1">SF7 standard: 433.775 MHz, 125 kHz</option><option value="-1">Custom</option></select>
<small>You only hear stations using the same settings, and only they hear you. Most use SF12; some networks use SF7. Ask your local one.</small>
<div class="row"><div><label for="sf">Spreading factor</label><select id="sf" onchange="custom()"><option>5</option><option>6</option><option>7</option><option>8</option><option>9</option><option>10</option><option>11</option><option>12</option></select></div>
<div><label for="bw">Bandwidth (kHz)</label><select id="bw" onchange="custom()"><option>31.25</option><option>62.5</option><option>125</option><option>250</option><option>500</option></select></div></div>
<label for="freq">Frequency (MHz)</label><input type="number" id="freq" min="420" max="450" step="0.0025" inputmode="decimal" oninput="custom()">
<small>420 to 450 MHz, in steps of 0.0025. A 70-byte beacon takes <b id="air">?</b> on the air. Lower spreading factors are faster and reach less far; SF5 and SF6 only work with radios that support them. Check that you may use the frequency.</small></div>

<div class="card"><h2>Map symbol</h2>
<div id="cur"><i id="curi"></i><span id="curt"></span></div>
<div class="tabs"><button type="button" id="t0" onclick="tab(0)">Primary</button><button type="button" id="t1" onclick="tab(1)">Alternate</button></div>
<div id="grid"></div>
<div id="ovl" style="display:none"><label for="ov">Overlay character (optional)</label><input type="text" id="ov" maxlength="1" autocapitalize="characters" autocomplete="off" oninput="ovInput()"><small>One letter or digit drawn on the symbol, like I or L on a diamond.</small></div></div>

<div class="card"><h2>Beacon</h2>
<div class="row"><div><label for="txdbm">TX power (dBm)</label><input type="number" id="txdbm" min="2" max="22"></div>
<div><label for="movem">Moved (metres)</label><input type="number" id="movem" min="20" max="5000"></div></div>
<div class="row"><div><label for="moving">While moving (s)</label><input type="number" id="moving" min="30" max="3600"></div>
<div><label for="stationary">Standing still (min)</label><input type="number" id="stationary" min="1" max="120"></div></div>
<small>While moving it beacons after the pager has moved the distance above and at least the moving time has passed. Standing still, it beacons at the long interval.</small>
<label for="bfmt">Position format</label><select id="bfmt"><option value="1">Compressed, with course and speed (the usual)</option><option value="0">Plain text</option></select>
<small>Compressed is shorter, and others can see which way you are going and how fast. The altitude below is optional.</small>
<div class="chk"><input type="checkbox" id="balt"><label for="balt">Send the altitude</label></div>
<div class="chk"><input type="checkbox" id="smart"><label for="smart">Smart beaconing</label></div><small>The While moving time above is then used at 90 km/h (56 mph) and faster. Slower, it is longer in proportion, up to 3 times: with 60 seconds, 90 s at 60 km/h and 180 s at 30 km/h or less. An extra beacon goes out just after a turn, at least 45 seconds after the last one. <span id="turnnote">With the screen off the GPS sleeps between fixes, and the gyro wakes it early when the pager turns.</span></small>
<div class="chk"><input type="checkbox" id="auto"><label for="auto">Start beaconing when switched on</label></div></div>

<div class="card"><h2>Pager</h2>
<label for="dim">Dim the screen after</label><select id="dim"><option value="0">Never</option><option value="15">15 seconds</option><option value="30">30 seconds</option><option value="60">1 minute</option><option value="120">2 minutes</option><option value="300">5 minutes</option></select>
<label for="off">Turn the screen off after</label><select id="off"><option value="0">Never</option><option value="60">1 minute</option><option value="120">2 minutes</option><option value="300">5 minutes</option><option value="600">10 minutes</option><option value="1800">30 minutes</option></select>
<small>Any key or knob turn brings the screen back at once, exactly as it was. There is no lock screen. A new message also wakes it.</small>
<div class="chk"><input type="checkbox" id="baticon"><label for="baticon">Battery shape in the top right corner</label></div>
<div class="chk"><input type="checkbox" id="haptic"><label for="haptic">Haptic feedback</label></div>
<label for="msgsnd">Sound for a received message</label><select id="msgsnd"><option value="1">Robot chirps</option><option value="5">Text to Speech (read aloud)</option><option value="2">"You've got packet!"</option><option value="3">Sonar ping</option><option value="4">Classic pager</option><option value="0">Off</option></select><small>"Text to Speech (read aloud)" also says in a few words why the pager cannot do something.</small>
<small>When you save a different one, the pager plays it.</small>
<div class="chk"><input type="checkbox" id="batsnd"><label for="batsnd">Sound when the battery gets low</label></div>
<div class="chk" id="startrow" style="display:none"><input type="checkbox" id="startsnd"><label for="startsnd">Sound when it has started</label></div>
<label for="bright">Screen brightness</label><input type="range" id="bright" min="10" max="255">
<label for="vol">Speaker volume</label><input type="range" id="vol" min="1" max="5" step="1">
<small>When you save a new volume, the pager plays your message sound. Battery warnings are never quieter than the middle step.</small></div>

<div class="card"><h2>Battery, screen off</h2>
<div class="chk"><input type="checkbox" id="gpssl"><label for="gpssl">GPS sleeps while the screen is off</label></div>
<label for="gpsmv" id="gpsmvl">GPS wakes for a fix every, while moving</label><select id="gpsmv"><option value="30">30 seconds</option><option value="60">1 minute</option><option value="120">2 minutes</option><option value="300">5 minutes</option></select>
<label for="gpsst">GPS wakes for a fix every, once standing still</label><select id="gpsst"><option value="1">1 minute</option><option value="2">2 minutes</option><option value="5">5 minutes</option><option value="10">10 minutes</option><option value="15">15 minutes</option><option value="30">30 minutes</option><option value="60">1 hour</option></select>
<div class="chk"><input type="checkbox" id="rxd"><label for="rxd">Radio listens in short bursts while the screen is off (saves about 2 mA; may miss weak packets)</label></div>
<div class="chk"><input type="checkbox" id="ppos"><label for="ppos">Show my position a little ahead while moving</label></div><small>The marker is drawn where you probably are now, up to 1.25 seconds of travel ahead of the last GPS fix, so you do not pass a street before it shows. Beacons and distances still use the real position. On by default.</small>
<div class="chk"><input type="checkbox" id="hgyro"><label for="hgyro">Steady the heading with the gyro</label></div><small>The map turns smoothly through corners and the arrow is not pulled off while the pager transmits. Needs heading-up. On by default.</small>
<div class="chk"><input type="checkbox" id="headup"><label for="headup">Heading-up map: the way you are moving is at the top (H key)</label></div>
<label for="mapterr">Shaded terrain on the map</label><select id="mapterr"><option value="0">Full</option><option value="1">Light</option><option value="2">Off (faster map response)</option></select>
<div class="chk"><input type="checkbox" id="tedge"><label for="tedge">Trail outline: a light edge round trails on the close-up map</label></div>
<div class="chk"><input type="checkbox" id="gpsmo"><label for="gpsmo">Wake the GPS when the pager moves (motion sensor)</label></div>
<small>With the screen off the pager sleeps and still hears every packet. The GPS is the biggest cost: it wakes briefly for a fix, and once two fixes in a row show you have not moved (or it cannot see the sky) it waits the longer time. The cost: a beacon sent while the screen is off uses the last fix, and a move is noticed at the next wake. Switch GPS sleep off to keep the GPS running (uses much more battery).</small></div>

<div class="card"><h2>LACF (experimental)</h2>
<div class="chk"><input type="checkbox" id="txlacf"><label for="txlacf">Send my packets as LACF 3.0.0-dev.2</label></div>
<small>A draft format under test. Radios and iGates without it cannot read these packets. Received LACF is always read.</small></div>

<div class="card"><h2>Digipeater</h2>
<div class="chk"><input type="checkbox" id="digimov"><label for="digimov">Only stations that have moved</label></div>
<small>The digipeater itself is off every time the pager starts and is switched on in the menu: Settings, Digipeater (fill-in or wide). It repeats plain LoRa APRS packets 3.5 seconds after hearing them, and not if another station has repeated them first. It transmits, so it needs your call sign (not N0CALL) and your licence. It never wakes the screen. Stations heard for the first time count as moved; messages and status are always repeated. Off during a voice call and at 10% battery.</small>
</div>

<div class="card"><h2>Bluetooth LE TNC</h2>
<label for="blest">Bluetooth</label><select id="blest"><option value="1">On for 5 minutes at start</option><option value="2">On</option><option value="0">Off</option></select>
<small>The choice is saved. "On for 5 minutes at start" switches it off again if no phone connects. It needs a call sign.</small>
<label for="bletx">What a phone app may have the pager transmit</label><select id="bletx"><option value="0">Nothing</option><option value="1">Messages from my call sign</option><option value="2">Any packet from my call sign</option><option value="3">iGate: also internet messages</option></select>
<small>A packet from the phone goes on the air only if it carries your call sign (any SSID) as the source, is not a third-party packet, has no internet path, and the channel is free; at most 8 a minute. The phone app sends under its own call sign, which may differ from the pager's SSID.</small>
</div>

<div class="card"><h2>LoRa Voice (experimental)</h2>
<div class="chk"><input type="checkbox" id="voice"><label for="voice">Voice calls</label></div>
<small>Push-to-talk calls between two of these devices. Both need it on. It is not encrypted, and you need a licence for the frequency.</small>
<label for="vmhz">Voice channel (MHz)</label><input type="number" id="vmhz" min="420" max="450" step="0.001" list="vch" inputmode="decimal"><datalist id="vch"><option>433.200</option><option>433.300</option><option>433.400</option><option>433.600</option></datalist>
<div class="row"><div><label for="vsf">Spreading factor</label><select id="vsf"><option>5</option><option>6</option><option>7</option><option>8</option></select></div>
<div><label for="vrate">Speech (bit/s)</label><select id="vrate"><option value="1600">1600</option><option value="2400">2400</option><option value="2401">2400 EC</option><option value="3200">3200</option></select></div></div>
<small>SF7 keeps up with every speech rate; SF8 only with 1600. A pair that cannot keep up is corrected when saved.</small>
<div class="row"><div><label for="vdbm">Voice power (dBm)</label><input type="number" id="vdbm" min="2" max="22"></div>
<div><label for="vgain">Microphone gain (dB)</label><input type="number" id="vgain" min="12" max="30"></div></div>
<div class="chk"><input type="checkbox" id="vbk"><label for="vbk">Backup copy of speech (only where it fits)</label></div>
<div class="chk"><input type="checkbox" id="vring"><label for="vring">Ring on a call</label></div>
<div class="chk"><input type="checkbox" id="vauto"><label for="vauto">Answer by itself</label></div>
<label for="vallow">Answer by itself for</label><input type="text" id="vallow" maxlength="62" autocapitalize="characters" autocomplete="off" spellcheck="false">
<small>Call signs separated by commas. Empty: only your own call sign, with any SSID.</small></div>

<div class="card"><h2>Clock</h2>
<label for="tz">Time zone (hours from UTC)</label><input type="number" id="tz" min="-12" max="14"><small>The time comes from GPS in UTC. California is -8 (Pacific standard time).</small>
<div class="chk"><input type="checkbox" id="dst"><label for="dst">Add an hour in US daylight saving time</label></div></div>

<details class="card"><summary>Troubleshooting</summary>
<small>Leave both of these ticked unless you are having problems with the GPS or the pager. Both save power. If a problem goes away with one
unticked, please report it.</small>
<div class="chk"><input type="checkbox" id="gpsoff"><label for="gpsoff">Switch GPS power off between searches</label></div>
<small><b>Saves 8 mA while pager sleeps.</b> Untick if the GPS often fails to get a fix with the screen off, or beacons show old positions.</small>
<div class="chk"><input type="checkbox" id="slow40"><label for="slow40">Slower processor (40 MHz) while the screen is off</label></div>
<small><b>Saves 12 mA during GPS search, or about 1 mA average.</b> Untick if something goes wrong only while the screen is off.</small></details>

<button type="submit">Save</button><div id="msg"></div>
</form>
<script>
const $=id=>document.getElementById(id);let T=0,tbl='/',code='[',NAME='pager';
function ic(el,t,c){const i=c.charCodeAt(0)-33;el.style.backgroundImage='url(sym'+t+'.png)';el.style.backgroundPosition='-'+((i%16)*36)+'px -'+(Math.floor(i/16)*36)+'px'}
function show(){ $('curt').textContent='Table '+tbl+'  Symbol '+code; ic($('curi'),tbl=='/'?0:1,code);
 document.querySelectorAll('#grid i').forEach(e=>e.classList.toggle('sel',e.dataset.c==code&&(T==0?tbl=='/':tbl!='/')))}
function tab(t){T=t;$('t0').classList.toggle('on',t==0);$('t1').classList.toggle('on',t==1);$('ovl').style.display=t?'block':'none';
 if(t==0)tbl='/';else if(tbl=='/')tbl='\\';build();show()}
function build(){const g=$('grid');g.innerHTML='';for(let n=0;n<94;n++){const c=String.fromCharCode(33+n),e=document.createElement('i');e.dataset.c=c;e.title=c;ic(e,T,c);
 e.onclick=()=>{code=c;if(T==0)tbl='/';else if(!/[0-9A-Z]/.test(tbl))tbl='\\';show()};g.appendChild(e)}}
const PRE=[[12,125,433.775],[7,125,433.775]];
function airtime(sf,bw,n){const ts=Math.pow(2,sf)/bw,de=ts>16?1:0,sym=8+Math.max(Math.ceil((8*n-4*sf+28+16)/(4*(sf-2*de)))*5,0),pre=((sf<7?12:8)+(sf<7?6.25:4.25))*ts;return pre+sym*ts}
function showAir(){const t=airtime(+$('sf').value,+$('bw').value,70);$('air').textContent=t<1000?Math.round(t)+' ms':(t/1000).toFixed(2)+' s'}
function shownPreset(){const k=PRE.findIndex(p=>p[0]==$('sf').value&&p[1]==$('bw').value&&Math.abs(p[2]-$('freq').value)<1e-6);$('preset').value=String(k);showAir()}
function preset(){const k=+$('preset').value;if(k>=0){$('sf').value=PRE[k][0];$('bw').value=PRE[k][1];$('freq').value=PRE[k][2].toFixed(4)}showAir()}
function custom(){shownPreset()}
function ovInput(){const v=$('ov').value.toUpperCase();$('ov').value=v;tbl=/^[0-9A-Z]$/.test(v)?v:'\\';show()}
fetch('settings.json').then(r=>r.json()).then(s=>{
 $('call').value=s.call;$('comment').value=s.comment;$('comev').value=s.comev;$('status').value=s.status;$('stmin').value=s.stmin;$('smart').checked=!!s.smart;$('bfmt').value=s.bfmt;$('balt').checked=!!s.balt;$('sf').value=s.sf;$('bw').value=String(s.bw);$('freq').value=Number(s.freq).toFixed(4);shownPreset();$('path').value=s.path;$('txdbm').value=s.txdbm;$('movem').value=s.movem;
 $('moving').value=s.moving;$('stationary').value=s.stationary;$('auto').checked=!!s.auto;$('haptic').checked=!!s.haptic;$('batsnd').checked=!!s.batsnd;$('startsnd').checked=!!s.startsnd;$('msgsnd').value=s.msgsnd;$('vol').value=s.vol;$('bright').value=s.bright;$('tz').value=s.tz;$('dst').checked=!!s.dst;$('baticon').checked=!!s.baticon;$('dim').value=s.dim;$('off').value=s.off;$('gpssl').checked=!!s.gpssl;$('gpsmv').value=s.gpsmv;$('gpsst').value=s.gpsst;$('gpsmo').checked=!!s.gpsmo;$('rxd').checked=!!s.rxd;$('slow40').checked=!!s.slow40;$('gpsoff').checked=!!s.gpsoff;$('mapterr').value=s.mapterr;$('tedge').checked=!!s.tedge;$('headup').checked=!!s.headup;$('hgyro').checked=!!s.hgyro;$('ppos').checked=!!s.ppos;
 $('digimov').checked=!!s.digimov;$('txlacf').checked=!!s.txlacf;$('bletx').value=s.bletx;$('blest').value=s.blest;
 for(const k of ['voice','vbk','vring','vauto'])$(k).checked=!!s[k];for(const k of ['vsf','vrate','vdbm','vgain','vallow'])$(k).value=s[k];$('vmhz').value=(s.vkhz/1000).toFixed(3);
 tbl=s.table;code=s.sym;T=tbl=='/'?0:1;$('ov').value=/^[0-9A-Z]$/.test(tbl)?tbl:'';tab(T)}).catch(()=>{$('msg').textContent='Could not load the settings';$('msg').className='err'});
async function save(ev){ev.preventDefault();const m=$('msg');m.className='';m.textContent='Saving...';
 const p=new URLSearchParams({call:$('call').value,digimov:$('digimov').checked?1:0,txlacf:$('txlacf').checked?1:0,bletx:$('bletx').value,path:$('path').value,table:tbl,sym:code,comment:$('comment').value,comev:$('comev').value,status:$('status').value,stmin:$('stmin').value,smart:$('smart').checked?1:0,bfmt:$('bfmt').value,balt:$('balt').checked?1:0,sf:$('sf').value,bw:$('bw').value,freq:$('freq').value,txdbm:$('txdbm').value,
  moving:$('moving').value,stationary:$('stationary').value,movem:$('movem').value,auto:$('auto').checked?1:0,haptic:$('haptic').checked?1:0,batsnd:$('batsnd').checked?1:0,startsnd:$('startsnd').checked?1:0,msgsnd:$('msgsnd').value,vol:$('vol').value,bright:$('bright').value,tz:$('tz').value,dst:$('dst').checked?1:0,baticon:$('baticon').checked?1:0,dim:$('dim').value,off:$('off').value,gpssl:$('gpssl').checked?1:0,gpsmv:$('gpsmv').value,gpsst:$('gpsst').value,gpsmo:$('gpsmo').checked?1:0,rxd:$('rxd').checked?1:0,slow40:$('slow40').checked?1:0,gpsoff:$('gpsoff').checked?1:0,headup:$('headup').checked?1:0,hgyro:$('hgyro').checked?1:0,ppos:$('ppos').checked?1:0,mapterr:$('mapterr').value,tedge:$('tedge').checked?1:0,blest:$('blest').value,vkhz:Math.round($('vmhz').value*1000),vallow:$('vallow').value.replace(/\s/g,'')});
 for(const k of ['voice','vbk','vring','vauto'])p.set(k,$(k).checked?1:0);for(const k of ['vsf','vrate','vdbm','vgain'])p.set(k,$(k).value);
 try{const r=await fetch('save',{method:'POST',body:p});const j=await r.json();m.textContent=j.ok?'Saved. The '+NAME+' is using the new settings.':j.error;m.className=j.ok?'ok':'err'}
 catch(e){m.textContent='Could not reach the '+NAME;m.className='err'}return false}
</script></body></html>)HTML";
