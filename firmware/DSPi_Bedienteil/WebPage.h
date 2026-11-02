// WebPage.h - Web-Oberflaeche des Bedienteils (wird vom ESP32 unter "/" ausgeliefert)
// API: /api/state (Zustand, schnell), /api/config (alle Einstellungen),
//      /api/cmd?key=wert (Befehle), /api/scan (WLAN-Scan), POST /api/wifi, POST /api/mqtt,
//      GET/POST /api/radiolist (Senderliste als Text, eine Zeile "Name | URL")
#pragma once

static const char WEB_PAGE[] = R"HTML(<!doctype html>
<html lang="de"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#000000">
<title>DSPi</title>
<style>
:root{--bg:#000;--panel:#14171a;--line:#24292e;--txt:#e6e6e6;--dim:#7a828a;--acc:#00bfff;--red:#ff3b30;--grn:#00e040;--yel:#ffd400}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--txt);font:15px/1.4 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
main{max-width:520px;margin:0 auto;padding:16px}
.card{background:var(--panel);border:1px solid var(--line);border-radius:14px;padding:16px;margin-bottom:12px;transition:box-shadow .15s}
.card.clip{box-shadow:0 0 0 3px var(--red)}
.card.warn{border-color:var(--acc)}
.top{display:flex;justify-content:space-between;align-items:baseline;gap:8px}
.preset{color:var(--acc);font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.src{color:var(--dim);font-size:13px}
.dot{width:9px;height:9px;border-radius:50%;background:var(--red);display:inline-block;margin-left:6px}
.dot.on{background:var(--grn)}
.badges{min-height:18px;color:var(--acc);font-size:13px;text-align:right}
.volrow{display:flex;align-items:center;gap:14px;margin:10px 0 4px}
.vol{font:600 52px/1 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-variant-numeric:tabular-nums;letter-spacing:-1px}
.vol small{font-size:18px;color:var(--dim);margin-left:4px;font-weight:400}
.vol.muted{color:var(--red)}
.meters{margin-left:auto;display:flex;gap:3px;align-items:flex-end;height:64px}
.m{width:9px;height:100%;background:#1c2024;border-radius:2px;position:relative;overflow:hidden}
.m i{position:absolute;left:0;right:0;bottom:0;background:linear-gradient(to top,var(--grn) 0 75%,var(--yel) 75% 94%,var(--red) 94%) bottom/100% 64px no-repeat}
.m b{position:absolute;left:0;right:0;height:2px;background:#fff}
.m.gap{margin-left:5px}
.slider{position:relative;margin:14px 0 6px}
input[type=range]{-webkit-appearance:none;appearance:none;width:100%;height:6px;border-radius:3px;outline:none;background:#2a2f34;margin:10px 0}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:22px;height:22px;border-radius:50%;background:#fff;border:3px solid var(--panel);box-shadow:0 0 0 1px var(--line)}
input[type=range]::-moz-range-thumb{width:18px;height:18px;border-radius:50%;background:#fff;border:3px solid var(--panel)}
#slider{height:14px;border-radius:7px;margin:0;background:linear-gradient(90deg,#1e5ac8 0%,#00beff 55%,#32d7aa 80%,#ebc83c 93%,#fa7832 100%)}
#slider::-webkit-slider-thumb{width:26px;height:26px;border-color:var(--bg)}
.shade{position:absolute;top:0;right:0;height:14px;background:rgba(0,0,0,.72);border-radius:0 7px 7px 0;pointer-events:none}
.limit{position:absolute;top:-4px;width:2px;height:22px;background:#fff;display:none;pointer-events:none}
.btns{display:flex;gap:8px;margin-top:12px}
button,select,input[type=text],input[type=password],input[type=number]{font:inherit;color:var(--txt);background:#1c2024;border:1px solid var(--line);border-radius:10px;padding:10px 14px}
button{cursor:pointer}
button:active{transform:scale(.97)}
button.on{background:var(--acc);color:#001018;border-color:var(--acc);font-weight:600}
button.mute.on{background:var(--red);border-color:var(--red);color:#fff}
button.play{min-width:52px}
button.play.on{background:var(--acc);color:#001018;border-color:var(--acc)}
button.pri{background:var(--acc);color:#001018;border-color:var(--acc);font-weight:600}
.grow{flex:1}
h2{font-size:12px;font-weight:600;color:var(--dim);text-transform:uppercase;letter-spacing:.08em;margin:0}
details>summary{list-style:none;cursor:pointer;display:flex;justify-content:space-between;align-items:center}
details>summary::-webkit-details-marker{display:none}
details>summary::after{content:"\203A";color:var(--dim);font-size:20px;transition:transform .15s}
details[open]>summary::after{transform:rotate(90deg)}
details[open]>summary{margin-bottom:10px}
.chips{display:flex;flex-wrap:wrap;gap:8px;margin-top:10px}
.chips button{padding:8px 12px}
.row{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:8px 0;border-top:1px solid var(--line)}
.row.first,summary+.row{border-top:0}
.row label{flex:1}
.rng{display:block;padding:6px 0 2px;border-top:1px solid var(--line)}
.rng .hd{display:flex;justify-content:space-between}
.rng .v{color:var(--acc);font-variant-numeric:tabular-nums}
.sw{width:50px;height:28px;border-radius:14px;background:#2a2f34;position:relative;border:0;padding:0;flex:none}
.sw::after{content:"";position:absolute;top:3px;left:3px;width:22px;height:22px;border-radius:50%;background:#9aa3ab;transition:left .15s}
.sw.on{background:var(--acc)}.sw.on::after{left:25px;background:#fff}
.sw.red.on{background:var(--red)}
.out{border-top:1px solid var(--line);padding:8px 0}
.out .hd{display:flex;justify-content:space-between;align-items:center}
.out .hd b{color:var(--acc)}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.grid2 .rng{border-top:0}
.kv{display:grid;grid-template-columns:auto 1fr;gap:4px 14px;font-size:14px}
.kv span:nth-child(odd){color:var(--dim)}
.field{display:flex;flex-direction:column;gap:4px;margin-top:10px}
.field span{color:var(--dim);font-size:13px}
.field input{width:100%}
.nets{display:flex;flex-direction:column;gap:6px;margin-top:10px}
.nets button{text-align:left;display:flex;justify-content:space-between}
.nets small{color:var(--dim)}
.hint{color:var(--dim);font-size:13px;margin-top:8px}
.msg{color:var(--acc);font-size:13px;margin-top:8px;min-height:18px}
.foot{color:var(--dim);font-size:12px;text-align:center;margin-top:4px}
.off .needdspi{opacity:.45;pointer-events:none}
.eqtop{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.eqtop select{flex:1}
.eqtop label{display:flex;align-items:center;gap:6px;color:var(--dim);font-size:13px}
#eqc{width:100%;height:220px;display:block;margin:12px 0 6px;border-radius:10px;background:#0b0d0f;touch-action:none}
.band{border-top:1px solid var(--line);padding:8px 0}
.band.sel{background:linear-gradient(90deg,rgba(0,191,255,.10),transparent);margin:0 -16px;padding:8px 16px}
.band.flat .bp{display:none}
.bh{display:flex;align-items:center;gap:8px}
.bn{width:24px;height:24px;border-radius:50%;background:#1c2024;display:grid;place-items:center;font-size:12px;color:var(--dim);flex:none}
.band.act .bn{background:var(--c);color:#000;font-weight:700}
.bh select{flex:1;padding:6px 10px}
.bp{display:grid;grid-template-columns:1.3fr 1fr 1fr;gap:8px;margin-top:6px}
.bp label{display:flex;flex-direction:column;font-size:12px;color:var(--dim)}
.bp input{padding:6px 8px;width:100%}
.bp input:disabled{opacity:.35}
.sw.sm{width:40px;height:22px;border-radius:11px}.sw.sm::after{width:16px;height:16px}.sw.sm.on::after{left:21px}
.eqsub{margin-top:14px}
/* ---- Layout: Handy eine Spalte, ab 800 px zwei, ab 1200 px drei Spalten ---- */
#app{display:flex;flex-direction:column}
.col{display:contents}
#apcard{order:0}#main{order:1}#radiocard{order:2}#presetcard{order:3}#klangcard{order:4}#eqcard{order:5}
#outcard{order:6}#testcard{order:7}#dispcard{order:8}#netcard{order:9}#statcard{order:10}#foot{order:11}
@media (min-width:800px){
  main{max-width:1080px;padding:20px}
  #app{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);grid-template-areas:"c1 c2" "c1 c3" "out out" "eq eq" "ft ft";column-gap:16px;align-items:start}
  .col{display:block}
  #c1{grid-area:c1}#c2{grid-area:c2}#c3{grid-area:c3}#outcard{grid-area:out}#eqcard{grid-area:eq}#foot{grid-area:ft}
  #outs{display:grid;grid-template-columns:repeat(auto-fill,minmax(320px,1fr));column-gap:28px}
  #eqc{height:280px}
}
@media (min-width:1200px){
  main{max-width:1560px}
  #app{grid-template-columns:repeat(3,minmax(0,1fr));grid-template-areas:"c1 c2 c3" "out out out" "eq eq eq" "ft ft ft"}
  #eqc{height:340px}
  #eqbands,#eqxo{display:grid;grid-template-columns:1fr 1fr;column-gap:28px}
  .band.sel{margin:0 -10px;padding:8px 10px}
}
.np{margin-top:10px;min-height:44px}
.np .sn{color:var(--acc);font-weight:600}
.np .ti{font-size:14px;margin-top:2px;word-break:break-word}
.np .rs{color:var(--dim);font-size:12px;margin-top:2px}
.np .rs.err{color:var(--red)}
textarea{width:100%;min-height:140px;font:13px/1.45 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;color:var(--txt);background:#1c2024;border:1px solid var(--line);border-radius:10px;padding:10px;margin-top:10px;resize:vertical}

</style></head>
<body><main id="app">

<div class="col" id="c1">
<div class="card warn" id="apcard" style="display:none">
  <h2 style="color:var(--acc)">WLAN einrichten</h2>
  <div class="hint">Das Bedienteil ist im Setup-Modus. Unten unter <b>Netzwerk</b> dein WLAN auswählen und das Passwort eingeben. Danach startet es neu und verbindet sich.</div>
</div>

<div class="card needdspi" id="main">
  <div class="top"><span class="preset" id="pname">DSPi</span><span class="src"><span id="src"></span><span class="dot" id="dot"></span></span></div>
  <div class="badges" id="badges"></div>
  <div class="volrow"><div class="vol" id="vol">--<small>dB</small></div><div class="meters" id="meters"></div></div>
  <div class="slider"><input type="range" id="slider" min="-60" max="0" step="0.5"><div class="shade" id="shade"></div><div class="limit" id="limit"></div></div>
  <div class="btns"><button id="down">&minus;</button><button class="mute grow" id="mute">Mute</button><button class="play" id="mplay" title="Radio Play/Stopp">&#9654;</button><button id="up">+</button></div>
</div>

<div class="card" id="radiocard"><div class="top"><h2>Radio</h2><button class="sw" id="radioon"></button></div>
  <div class="np"><div class="sn" id="rname">–</div><div class="ti" id="rtitle"></div><div class="rs" id="rstate"></div></div>
  <div class="chips" id="stations"></div>
  <div class="btns"><button id="rprev">&#x23EE;</button><button class="grow" id="rplay">Abspielen</button><button id="rnext">&#x23ED;</button></div>
  <details style="margin-top:12px"><summary><span class="src">Einstellungen &amp; Senderliste</span></summary>
    <div class="rng"><div class="hd"><span>Radio-Pegel</span><span class="v" id="v-radiogain"></span></div>
      <input type="range" data-k="radiogain" min="-12" max="0" step="0.5" data-u="dB"></div>
    <div class="row"><label>DSPi-Eingang automatisch auf S/PDIF</label><button class="sw" id="rauto"></button></div>
    <textarea id="rlist" spellcheck="false" placeholder="Mein Sender | http://example.com/stream.mp3"></textarea>
    <div class="hint">Eine Zeile pro Sender: <b>Name | URL</b>. MP3- und AAC-Streams, http oder https. Zeilen mit # werden ignoriert. Höchstens 16 Sender.</div>
    <div class="btns"><button class="pri grow" id="rlistsave">Senderliste speichern</button></div>
    <div class="msg" id="rlistmsg"></div>
  </details>
</div>

<div class="card needdspi" id="presetcard"><h2>Presets</h2>
  <div class="chips" id="presets"></div>
  <div class="row" style="margin-top:10px;flex-wrap:wrap"><label>Aktuelle Einstellungen speichern in</label>
    <select id="saveslot"></select><button id="savebtn">Speichern</button></div>
</div>

</div>

<div class="col" id="c2">
<details class="card needdspi" id="klangcard" open><summary><h2>Klang</h2></summary>
  <div class="row"><label>Nachtmodus</label><button class="sw" data-k="night"></button></div>
  <div class="row"><label>Loudness</label><button class="sw" data-k="loudness"></button></div>
  <div class="rng"><div class="hd"><span>Loudness-Stärke</span><span class="v" id="v-loudint"></span></div>
    <input type="range" data-k="loudint" min="0" max="200" step="10" data-u="%"></div>
  <div class="row"><label>Leveller</label><button class="sw" data-k="leveller"></button></div>
  <div class="row"><label>Crossfeed</label><button class="sw" data-k="crossfeed"></button></div>
  <div class="row"><label>EQ-Bypass</label><button class="sw" data-k="bypass"></button></div>
  <div class="rng"><div class="hd"><span>Preamp</span><span class="v" id="v-preamp"></span></div>
    <input type="range" data-k="preamp" min="-30" max="12" step="0.5" data-u="dB"></div>
  <div class="row"><label>Eingang</label><select data-k="input"><option value="0">USB</option><option value="1">S/PDIF</option><option value="2">I2S</option></select></div>
  <div class="row"><label>Sleep-Timer <span class="src" id="sleeprem"></span></label>
    <select id="sleep"><option value="0">aus</option><option value="15">15 min</option><option value="30">30 min</option><option value="45">45 min</option><option value="60">60 min</option><option value="90">90 min</option><option value="120">120 min</option></select></div>
</details>


<details class="card needdspi" id="testcard"><summary><h2>Testton</h2></summary>
  <div class="row"><label>Testton</label><button class="sw red" id="tone"></button></div>
  <div class="msg" id="toneerr" style="color:var(--red);margin-top:0"></div>
  <div class="row"><label>Signal</label><select data-k="tonesig"><option value="0">Sinus</option><option value="1">Rosa Rauschen</option><option value="2">Rauschen wandernd</option><option value="3">Kanal-ID</option><option value="4">Sweep 20 Hz – 20 kHz</option></select></div>
  <div class="row"><label>Frequenz (Sinus)</label><select data-k="tonefreq"><option value="0">50 Hz</option><option value="1">100 Hz</option><option value="2">250 Hz</option><option value="3">500 Hz</option><option value="4">1 kHz</option><option value="5">2 kHz</option><option value="6">5 kHz</option><option value="7">10 kHz</option></select></div>
  <div class="rng"><div class="hd"><span>Pegel</span><span class="v" id="v-tonelevel"></span></div>
    <input type="range" data-k="tonelevel" min="-60" max="0" step="2" data-u="dBFS"></div>
  <div class="row"><label>Kanal</label><select data-k="tonechan" id="tonechan"></select></div>
  <div class="hint">Der Testton stoppt automatisch, wenn diese Seite geschlossen wird. Lautstärke und Ausgangspegel wirken weiterhin.</div>
</details>
</div>

<details class="card needdspi" id="outcard"><summary><h2>Ausgänge</h2></summary>
  <div id="outs"></div>
</details>

<details class="card needdspi" id="eqcard"><summary><h2>Equalizer</h2></summary>
  <div class="eqtop"><select id="eqch"></select><label><input type="checkbox" id="eqlink" checked> <span id="eqlinkt">L/R gekoppelt</span></label><button id="eqreload" title="neu laden">&#x21bb;</button></div>
  <canvas id="eqc"></canvas>
  <div class="hint" style="margin-top:0">Punkte ziehen: waagerecht = Frequenz, senkrecht = Verstärkung. Änderungen wirken sofort; dauerhaft über <b>Preset speichern</b>.</div>
  <div id="eqbands"></div>
  <div class="eqsub" id="xowrap"><h2>Frequenzweiche</h2><div id="eqxo"></div></div>
</details>





<div class="col" id="c3">
<details class="card" id="dispcard"><summary><h2>Display</h2></summary>
  <div class="rng"><div class="hd"><span>Helligkeit</span><span class="v" id="v-bright"></span></div>
    <input type="range" data-k="bright" min="10" max="100" step="10" data-u="%" data-set="change"></div>
  <div class="row"><label>Standby nach</label><select data-k="standby"><option value="0">aus</option><option value="1">1 min</option><option value="2">2 min</option><option value="3">5 min</option><option value="4">10 min</option><option value="5">30 min</option></select></div>
  <div class="rng"><div class="hd"><span>Standby-Helligkeit</span><span class="v" id="v-standbybright"></span></div>
    <input type="range" data-k="standbybright" min="0" max="50" step="5" data-u="%" data-set="change"></div>
  <div class="rng"><div class="hd"><span>Nacht-Limit</span><span class="v" id="v-nightlimit"></span></div>
    <input type="range" data-k="nightlimit" min="-50" max="0" step="1" data-u="dB" data-set="change"></div>
</details>

<details class="card" id="netcard"><summary><h2>Netzwerk</h2></summary>
  <div class="kv" id="netinfo"></div>
  <div class="field"><span>WLAN</span>
    <div style="display:flex;gap:8px"><input type="text" id="ssid" placeholder="Netzwerkname" autocomplete="off" class="grow"><button id="scanbtn">Suchen</button></div></div>
  <div class="nets" id="nets"></div>
  <div class="field"><span>Passwort</span><input type="password" id="wpass" placeholder="leer lassen = bisheriges behalten" autocomplete="new-password"></div>
  <div class="btns"><button class="pri grow" id="wifisave">Speichern &amp; neu starten</button></div>
  <div class="msg" id="wifimsg"></div>
  <h2 style="margin-top:18px">MQTT</h2>
  <div class="field"><span>Broker (IP-Adresse, leer = aus)</span><input type="text" id="mhost" placeholder="z. B. 192.168.1.10"></div>
  <div class="grid2">
    <div class="field"><span>Port</span><input type="number" id="mport" value="1883"></div>
    <div class="field"><span>Topic-Basis</span><input type="text" id="mbase" value="dspi"></div>
  </div>
  <div class="grid2">
    <div class="field"><span>Benutzer</span><input type="text" id="muser" autocomplete="off"></div>
    <div class="field"><span>Passwort</span><input type="password" id="mpass" autocomplete="new-password"></div>
  </div>
  <div class="row" style="margin-top:10px"><label>Befehls-Topics beim Verbinden melden<br><span class="src">legt in ioBroker die Objekte unter <i>set</i> an</span></label><button class="sw" id="mann"></button></div>
  <div class="btns"><button class="pri grow" id="mqttsave">MQTT speichern</button></div>
  <div class="msg" id="mqttmsg"></div>
</details>

<details class="card" id="statcard"><summary><h2>Status</h2></summary>
  <div class="kv" id="status"></div>
</details>
</div>

<div class="foot" id="foot"></div>
</main>
<script>
const $=id=>document.getElementById(id),qa=s=>[...document.querySelectorAll(s)];
let S=null,C=null,drag=0,touched=0,sleepChoice=0;
const timers={};
function cmd(q){return fetch('/api/cmd?'+q).then(r=>r.ok?r.json():null).then(j=>{if(j)render(j)}).catch(()=>{})}
// pro Schluessel gedrosselt senden, letzter Wert gewinnt
function send(k,v){touched=Date.now();const t=timers[k]||(timers[k]={last:0,val:null,h:0});t.val=v;
  const go=()=>{t.last=Date.now();cmd(k+'='+encodeURIComponent(t.val));t.val=null};
  if(Date.now()-t.last>150)go();else{clearTimeout(t.h);t.h=setTimeout(()=>{if(t.val!==null)go()},160)}}
function pct(v,mn){return Math.max(0,Math.min(1,(v-mn)/(0-mn)))*100}
function fmt(v,u){v=+v;return (u==='dB'&&v>0?'+':'')+(Number.isInteger(v)?v:v.toFixed(1))+' '+u}
function setSw(el,on){el.classList.toggle('on',!!on)}
function setRange(k,v){const el=document.querySelector('input[data-k="'+k+'"]');if(!el||document.activeElement===el)return;el.value=v;const o=$('v-'+k);if(o)o.textContent=fmt(v,el.dataset.u)}
function setSel(k,v){const el=document.querySelector('select[data-k="'+k+'"]');if(el&&document.activeElement!==el)el.value=String(v)}

function render(s){
  S=s;$('dot').classList.toggle('on',s.online);$('app').classList.toggle('off',!s.online);
  $('apcard').style.display=s.ap?'block':'none';
  $('pname').textContent='P'+s.preset+'  '+(s.presetName||'');$('src').textContent=s.source;
  const b=[];if(s.ap)b.push('WLAN-Setup');if(s.night)b.push('Nacht');if(s.tone)b.push('Testton');if(s.radio&&s.radio.on)b.push('Radio');if(s.sleepFading)b.push('blendet aus');else if(s.sleep)b.push('Sleep '+s.sleep+' min');
  $('badges').textContent=b.join('  ·  ');
  const mn=Math.max(s.min,-60),sl=$('slider');sl.min=mn;
  if(Date.now()-drag>1200){sl.value=s.vol;showVol(s.vol)}
  $('vol').classList.toggle('muted',s.mute);if(s.mute)$('vol').innerHTML='MUTE';
  $('mute').classList.toggle('on',s.mute);
  const lim=$('limit');if(s.night){lim.style.display='block';lim.style.left='calc('+pct(s.nightLimit,mn)+'% - 1px)'}else lim.style.display='none';
  $('main').classList.toggle('clip',s.clip);
  ['night','loudness','leveller'].forEach(k=>setSw(document.querySelector('.sw[data-k="'+k+'"]'),s[k]));
  setSw($('tone'),s.tone);$('toneerr').textContent=s.toneErr||'';
  const pr=$('presets');const key=s.presets.map(p=>p.n+p.name).join('|')+s.preset;
  if(pr.dataset.k!==key){pr.dataset.k=key;pr.innerHTML='';s.presets.forEach(p=>{const e=document.createElement('button');e.textContent=p.n+(p.name?'  '+p.name:'');if(p.n===s.preset)e.className='on';e.onclick=()=>cmd('preset='+p.n);pr.appendChild(e)})}
  $('sleeprem').textContent=s.sleep?'(noch '+s.sleep+' min)':'';
  if(document.activeElement!==$('sleep')){const sel=$('sleep');if(!s.sleep)sleepChoice=0;
    else if(!sleepChoice){const o=[...sel.options].map(x=>+x.value).find(v=>v>=s.sleep);sleepChoice=o||120}
    sel.value=String(sleepChoice)}
  if(s.radio)renderRadio(s.radio);
  meters(s.meters);$('foot').textContent=(s.fw||'DSPi nicht verbunden')+'  ·  CPU '+s.cpu+' %';
}
function showVol(v){if(S&&S.mute)return;$('vol').innerHTML=(+v).toFixed(1)+'<small>dB</small>';$('shade').style.width=(100-pct(v,+$('slider').min))+'%'}
function meters(m){const el=$('meters');if(el.children.length!==m.length){el.innerHTML='';m.forEach((x,i)=>{const d=document.createElement('div');d.className='m'+(i===2?' gap':'');d.title=x.l;d.innerHTML='<i></i><b></b>';el.appendChild(d)})}
  m.forEach((x,i)=>{const d=el.children[i],f=v=>Math.max(0,Math.min(1,(v+48)/48))*100;d.firstChild.style.height=f(x.db)+'%';const h=d.lastChild;h.style.bottom=f(x.h)+'%';h.style.display=x.h>-47?'block':'none'})}

function renderConfig(c){
  C=c;
  if(c.loudint!==undefined){setRange('loudint',c.loudint);setRange('preamp',c.preamp);setSel('input',c.input);
    setSw(document.querySelector('.sw[data-k="crossfeed"]'),c.crossfeed);setSw(document.querySelector('.sw[data-k="bypass"]'),c.bypass)}
  // Radio
  if(c.radio){setSw($('rauto'),c.radio.auto);setRange('radiogain',c.radio.gain);const ch=$('stations'),k=c.radio.stations.join('|');
    if(ch.dataset.k!==k){ch.dataset.k=k;ch.innerHTML='';c.radio.stations.forEach((n,i)=>{const e=document.createElement('button');e.textContent=n;e.dataset.st=i+1;e.onclick=()=>cmd('station='+(i+1));ch.appendChild(e)});
      if(!c.radio.stations.length)ch.innerHTML='<div class="hint" style="margin:0">Noch keine Sender – unten unter „Senderliste“ eintragen.</div>'}
    if(S&&S.radio)renderRadio(S.radio)}
  // Ausgaenge
  const outs=$('outs'),ok=(c.outputs||[]).map(o=>o.n).join(',');
  if(outs.dataset.k!==ok){outs.dataset.k=ok;outs.innerHTML=(c.outputs||[]).map(o=>
    '<div class="out"><div class="hd"><b>Ausgang '+o.n+'</b><span>stumm <button class="sw red" data-out="'+o.n+'"></button></span></div>'+
    '<div class="grid2"><div class="rng"><div class="hd"><span>Pegel</span><span class="v" id="v-og'+o.n+'"></span></div><input type="range" min="-40" max="12" step="0.5" data-og="'+o.n+'"></div>'+
    '<div class="rng"><div class="hd"><span>Delay</span><span class="v" id="v-od'+o.n+'"></span></div><input type="range" min="0" max="20" step="0.1" data-od="'+o.n+'"></div></div></div>').join('')||'<div class="hint">Keine aktiven Ausgänge.</div>';
    qa('[data-out]').forEach(b=>b.onclick=()=>{b.classList.toggle('on');send('outmute',b.dataset.out+':'+(b.classList.contains('on')?1:0))});
    qa('[data-og]').forEach(r=>r.oninput=()=>{$('v-og'+r.dataset.og).textContent=fmt(r.value,'dB');send('outgain',r.dataset.og+':'+r.value)});
    qa('[data-od]').forEach(r=>r.oninput=()=>{$('v-od'+r.dataset.od).textContent=fmt(r.value,'ms');send('outdelay',r.dataset.od+':'+r.value)})}
  (c.outputs||[]).forEach(o=>{setSw(document.querySelector('[data-out="'+o.n+'"]'),o.mute);
    const g=document.querySelector('[data-og="'+o.n+'"]'),d=document.querySelector('[data-od="'+o.n+'"]');
    if(document.activeElement!==g){g.value=o.gain;$('v-og'+o.n).textContent=fmt(o.gain,'dB')}
    if(document.activeElement!==d){d.value=o.delay;$('v-od'+o.n).textContent=fmt(o.delay,'ms')}});
  // Testton
  const tc=$('tonechan');if(tc.dataset.k!==c.tone.chans.join()){tc.dataset.k=c.tone.chans.join();tc.innerHTML=c.tone.chans.map((n,i)=>'<option value="'+i+'">'+n+'</option>').join('')}
  setSw($('tone'),c.tone.on);setSel('tonesig',c.tone.sig);setSel('tonefreq',c.tone.freq);setRange('tonelevel',c.tone.level);setSel('tonechan',c.tone.chan);
  // Preset-Slots
  const ss=$('saveslot');if(document.activeElement!==ss){const cur=ss.value;ss.innerHTML=c.slots.map(x=>'<option value="'+x.n+'">P'+x.n+' '+(x.used?(x.name||'belegt'):'frei')+'</option>').join('');ss.value=cur||String(S?S.preset:1)}
  if(c.eqch)eqChannels(c);
  // Display
  setRange('bright',c.display.bright);setSel('standby',c.display.standby);setRange('standbybright',c.display.standbyBright);setRange('nightlimit',c.display.nightLimit);
  // Netzwerk
  const n=c.net;
  $('netinfo').innerHTML=kv([['Status',n.ap?'Setup-Hotspot „'+n.apSsid+'“':n.wifiState],['Netz',n.ssid||'–'],['IP',n.ip?n.ip+'  ('+n.host+'.local)':'–'],['Signal',n.rssi?n.rssi+' dBm':'–'],['MQTT',n.mqttHost?(n.mqttConnected?'verbunden':'getrennt'):'aus']]);
  if(!$('ssid').value&&document.activeElement!==$('ssid'))$('ssid').value=n.ssid;
  $('wpass').placeholder=n.ssid?'leer lassen = bisheriges behalten':'WLAN-Passwort';
  if(!$('mhost').dataset.init){$('mhost').dataset.init=1;$('mhost').value=n.mqttHost;$('mport').value=n.mqttPort;$('muser').value=n.mqttUser;$('mbase').value=n.mqttBase;$('mpass').placeholder=n.mqttHasPass?'gespeichert, leer = behalten':'';setSw($('mann'),n.mqttAnnounce)}
  if(n.ap)$('netcard').open=true;
  // Status
  const st=c.status;
  $('status').innerHTML=kv([['Firmware',st.fw||'–'],['Temperatur',st.temp?st.temp.toFixed(1)+' °C':'–'],['CPU-Last',st.cpu0+' % / '+st.cpu1+' %'],['Samplerate',st.rate?st.rate+' Hz':'–'],['Puffer',st.buf>=0?st.buf+' %':'–'],['Takt / Spannung',st.clk+' MHz / '+st.coreV.toFixed(2)+' V'],['Laufzeit',Math.floor(st.uptime/3600)+' h '+String(Math.floor(st.uptime/60)%60).padStart(2,'0')+' min']]);
}
function kv(rows){return rows.map(r=>'<span>'+r[0]+'</span><span>'+esc(String(r[1]))+'</span>').join('')}
function esc(s){return s.replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}

// ---- Radio ----
function renderRadio(r){setSw($('radioon'),r.on);
  $('rname').textContent=r.name||'–';$('rtitle').textContent=r.on?(r.title||''):'';
  const rs=$('rstate');rs.classList.toggle('err',!!r.err);
  rs.textContent=!r.on?'aus':r.err?r.err:(r.state+(r.codec?'  ·  '+r.codec:'')+(r.state==='spielt'?'  ·  Puffer '+r.buf+' %':''));
  $('rplay').textContent=r.on?'Stopp':'Abspielen';
  const mp=$('mplay');mp.innerHTML=r.on?'&#9632;':'&#9654;';mp.classList.toggle('on',r.on);mp.title=r.on?'Radio stoppen':'Radio abspielen';$('rplay').classList.toggle('on',r.on);
  qa('#stations button').forEach(b=>b.classList.toggle('on',r.on&&+b.dataset.st===r.st))}
$('radioon').onclick=()=>{const on=!$('radioon').classList.contains('on');setSw($('radioon'),on);cmd('radio='+(on?1:0))};
$('rplay').onclick=()=>cmd('radio=toggle');
$('mplay').onclick=()=>cmd('radio=toggle');
$('rprev').onclick=()=>cmd('radiostep=-1');
$('rnext').onclick=()=>cmd('radiostep=1');
$('rauto').onclick=()=>{$('rauto').classList.toggle('on');cmd('radioauto='+($('rauto').classList.contains('on')?1:0))};
function loadRadioList(){fetch('/api/radiolist').then(r=>r.text()).then(t=>{if(document.activeElement!==$('rlist'))$('rlist').value=t}).catch(()=>{})}
$('rlistsave').onclick=()=>{const b=new URLSearchParams({list:$('rlist').value});
  fetch('/api/radiolist',{method:'POST',body:b}).then(r=>r.text().then(t=>({ok:r.ok,t}))).then(x=>{$('rlistmsg').style.color=x.ok?'':'var(--red)';$('rlistmsg').textContent=x.t;if(x.ok){loadConfig();loadRadioList()}}).catch(()=>{$('rlistmsg').textContent='Fehler beim Speichern.'})};

// ---- Bedienelemente ----
$('slider').addEventListener('input',e=>{drag=Date.now();showVol(e.target.value);send('vol',e.target.value)});
$('up').onclick=()=>S&&cmd('vol='+Math.min(S.max,S.vol+1));
$('down').onclick=()=>S&&cmd('vol='+Math.max(S.min,S.vol-1));
$('mute').onclick=()=>cmd('mute=toggle');
qa('.sw[data-k]').forEach(b=>b.onclick=()=>{b.classList.toggle('on');send(b.dataset.k,b.classList.contains('on')?1:0)});
qa('input[type=range][data-k]').forEach(r=>{const upd=()=>{const o=$('v-'+r.dataset.k);if(o)o.textContent=fmt(r.value,r.dataset.u)};
  if(r.dataset.set==='change'){r.oninput=upd;r.onchange=()=>send(r.dataset.k,r.value)}else r.oninput=()=>{upd();send(r.dataset.k,r.value)}});
qa('select[data-k]').forEach(s=>s.onchange=()=>send(s.dataset.k,s.value));
$('tone').onclick=()=>{const on=!$('tone').classList.contains('on');setSw($('tone'),on);cmd('tone='+(on?1:0))};
$('sleep').onchange=e=>{sleepChoice=+e.target.value;cmd('sleep='+e.target.value)};
$('savebtn').onclick=()=>{const n=$('saveslot').value;if(confirm('Aktuelle Einstellungen in Preset '+n+' speichern?'))cmd('savepreset='+n).then(loadConfig)};

// ---- Equalizer ----
const PEQ_T=[[0,'Aus'],[1,'Glocke'],[2,'Low-Shelf'],[3,'High-Shelf'],[4,'Tiefpass'],[5,'Hochpass'],[6,'Notch'],[7,'Allpass'],[9,'Low-Shelf 1. Ord.'],[10,'High-Shelf 1. Ord.'],[8,'Allpass 1. Ord.']];
const XO_T=[[0,'Aus']];
[[32,'LR',[2,4,6,8]],[40,'Butterworth ',[1,2,3,4,5,6,7,8]],[56,'Bessel ',[2,4,6,8]]].forEach(([base,nm,ords])=>ords.forEach((o,i)=>{
  const k=nm==='LR'?'LR'+o:nm+o;XO_T.push([base+2*i,k+' Tiefpass'],[base+2*i+1,k+' Hochpass'])}));
const HAS_G=t=>[1,2,3,9,10].includes(t),HAS_Q=t=>t>=1&&t<=7;
const COLS=['#00bfff','#ff9f0a','#30d158','#ff375f','#bf5af2','#ffd60a','#64d2ff','#ff6961','#5ac8fa','#a2845e','#e6e6e6','#e6e6e6','#e6e6e6','#e6e6e6'];
let EQ=null,eqSel=-1,eqFs=48000,eqDrag=null;
function bandDb(bd,f){
  const t=bd.t;if(!t||bd.byp)return 0;
  if(t>=32){const lp=!(t&1);let x=lp?f/bd.f:bd.f/f;
    if(t<40){const k=((t-32)>>1)*2+2;return 20*Math.log10(1/(1+Math.pow(x,k)))}
    const n=t<56?((t-40)>>1)+1:((t-56)>>1)*2+2;return -10*Math.log10(1+Math.pow(x,2*n))}
  const fs=eqFs,w0=2*Math.PI*Math.min(bd.f,fs*0.49)/fs,cw=Math.cos(w0),sw=Math.sin(w0),al=sw/(2*Math.max(bd.q,0.05)),A=Math.pow(10,bd.g/40);
  if(t===9||t===10){const Al=A*A,x=f/bd.f;return 10*Math.log10(t===9?(x*x+Al)/(x*x+1):(Al*x*x+1)/(x*x+1))}
  if(t===7||t===8)return 0;
  let b0,b1,b2,a0,a1,a2;
  if(t===1){b0=1+al*A;b1=-2*cw;b2=1-al*A;a0=1+al/A;a1=-2*cw;a2=1-al/A}
  else if(t===2){const sq=2*Math.sqrt(A)*al;b0=A*((A+1)-(A-1)*cw+sq);b1=2*A*((A-1)-(A+1)*cw);b2=A*((A+1)-(A-1)*cw-sq);a0=(A+1)+(A-1)*cw+sq;a1=-2*((A-1)+(A+1)*cw);a2=(A+1)+(A-1)*cw-sq}
  else if(t===3){const sq=2*Math.sqrt(A)*al;b0=A*((A+1)+(A-1)*cw+sq);b1=-2*A*((A-1)+(A+1)*cw);b2=A*((A+1)+(A-1)*cw-sq);a0=(A+1)-(A-1)*cw+sq;a1=2*((A-1)-(A+1)*cw);a2=(A+1)-(A-1)*cw-sq}
  else if(t===4){b0=(1-cw)/2;b1=1-cw;b2=(1-cw)/2;a0=1+al;a1=-2*cw;a2=1-al}
  else if(t===5){b0=(1+cw)/2;b1=-(1+cw);b2=(1+cw)/2;a0=1+al;a1=-2*cw;a2=1-al}
  else if(t===6){b0=1;b1=-2*cw;b2=1;a0=1+al;a1=-2*cw;a2=1-al}
  else return 0;
  const w=2*Math.PI*f/fs,c=Math.cos(w),s=Math.sin(w),c2=Math.cos(2*w),s2=Math.sin(2*w);
  const nr=b0+b1*c+b2*c2,ni=-(b1*s+b2*s2),dr=a0+a1*c+a2*c2,di=-(a1*s+a2*s2);
  return 10*Math.log10(Math.max(1e-12,(nr*nr+ni*ni)/(dr*dr+di*di)))}
function allBands(){return EQ?EQ.bands.concat(EQ.xo):[]}
const FMIN=20,FMAX=20000;
function eqGeom(){const c=$('eqc'),r=c.getBoundingClientRect(),d=devicePixelRatio||1;if(c.width!==Math.round(r.width*d)){c.width=Math.round(r.width*d);c.height=Math.round(r.height*d)}
  let mx=12;allBands().forEach(b=>{if(b.t&&!b.byp&&HAS_G(b.t))mx=Math.max(mx,Math.abs(b.g)+3)});mx=Math.min(30,Math.ceil(mx/6)*6);
  return{c,d,W:c.width,H:c.height,R:mx,x:f=>Math.log(f/FMIN)/Math.log(FMAX/FMIN)*c.width,f:x=>FMIN*Math.pow(FMAX/FMIN,x/c.width),y:db=>c.height/2-db/mx*(c.height/2-8*d),db:y=>(c.height/2-y)/(c.height/2-8*d)*mx}}
function drawEq(){
  const g=eqGeom(),k=g.c.getContext('2d'),d=g.d;k.clearRect(0,0,g.W,g.H);
  k.font=(10*d)+'px system-ui';k.fillStyle='#4a5158';k.strokeStyle='#1c2126';k.lineWidth=1;
  [20,50,100,200,500,1000,2000,5000,10000,20000].forEach(f=>{const x=g.x(f);k.beginPath();k.moveTo(x,0);k.lineTo(x,g.H);k.stroke();if(f>20&&f<20000)k.fillText(f>=1000?f/1000+'k':f,x+3*d,g.H-4*d)});
  for(let db=-g.R;db<=g.R;db+=6){const y=g.y(db);k.strokeStyle=db?'#1c2126':'#3a4148';k.beginPath();k.moveTo(0,y);k.lineTo(g.W,y);k.stroke();if(db)k.fillText((db>0?'+':'')+db,3*d,y<14*d?y+11*d:y-3*d)}
  const bands=allBands(),N=Math.max(160,Math.round(g.W/2)),tot=new Float32Array(N+1);
  bands.forEach((b,i)=>{if(!b.t||b.byp)return;k.strokeStyle=COLS[i]+'55';k.lineWidth=1*d;k.beginPath();
    for(let n=0;n<=N;n++){const x=n/N*g.W,v=bandDb(b,g.f(x));tot[n]+=v;n?k.lineTo(x,g.y(v)):k.moveTo(x,g.y(v))}k.stroke()});
  k.strokeStyle='#fff';k.lineWidth=2*d;k.beginPath();for(let n=0;n<=N;n++){const x=n/N*g.W,y=g.y(Math.max(-g.R-6,Math.min(g.R+6,tot[n])));n?k.lineTo(x,y):k.moveTo(x,y)}k.stroke();
  bands.forEach((b,i)=>{if(!b.t)return;const x=g.x(b.f),y=g.y(HAS_G(b.t)?b.g:0),r=(i===eqSel?8:6)*d;
    k.globalAlpha=b.byp?.35:1;k.fillStyle=COLS[i];k.beginPath();k.arc(x,y,r,0,7);k.fill();
    if(i===eqSel){k.strokeStyle='#fff';k.lineWidth=2*d;k.stroke()}
    k.fillStyle='#000';k.font='bold '+(9*d)+'px system-ui';k.textAlign='center';k.textBaseline='middle';k.fillText(i<10?i+1:'W',x,y+.5*d);k.textAlign='left';k.textBaseline='alphabetic';k.globalAlpha=1})}
function eqPartner(ch){if(!$('eqlink').checked||!C)return null;if(ch===0)return 1;if(ch===1)return 0;
  const me=C.eqch.find(e=>e.ch===ch);if(!me||!me.out)return null;const pn=me.out%2?me.out+1:me.out-1;const p=C.eqch.find(e=>e.out===pn);return p?p.ch:null}
const eqT={};
function eqSend(i){const b=allBands()[i];const t=eqT[i]||(eqT[i]={last:0,h:0});touched=Date.now();
  const go=()=>{t.last=Date.now();const p=new URLSearchParams({ch:EQ.ch,b:b.b,t:b.t,f:b.f.toFixed(1),q:b.q.toFixed(3),g:b.g.toFixed(2),byp:b.byp?1:0});
    const pc=eqPartner(EQ.ch);if(pc!==null)p.append('ch2',pc);fetch('/api/eqset?'+p).catch(()=>{})};
  clearTimeout(t.h);if(Date.now()-t.last>120)go();else t.h=setTimeout(go,130)}
function bandRow(b,i,types){
  const el=document.createElement('div');el.className='band';el.style.setProperty('--c',COLS[i]);
  el.innerHTML='<div class="bh"><span class="bn">'+(i<10?i+1:'W'+(i-9))+'</span><select class="bt">'+types.map(([v,n])=>'<option value="'+v+'">'+n+'</option>').join('')+
   '</select><button class="sw sm" title="aktiv"></button></div><div class="bp"><label>Frequenz Hz<input type="number" class="bf" min="10" max="22000" step="1"></label>'+
   '<label>Güte Q<input type="number" class="bq" min="0.1" max="30" step="0.05"></label><label>Gain dB<input type="number" class="bg" min="-24" max="24" step="0.5"></label></div>';
  const sel=el.querySelector('.bt'),sw=el.querySelector('.sw'),fi=el.querySelector('.bf'),qi=el.querySelector('.bq'),gi=el.querySelector('.bg');
  const upd=()=>{const bd=allBands()[i];sel.value=bd.t;setSw(sw,!bd.byp);sw.style.visibility=bd.t?'visible':'hidden';
    if(document.activeElement!==fi)fi.value=Math.round(bd.f);if(document.activeElement!==qi)qi.value=+bd.q.toFixed(2);if(document.activeElement!==gi)gi.value=+bd.g.toFixed(1);
    qi.disabled=!HAS_Q(bd.t);gi.disabled=!HAS_G(bd.t);el.classList.toggle('flat',!bd.t);el.classList.toggle('act',!!bd.t&&!bd.byp);el.classList.toggle('sel',i===eqSel)};
  el.upd=upd;
  const ch=()=>{const bd=allBands()[i];bd.t=+sel.value;bd.f=Math.max(10,Math.min(22000,+fi.value||bd.f));bd.q=Math.max(0.1,Math.min(30,+qi.value||bd.q));bd.g=Math.max(-24,Math.min(24,+gi.value||0));
    eqSel=i;refreshBands();drawEq();eqSend(i)};
  sel.onchange=ch;fi.onchange=ch;qi.onchange=ch;gi.onchange=ch;fi.oninput=qi.oninput=gi.oninput=()=>{if(fi.value&&qi.value&&gi.value!=='')ch()};
  sw.onclick=()=>{const bd=allBands()[i];bd.byp=!bd.byp;eqSel=i;refreshBands();drawEq();eqSend(i)};
  el.onclick=e=>{if(e.target===el||e.target.classList.contains('bn')){eqSel=i;refreshBands();drawEq()}};
  return el}
function refreshBands(){qa('#eqbands .band,#eqxo .band').forEach(e=>e.upd())}
function renderEq(e){EQ=e;eqSel=-1;
  const bl=$('eqbands');bl.innerHTML='';e.bands.forEach((b,i)=>bl.appendChild(bandRow(b,i,PEQ_T)));
  const xl=$('eqxo');xl.innerHTML='';e.xo.forEach((b,k)=>xl.appendChild(bandRow(b,10+k,XO_T)));$('xowrap').style.display=e.xo.length?'block':'none';
  refreshBands();drawEq()}
function loadEq(){const ch=$('eqch').value;if(ch==='')return;
  const pc=C?(()=>{const lk=$('eqlink').checked;$('eqlink').checked=true;const r=eqPartner(+ch);$('eqlink').checked=lk;return r})():null;
  const pe=C&&pc!==null?C.eqch.find(e=>e.ch===pc):null;$('eqlinkt').textContent=+ch<2?'L/R gekoppelt':(pe?'mit '+pe.name+' gekoppelt':'gekoppelt');
  $('eqlink').disabled=+ch>=2&&!pe;$('eqbands').innerHTML='<div class="hint">Lade Equalizer …</div>';
  fetch('/api/eq?ch='+ch).then(r=>r.json()).then(renderEq).catch(()=>{$('eqbands').innerHTML='<div class="hint">Konnte den Equalizer nicht laden.</div>'})}
function eqChannels(c){const s=$('eqch'),k=c.eqch.map(e=>e.ch+e.name).join();eqFs=c.fs||48000;
  if(s.dataset.k!==k){const cur=s.value;s.dataset.k=k;s.innerHTML=c.eqch.map(e=>'<option value="'+e.ch+'">'+e.name+'</option>').join('');
    if(cur&&c.eqch.some(e=>String(e.ch)===cur))s.value=cur;if($('eqcard').open)loadEq()}}
$('eqch').onchange=loadEq;$('eqreload').onclick=loadEq;
$('eqcard').addEventListener('toggle',()=>{if($('eqcard').open&&!EQ)loadEq();else if($('eqcard').open)drawEq()});
window.addEventListener('resize',()=>{if(EQ)drawEq()});
(function(){const c=$('eqc');
  const pos=ev=>{const r=c.getBoundingClientRect(),d=devicePixelRatio||1;return[(ev.clientX-r.left)*d,(ev.clientY-r.top)*d]};
  c.addEventListener('pointerdown',ev=>{if(!EQ)return;const g=eqGeom(),[x,y]=pos(ev);let best=-1,bd=24*g.d;
    allBands().forEach((b,i)=>{if(!b.t)return;const dx=g.x(b.f)-x,dy=g.y(HAS_G(b.t)?b.g:0)-y,dd=Math.hypot(dx,dy);if(dd<bd){bd=dd;best=i}});
    eqSel=best;refreshBands();drawEq();if(best>=0){eqDrag=best;c.setPointerCapture(ev.pointerId);ev.preventDefault()}});
  c.addEventListener('pointermove',ev=>{if(eqDrag===null)return;const g=eqGeom(),[x,y]=pos(ev),b=allBands()[eqDrag];
    b.f=Math.max(20,Math.min(20000,Math.round(g.f(Math.max(0,Math.min(g.W,x))))));
    if(HAS_G(b.t))b.g=Math.round(Math.max(-24,Math.min(24,g.db(y)))*2)/2;
    refreshBands();drawEq();eqSend(eqDrag)});
  const up=()=>{eqDrag=null};c.addEventListener('pointerup',up);c.addEventListener('pointercancel',up)})();

// ---- WLAN ----
$('scanbtn').onclick=()=>{$('nets').innerHTML='<div class="hint">Suche Netzwerke …</div>';scan()};
function scan(){fetch('/api/scan').then(r=>r.json()).then(j=>{if(j.scanning){setTimeout(scan,800);return}
  $('nets').innerHTML=j.nets.length?'':'<div class="hint">Keine Netze gefunden.</div>';
  j.nets.sort((a,b)=>b.rssi-a.rssi).forEach(n=>{const e=document.createElement('button');e.innerHTML='<span>'+esc(n.ssid)+(n.open?'':' 🔒')+'</span><small>'+n.rssi+' dBm · Kanal '+n.ch+'</small>';
    e.onclick=()=>{$('ssid').value=n.ssid;$('wpass').focus();$('nets').innerHTML=''};$('nets').appendChild(e)})}).catch(()=>{$('nets').innerHTML='<div class="hint">Suche fehlgeschlagen.</div>'})}
$('wifisave').onclick=()=>{const ss=$('ssid').value.trim(),pw=$('wpass').value;if(!ss){$('wifimsg').textContent='Bitte ein Netz eingeben oder auswählen.';return}
  const b=new URLSearchParams({ssid:ss,pass:pw});if(!pw&&C&&C.net.ssid===ss)b.append('keep','1');
  fetch('/api/wifi',{method:'POST',body:b}).then(r=>r.text()).then(()=>{$('wifimsg').textContent='Gespeichert. Das Bedienteil startet neu und verbindet sich mit „'+ss+'“. Danach ist es unter http://'+(C?C.net.host:'dspi-bedienteil')+'.local erreichbar.'}).catch(()=>{$('wifimsg').textContent='Fehler beim Speichern.'})};
$('mann').onclick=()=>$('mann').classList.toggle('on');
$('mqttsave').onclick=()=>{const b=new URLSearchParams({host:$('mhost').value.trim(),port:$('mport').value,user:$('muser').value.trim(),base:$('mbase').value.trim(),announce:$('mann').classList.contains('on')?1:0});
  if($('mpass').value)b.append('pass',$('mpass').value);else if(!$('muser').value.trim())b.append('clearpass','1');
  fetch('/api/mqtt',{method:'POST',body:b}).then(r=>r.text()).then(()=>{$('mqttmsg').textContent='Gespeichert. Verbindung wird aufgebaut …';setTimeout(loadConfig,2500)}).catch(()=>{$('mqttmsg').textContent='Fehler beim Speichern.'})};

// ---- Abfragen ----
function poll(){fetch('/api/state').then(r=>r.json()).then(render).catch(()=>{$('dot').classList.remove('on')}).finally(()=>setTimeout(poll,document.hidden?3000:300))}
function loadConfig(){return fetch('/api/config').then(r=>r.json()).then(renderConfig).catch(()=>{})}
function cfgLoop(){if(!document.hidden&&Date.now()-touched>2000)loadConfig();setTimeout(cfgLoop,5000)}
if(matchMedia('(min-width:1200px)').matches)['outcard','dispcard','statcard'].forEach(id=>$(id).open=true);
else if(matchMedia('(min-width:800px)').matches)['outcard','statcard'].forEach(id=>$(id).open=true);
poll();loadConfig();loadRadioList();setTimeout(cfgLoop,5000);
</script></body></html>
)HTML";
