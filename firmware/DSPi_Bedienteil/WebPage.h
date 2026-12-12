// WebPage.h - Web-Oberflaeche des Bedienteils (wird vom ESP32 unter "/" ausgeliefert)
// Optik wie Lowtec192/Statusdisplay; Reiter per #bedienung, #eq, #designer, #einstellungen
// API: /api/state (Zustand, schnell), /api/config (alle Einstellungen),
//      /api/cmd?key=wert (Befehle), /api/scan (WLAN-Scan), POST /api/wifi, POST /api/mqtt,
//      GET/POST /api/radiolist (Senderliste als Text, eine Zeile "Name | URL")
//      Designer: GET /api/layout?slot=, POST /api/layout/preview|save|delete,
//      GET /api/imgs, GET/POST /api/img, POST /api/imgdel
#pragma once

static const char WEB_PAGE[] = R"HTML(<!doctype html>
<html lang="de"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#14161a">
<title>DSPi-Display</title>
<style>
/* Stil wie Lowtec192/Statusdisplay: dunkel, orange Akzentfarbe, Karten im Raster, Navigation als Symbole im Kopf */
:root{--bg:#14161a;--card:#1d2026;--panel:#1d2026;--line:#2c3038;--txt:#e6e6e6;--dim:#8a8f99;--acc:#ff7a1a;--in:#0f1114;--btn:#2a2e36;--ok:#4caf50;--grn:#4caf50;--yel:#ffb300;--red:#e53935}
*{box-sizing:border-box}
body{margin:0;font:15px/1.4 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--txt)}
#top{position:sticky;top:0;z-index:5;background:var(--bg);border-bottom:1px solid var(--line)}
header{padding:12px 16px 10px;display:flex;gap:14px;align-items:center;max-width:1100px;margin:auto}
h1{font-size:18px;margin:0;color:var(--acc);flex:none}
#hdr{color:var(--dim);font-size:13px;flex:1;min-width:0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;font-variant-numeric:tabular-nums}
.nav{display:flex;gap:4px;margin-left:auto;flex:none}
.nav a{color:var(--dim);text-decoration:none;display:flex;align-items:center;padding:6px;border-radius:8px;border:1px solid transparent}
.nav svg{width:20px;height:20px;display:block}
.nav a:hover{color:var(--acc);background:var(--card)}.nav a.on{color:var(--txt);background:var(--card);border-color:var(--line)}
main{max-width:1100px;margin:auto;padding:14px}
.tab{display:none;grid-template-columns:repeat(2,minmax(0,1fr));gap:14px;align-items:start}
.tab.on{display:grid}
.stack{display:flex;flex-direction:column;gap:14px;min-width:0}
.full{grid-column:1/-1}
@media(max-width:760px){.tab{grid-template-columns:minmax(0,1fr)}}
#apcard{margin-bottom:14px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px;min-width:0;transition:box-shadow .15s}
.card.clip{box-shadow:0 0 0 2px var(--red)}
.card.warn{border-color:var(--yel);background:#2a2410}
h2{font-size:14px;text-transform:uppercase;letter-spacing:.05em;color:var(--dim);margin:0;font-weight:600}
details>summary{list-style:none;pointer-events:none;margin-bottom:10px}
details>summary::-webkit-details-marker{display:none}
details details>summary{pointer-events:auto;cursor:pointer;margin:0}
details details>summary::after{content:" \203A";color:var(--dim)}
details details[open]>summary{margin-bottom:6px}
.top{display:flex;justify-content:space-between;align-items:center;gap:8px}
.preset{color:var(--acc);font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.src{color:var(--dim);font-size:13px}
.dot{width:9px;height:9px;border-radius:50%;background:var(--red);display:inline-block;margin-left:6px}
.dot.on{background:var(--ok)}
.badges{min-height:18px;color:var(--acc);font-size:13px;text-align:right}
.volrow{display:flex;align-items:center;gap:14px;margin:10px 0 4px}
.vol{font:600 52px/1 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-variant-numeric:tabular-nums;letter-spacing:-1px}
.vol small{font-size:18px;color:var(--dim);margin-left:4px;font-weight:400}
.vol.muted{color:var(--red)}
.meters{margin-left:auto;display:flex;gap:3px;align-items:flex-end;height:64px}
.m{width:9px;height:100%;background:#07080a;border-radius:2px;position:relative;overflow:hidden}
.m i{position:absolute;left:0;right:0;bottom:0;background:linear-gradient(to top,#4caf50 0 75%,#ffb300 75% 94%,#e53935 94%) bottom/100% 64px no-repeat}
.m b{position:absolute;left:0;right:0;height:2px;background:#fff}
.m.gap{margin-left:5px}
.slider{position:relative;margin:14px 0 6px}
input[type=range]{-webkit-appearance:none;appearance:none;width:100%;height:6px;border-radius:3px;outline:none;background:#3a3f48;margin:10px 0;accent-color:var(--acc)}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:18px;height:18px;border-radius:50%;background:var(--acc);border:3px solid var(--card)}
input[type=range]::-moz-range-thumb{width:14px;height:14px;border-radius:50%;background:var(--acc);border:3px solid var(--card)}
#slider{height:14px;border-radius:7px;margin:0;background:linear-gradient(90deg,#1e5ac8 0%,#00beff 55%,#32d7aa 80%,#ebc83c 93%,#fa7832 100%)}
#slider::-webkit-slider-thumb{width:26px;height:26px;background:#fff;border-color:var(--card)}
.shade{position:absolute;top:0;right:0;height:14px;background:rgba(10,11,13,.75);border-radius:0 7px 7px 0;pointer-events:none}
.limit{position:absolute;top:-4px;width:2px;height:22px;background:#fff;display:none;pointer-events:none}
.btns{display:flex;gap:8px;margin-top:12px}
button{background:var(--btn);color:var(--txt);border:1px solid var(--line);border-radius:6px;padding:7px 12px;font:inherit;cursor:pointer}
button:hover{border-color:var(--acc)}
button:active{transform:scale(.97)}
select,input[type=text],input[type=password],input[type=number]{font:inherit;color:var(--txt);background:var(--in);border:1px solid var(--line);border-radius:6px;padding:7px 8px}
button.on,button.pri,button.play.on{background:var(--acc);border-color:var(--acc);color:#111;font-weight:600}
button.mute.on{background:var(--red);border-color:var(--red);color:#fff}
button.play{min-width:52px}
.btns>button{padding:9px 14px}
.grow{flex:1}
.chips{display:flex;flex-wrap:wrap;gap:6px;margin-top:10px}
.chips button{padding:6px 11px}
.row{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:8px 0;border-top:1px solid var(--line)}
.row.first,summary+.row{border-top:0}
.row label{flex:1}
.rng{display:block;padding:6px 0 2px;border-top:1px solid var(--line)}
.rng .hd{display:flex;justify-content:space-between}
.rng .v{color:var(--acc);font-variant-numeric:tabular-nums}
.sw{width:34px;height:19px;border-radius:10px;background:#3a3f48;position:relative;border:0;padding:0;flex:none;transition:.15s}
.sw:hover{border:0}
.sw::after{content:"";position:absolute;top:2px;left:2px;width:15px;height:15px;border-radius:50%;background:#cfd3da;transition:.15s}
.sw.on{background:var(--acc)}.sw.on::after{left:17px;background:#111}
.sw.red.on{background:var(--red)}.sw.red.on::after{background:#fff}
.out{border-top:1px solid var(--line);padding:8px 0}
.out .hd{display:flex;justify-content:space-between;align-items:center}
.out .hd b{color:var(--acc)}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.grid2 .rng{border-top:0}
.kv{display:grid;grid-template-columns:auto 1fr;gap:4px 14px;font-size:14px}
.kv span:nth-child(odd){color:var(--dim)}
.field{display:flex;flex-direction:column;gap:3px;margin-top:8px}
.field span{color:var(--dim);font-size:13px}
.field input{width:100%}
.nets{display:flex;flex-direction:column;margin-top:6px;border:1px solid var(--line);border-radius:6px;overflow:hidden}
.nets:empty{display:none}
.nets button{text-align:left;display:flex;justify-content:space-between;border:0;border-bottom:1px solid var(--line);border-radius:0;background:none;padding:7px 10px}
.nets button:hover{background:var(--btn)}.nets button:last-child{border-bottom:0}
.nets small{color:var(--dim)}
.hint{color:var(--dim);font-size:13px;margin-top:8px}
.msg{color:var(--acc);font-size:13px;margin-top:8px;min-height:18px}
input[type=checkbox],input[type=radio]{accent-color:var(--acc)}
.ck{display:flex;gap:6px;align-items:center;color:var(--txt);font-size:14px;margin-top:8px}
/* optionales Hintergrundbild (wie Statusdisplay) */
body.hasbg::before{content:"";position:fixed;inset:0;z-index:-1;background:linear-gradient(rgba(12,14,18,var(--bgdim,.66)),rgba(12,14,18,calc(var(--bgdim,.66) + .12))),var(--bgimg) center/cover no-repeat;animation:bgin .8s ease}
@keyframes bgin{from{opacity:0}to{opacity:1}}
body.hasbg .card{background:rgba(29,32,38,var(--cardA,.83));backdrop-filter:blur(8px)}
body.hasbg #top{background:rgba(20,22,26,calc(var(--cardA,.83) - .05));backdrop-filter:blur(8px)}
body.hasbg footer.credit{color:#c8ccd4;text-shadow:0 1px 3px #000}
input[type=file]{color:var(--dim);font:inherit;font-size:13px}
input[type=file]::file-selector-button{background:var(--btn);color:var(--txt);border:1px solid var(--line);border-radius:6px;padding:6px 10px;margin-right:8px;font:inherit;cursor:pointer}
footer.credit a{color:var(--dim)}footer.credit a:hover{color:var(--acc)}
.dwrap canvas{width:100%;aspect-ratio:320/170;display:block;border-radius:8px;border:1px solid var(--line);background:#000;cursor:pointer;touch-action:pan-y;user-select:none}
#main.clip .dwrap canvas{border-color:var(--red)}
.lmc{margin-top:10px;border-top:1px solid var(--line);padding-top:8px}
.lmc .g{display:grid;grid-template-columns:repeat(auto-fill,minmax(92px,1fr));gap:4px 10px;margin-top:6px}
.lmc label{display:flex;align-items:center;gap:4px;font-size:13px}.lmc input[type=text]{width:46px;padding:3px 5px;font-size:12px}
.lmc .w{color:var(--red);font-size:12px}
.hgrid{display:grid;grid-template-columns:repeat(auto-fill,minmax(320px,1fr));gap:12px;margin-top:10px}
.hc{position:relative;border:1px solid var(--line);border-radius:8px;padding:8px 10px;background:var(--in)}
.hc .ht{font-size:12px;color:var(--dim);display:flex;justify-content:space-between;gap:8px}.hc .ht b{color:var(--txt);font-weight:500}
.hc canvas{width:100%;height:110px;display:block;margin-top:4px;cursor:crosshair}
.hc .tip{position:absolute;top:26px;pointer-events:none;background:#000d;border:1px solid var(--line);border-radius:6px;padding:4px 7px;font-size:12px;white-space:nowrap;display:none;z-index:2}
.seg{display:flex;gap:6px}.seg button{padding:5px 11px}
.strow{display:grid;grid-template-columns:1fr 1.4fr 56px auto;gap:6px;align-items:center;margin-top:4px}.strow select,.strow input{padding:4px 6px;width:100%}
#mxcard{order:2}.mxw{overflow:auto;margin-top:10px}.mx{border-collapse:separate;border-spacing:3px;font-size:13px}
.mx th{color:var(--dim);font-weight:500;padding:2px 4px;white-space:nowrap;text-align:center}.mx th.r{text-align:right}
.mx td{min-width:54px;height:38px;text-align:center;border:1px solid var(--line);border-radius:6px;background:var(--in);cursor:pointer;user-select:none;font-variant-numeric:tabular-nums;color:#556}
.mx td.on{background:#3a2412;border-color:var(--acc);color:var(--txt)}.mx td.hot{border-color:var(--red);color:#ff8a80}.mx td.na{cursor:default;opacity:.3}
.mx td.dim{opacity:.45}.mx td small{display:block;font-size:11px;color:var(--dim)}
.mxpop{position:fixed;z-index:20;background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px;width:260px;box-shadow:0 8px 30px #000a}
.mxpop .rng{border:0}
.fxg{border-top:1px solid var(--line);padding:8px 0}.fxg:first-of-type{border-top:0}
.fxg .hd{display:flex;justify-content:space-between;align-items:center;gap:8px}.fxg .hd b{font-weight:500}
.fxg .bd{margin-top:4px}.fxg.off .bd{display:none}.fxg .st{font-size:12px;color:var(--dim);margin-top:2px}
.fxg .rng{border-top:0;padding:2px 0}.fxg select{padding:5px 8px}
.lim{display:grid;grid-template-columns:1fr 1fr;gap:0 10px;margin-top:4px}.lim:empty{display:none}
.lim .lh{grid-column:1/-1;display:flex;align-items:center;gap:8px;font-size:14px}.lim .lh .gr{margin-left:auto}
.lim .rng{border:0;padding:0}.lim .rng .hd{font-size:13px}.lim .gr{font-variant-numeric:tabular-nums;color:var(--yel);font-size:13px}
.irl{display:flex;flex-direction:column;gap:4px;margin-top:8px}.irl div{display:flex;align-items:center;gap:8px;padding:5px 8px;border:1px solid var(--line);border-radius:6px;background:var(--in)}
.irl div span{flex:1}.irl small{color:var(--dim);font-family:ui-monospace,monospace}.irl button{padding:2px 9px}
footer.credit{max-width:1100px;margin:6px auto 22px;padding:0 16px;text-align:center;font-size:12px;color:var(--dim)}
.off .needdspi{opacity:.45;pointer-events:none}
.eqtop{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.eqtop select{flex:1}
.eqtop label{display:flex;align-items:center;gap:6px;color:var(--dim);font-size:13px}
#eqc{width:100%;height:300px;display:block;margin:12px 0 6px;border-radius:8px;border:1px solid var(--line);background:#07080a;touch-action:none}
#eqbands,#eqxo{display:grid;grid-template-columns:repeat(auto-fill,minmax(380px,1fr));column-gap:28px}
@media(max-width:760px){#eqc{height:220px}#eqbands,#eqxo{grid-template-columns:minmax(0,1fr)}}
.band{border-top:1px solid var(--line);padding:8px 0}
.band.sel{box-shadow:inset 3px 0 var(--acc);background:#2a2117;padding-left:8px}
.band.flat .bp{display:none}
.bh{display:flex;align-items:center;gap:8px}
.bn{width:24px;height:24px;border-radius:50%;background:var(--btn);display:grid;place-items:center;font-size:12px;color:var(--dim);flex:none}
.band.act .bn{background:var(--c);color:#000;font-weight:700}
.bh select{flex:1;padding:5px 8px}
.bp{display:grid;grid-template-columns:1.3fr 1fr 1fr;gap:8px;margin-top:6px}
.bp label{display:flex;flex-direction:column;font-size:12px;color:var(--dim)}
.bp input{padding:5px 8px;width:100%}
.bp input:disabled{opacity:.35}
.sw.sm{width:30px;height:17px}.sw.sm::after{width:13px;height:13px}.sw.sm.on::after{left:15px}
.eqsub{margin-top:14px;padding-top:10px;border-top:1px solid var(--line)}
#outs{display:grid;grid-template-columns:repeat(auto-fill,minmax(300px,1fr));column-gap:28px}
/* ---- Homescreen-Designer ---- */
.ldes{display:grid;gap:14px;margin-top:12px}
@media (min-width:900px){.ldes{grid-template-columns:minmax(0,3fr) minmax(280px,2fr)}}
.lcvwrap canvas{width:100%;aspect-ratio:320/170;display:block;border-radius:8px;border:1px solid var(--line);background:#000;touch-action:none;cursor:crosshair;outline:none}
.lcvwrap canvas:focus{border-color:var(--acc)}
#lelist{margin-top:10px;display:flex;flex-direction:column;gap:4px;max-height:320px;overflow:auto}
.lrow{display:flex;align-items:center;gap:6px;padding:4px 6px;border-radius:6px;background:var(--in);border:1px solid var(--line);cursor:pointer}
.lrow.sel{border-color:var(--acc)}
.lrow .lt{flex:1;min-width:0;overflow:hidden;white-space:nowrap;text-overflow:ellipsis}
.lrow small{color:var(--dim)}
.lrow button{padding:2px 8px;flex:none}
@media (max-width:480px){.lrow button{padding:2px 6px}.lrow{gap:4px}}
.lpg{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.lf{display:flex;flex-direction:column;font-size:12px;color:var(--dim);gap:3px;min-width:0}
.lf input,.lf select{padding:6px 8px;width:100%}
.lf input[type=color]{padding:2px;height:34px;background:var(--in);border:1px solid var(--line);border-radius:6px}
input[type=color]{background:var(--in);border:1px solid var(--line);border-radius:6px}
.lck{display:block;margin-top:8px;font-size:14px}
.lph{margin-bottom:8px;color:var(--acc)}
.lchips button{padding:4px 8px;font-size:12px}
.limg{display:inline-flex;align-items:center;gap:6px;background:var(--in);border:1px solid var(--line);border-radius:6px;padding:4px 6px}
.limg img{max-width:64px;max-height:34px;background:repeating-conic-gradient(#333 0 25%,#222 0 50%) 0 0/8px 8px}
.limg small{color:var(--dim);font-size:11px;line-height:1.2}
.limg button{padding:2px 8px}
code{background:var(--in);padding:1px 5px;border-radius:4px;color:var(--acc);font-size:12px}
.np{margin-top:10px;min-height:44px}
.np .sn{color:var(--acc);font-weight:600}
.np .ti{font-size:14px;margin-top:2px;word-break:break-word}
.np .rs{color:var(--dim);font-size:12px;margin-top:2px}
.np .rs.err{color:var(--red)}
textarea{width:100%;min-height:140px;font:13px/1.45 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;color:var(--txt);background:var(--in);border:1px solid var(--line);border-radius:6px;padding:10px;margin-top:10px;resize:vertical}
</style></head>
<body>
<div id="top"><header><h1>DSPi-Display</h1><span id="hdr">verbinde …</span><nav class="nav"><a href="#bedienung" data-tab="bedienung" title="Bedienung" aria-label="Bedienung"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M11 5 6 9H2v6h4l5 4V5z"/><path d="M15.5 8.5a5 5 0 0 1 0 7M19 5a10 10 0 0 1 0 14"/></svg></a><a href="#eq" data-tab="eq" title="Equalizer" aria-label="Equalizer"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M4 21v-7M4 10V3M12 21v-9M12 8V3M20 21v-5M20 12V3M1 14h6M9 8h6M17 16h6"/></svg></a><a href="#designer" data-tab="designer" title="Homescreen-Designer" aria-label="Homescreen-Designer"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><rect x="2" y="4" width="20" height="13" rx="2"/><path d="M8 21h8M12 17v4"/><path d="M6 13l3-3 2 2 3-4 4 5"/></svg></a><a href="#einstellungen" data-tab="einstellungen" title="Einstellungen" aria-label="Einstellungen"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="3"/><path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06A1.65 1.65 0 0 0 4.68 15a1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06A1.65 1.65 0 0 0 9 4.68a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06A1.65 1.65 0 0 0 19.4 9a1.65 1.65 0 0 0 1.51 1H21a2 2 0 1 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z"/></svg></a></nav></header></div>
<main id="app">
<div class="card warn" id="apcard" style="display:none">
  <h2 style="color:var(--acc)">WLAN einrichten</h2>
  <div class="hint">Das Bedienteil ist im Setup-Modus. Unten unter <b>Netzwerk</b> dein WLAN auswählen und das Passwort eingeben. Danach startet es neu und verbindet sich.</div>
</div>

<div class="tab" id="tab-bedienung">
<div class="stack">
<div class="card needdspi" id="main">
  <div class="dwrap"><canvas id="dcv" title="Mausrad oder waagerecht wischen = Lautstärke, Klick = Mute"></canvas></div>
  <div class="btns"><button id="down">&minus;</button><button class="mute grow" id="mute">Mute</button><button class="play" id="mplay" title="Radio Play/Stopp">&#9654;</button><button id="up">+</button></div>
</div>

<div class="card needdspi" id="presetcard"><h2>Presets</h2>
  <div class="chips" id="presets"></div>
  <div class="row" style="margin-top:10px;flex-wrap:wrap"><label>Aktuelle Einstellungen speichern in</label>
    <select id="saveslot"></select><button id="savebtn">Speichern</button></div>
</div>

<details class="card needdspi" id="klangcard"><summary><h2>Klang</h2></summary>
  <div class="row"><label>Nachtmodus</label><button class="sw" data-k="night"></button></div>
  <div class="row"><label>Loudness</label><button class="sw" data-k="loudness"></button></div>
  <div class="rng"><div class="hd"><span>Loudness-Stärke</span><span class="v" id="v-loudint"></span></div>
    <input type="range" data-k="loudint" min="0" max="200" step="10" data-u="%"></div>
  <div class="row"><label>Leveller</label><button class="sw" data-k="leveller"></button></div>
  <div class="row"><label>Crossfeed</label><button class="sw" data-k="crossfeed"></button></div>
  <div class="row"><label>EQ-Bypass</label><button class="sw" data-k="bypass"></button></div>
  <div class="rng"><div class="hd"><span>Preamp</span><span class="v" id="v-preamp"></span></div>
    <input type="range" data-k="preamp" min="-30" max="12" step="0.5" data-u="dB"></div>
  <details style="margin-top:2px"><summary><span class="src">Preamp je Eingang</span></summary><div id="prech"></div>
    <div class="hint" style="margin-top:2px">Der Regler darüber stellt alle Eingänge gleich ein.</div></details>
  <div class="row"><label>Eingang</label><select data-k="input"><option value="0">USB</option><option value="1">S/PDIF</option><option value="2">I2S</option></select></div>
  <div class="row"><label>Sleep-Timer <span class="src" id="sleeprem"></span></label>
    <select id="sleep"><option value="0">aus</option><option value="15">15 min</option><option value="30">30 min</option><option value="45">45 min</option><option value="60">60 min</option><option value="90">90 min</option><option value="120">120 min</option></select></div>
</details>
</div>
<div class="stack">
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

<details class="card" id="raincard"><summary><h2>Matrix-Regen</h2></summary>
  <div class="np"><div class="rs" id="rnstate">–</div></div>
  <div class="btns"><button class="pri grow" id="rnall">Für alle starten</button><button id="rnloc">Nur hier</button><button id="rnstop">Stopp</button></div>
  <div class="msg" id="rnmsg"></div>
  <div class="kv" id="rnpeers"></div>
  <div class="hint">„Für alle“ startet den Regen gleichzeitig auf allen Geräten im Netz, die das gemeinsame Protokoll kennen (Bedienteil, Wandpanel, Statusdisplays). Eine Taste am Bedienteil beendet ihn. Tempo, Farbe, Text und Bildschirmschoner unter Einstellungen. Per MQTT: <i>set/matrix</i> = true / false.</div>
</details>

<details class="card needdspi" id="fxcard"><summary><h2>Effekte</h2></summary>
  <div id="fxbody"><div class="hint">Lade …</div></div>
  <div class="hint">Die wichtigsten Regler; alles Weitere (Ausgänge, Profile, Routing) in der DSPi Console. Effekte werden mit dem Preset gespeichert.</div>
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
<details class="full card needdspi" id="outcard"><summary><h2>Ausgänge</h2></summary>
  <div id="outs"></div>
</details>
</div>

<div class="tab" id="tab-eq">
<details class="full card needdspi" id="mxcard"><summary><h2>Routing-Matrix</h2></summary>
  <div class="eqtop"><label class="src" style="display:flex;gap:6px;align-items:center">Quelle <select id="mxsrc"><option value="0">USB</option><option value="1">S/PDIF</option><option value="2">I2S</option></select></label><span class="src" id="mxsrcinfo"></span></div>
  <div class="eqtop" style="margin-top:6px"><label><input type="checkbox" id="mxhide" checked> nur aktive Ausgänge</label><span class="src" style="flex:1">Klick = an/aus · Rechtsklick oder lange drücken = Pegel und Phase</span>
    <button id="mxrevert" title="Matrix und alle anderen Einstellungen auf den gespeicherten Stand des Presets zurücksetzen">Gespeichertes Preset laden</button></div>
  <div class="mxw" id="mxgrid"><div class="hint">Lade …</div></div>
  <div class="hint">Zeilen = Eingangskanäle der DSPi, Spalten = Ausgänge. Die gewählte Quelle (USB, S/PDIF, I2S) speist die Eingangskanäle – eine Matrix für alle Quellen. Mehrere Eingänge auf einem Ausgang werden addiert. Pegel über 0 dB sind rot markiert. Änderungen wirken sofort; dauerhaft über „Speichern“ bei den Presets.</div>
</details>

<details class="full card needdspi" id="eqcard"><summary><h2>Equalizer</h2></summary>
  <div class="eqtop"><select id="eqch"></select><label><input type="checkbox" id="eqlink" checked> <span id="eqlinkt">L/R gekoppelt</span></label><label title="Spektrum des Kanals hinter der EQ-Kurve (misst die DSPi)"><input type="checkbox" id="eqrta"> Spektrum</label><button id="eqreload" title="neu laden">&#x21bb;</button></div>
  <canvas id="eqc"></canvas>
  <div class="hint" style="margin-top:0">Punkte ziehen: waagerecht = Frequenz, senkrecht = Verstärkung. Änderungen wirken sofort; dauerhaft über <b>Preset speichern</b>.</div>
  <div id="eqbands"></div>
  <div class="eqsub" id="xowrap"><h2>Frequenzweiche</h2><div id="eqxo"></div></div>
</details>
</div>

<div class="tab" id="tab-designer">
<details class="full card" id="laycard"><summary><h2>Homescreen-Designer</h2></summary>
  <div class="hint" id="lnofat" style="display:none;color:var(--red)">Kein Dateisystem auf dem Bedienteil. Partitionsschema „16M Flash (3MB APP/9.9MB FATFS)“ wählen, dann lassen sich Layouts und Bilder speichern.</div>
  <div class="eqtop"><select id="lslot"></select><input type="text" id="lname" maxlength="23" placeholder="Name" style="flex:1;min-width:120px">
    <label><input type="checkbox" id="llive" checked> live am Gerät</label></div>
  <div class="ldes">
    <div class="lleft">
      <div class="lcvwrap"><canvas id="lcv" tabindex="0"></canvas></div>
      <div class="hint" style="margin-top:6px">Element anklicken und ziehen, Ecke unten rechts = Größe. Pfeiltasten verschieben um 1 px (mit Shift 5 px).</div>
      <div class="btns" style="flex-wrap:wrap"><select id="laddtype"><option value="1">Text</option><option value="7">Rechteck</option><option value="8">Linie</option><option value="9">Bild</option><option value="2">Lautstärke</option><option value="3">Pegelanzeige</option><option value="4">Lautstärkebalken</option><option value="5">Preset-Punkte</option><option value="6">Radio-Symbol</option><option value="10">Spektrum</option><option value="11">WLAN-Symbol</option><option value="12">Zustandsbild</option><option value="13">Matrix-Regen</option></select>
        <button id="ladd">+ Element</button><label class="src" style="display:flex;align-items:center;gap:6px">Hintergrund <input type="color" id="lbg"></label></div>
      <div id="lelist"></div>
    </div>
    <div class="lright"><div id="lprops"><div class="hint">Kein Element gewählt.</div></div></div>
  </div>
  <div class="btns" style="flex-wrap:wrap"><button class="pri grow" id="lsave">Speichern &amp; aktivieren</button><button id="lact">Aktivieren</button><button id="ldel">Löschen</button></div>
  <div class="btns" style="flex-wrap:wrap"><button id="lexp" title="Dieses Layout mit allen benutzten Bildern als Datei speichern">Exportieren</button><button id="lbak" title="Alle 4 Speicherplätze mit Bildern in einer Datei sichern">Alle sichern</button>
    <button id="limp" title="Layout- oder Sicherungsdatei laden">Importieren …</button><input type="file" id="limpf" accept=".dspi-layout,.json,.txt,application/json,text/plain" style="display:none"></div>
  <div class="btns" style="flex-wrap:wrap"><button id="lstd">Standard laden</button></div>
  <div class="msg" id="lmsg"></div>
  <h2 style="margin-top:16px">Bilder</h2>
  <div class="btns" style="flex-wrap:wrap;align-items:center"><input type="file" id="lfile" accept="image/*" style="flex:1;min-width:180px"><label class="src"><input type="checkbox" id="lfit" checked> auf Displaygröße verkleinern</label><button id="lup">Hochladen</button></div>
  <div class="chips" id="limgs"></div>
  <div class="hint">Bilder werden im Browser verkleinert und als PNG gespeichert (max. 400 KB). Durchsichtige Bereiche bleiben durchsichtig.</div>
  <div class="hint">Platzhalter für Texte: <span id="lph"></span></div>
</details>
</div>

<div class="tab" id="tab-einstellungen">
<div class="stack">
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

<details class="card needdspi" id="ircard"><summary><h2>Fernbedienung</h2></summary>
  <div class="kv" id="irinfo"><span>Empfänger</span><span>–</span></div>
  <div class="btns" style="flex-wrap:wrap;align-items:center"><label class="src" style="display:flex;gap:6px;align-items:center">GPIO der DSPi <select id="irpin"></select></label>
    <button id="irrx">Einrichten</button><button id="irrxdel">Entfernen</button></div>
  <div class="irl" id="irlist"></div>
  <div class="btns" style="flex-wrap:wrap;align-items:center"><select id="iract" style="flex:1;min-width:180px"></select><select id="irpre" style="display:none"></select><button class="pri" id="irlearn">Anlernen</button></div>
  <div class="msg" id="irmsg"></div>
  <div class="hint">IR-Empfänger mit eingebauter Demodulation (z. B. TSOP4838, VS1838B): VCC an 3,3 V, GND, OUT an einen freien GPIO des RP2350-Zero. Die DSPi liest ihn selbst aus – die Fernbedienung funktioniert also auch ohne Bedienteil. Bis zu 16 Tasten, NEC/RC5/RC6 und alle anderen Fernbedienungen über eine Signatur.</div>
</details>

<details class="card" id="uicard"><summary><h2>Oberfläche</h2></summary>
  <label class="ck" style="margin-top:0"><input type="checkbox" id="uiBg"> zufälliges Hintergrundbild (picsum.photos)</label>
  <div class="row" style="margin-top:8px"><label>Neues Bild</label><select id="uiChg"><option value="0">bei jedem Seitenaufruf</option><option value="60">stündlich</option><option value="1440">täglich</option></select></div>
  <div class="row"><label>Unschärfe</label><select id="uiBlur"><option value="0">aus</option><option value="2">leicht</option><option value="5">stark</option></select></div>
  <div class="row"><label>schwarz-weiß</label><input type="checkbox" id="uiGray"></div>
  <div class="rng"><div class="hd"><span>Transparenz</span><span class="v" id="uiTrV"></span></div><input type="range" id="uiTr" min="0" max="100" step="5"></div>
  <div class="btns" style="flex-wrap:wrap;align-items:center"><button id="uiNext">Anderes Bild</button><label class="ck" style="margin:0"><input type="checkbox" id="uiPin"> dieses Bild dauerhaft verwenden</label></div>
  <div class="hint">Das Bild lädt dein Browser direkt von picsum.photos – dafür braucht er Internet, das Bedienteil selbst lädt nichts. Ohne Internet bleibt der normale Hintergrund. „Stündlich“/„täglich“ zeigt auf allen Geräten dasselbe Bild. Gilt für alle Browser.</div>
</details>

<details class="card" id="rncfgcard"><summary><h2>Matrix-Regen</h2></summary>
  <div class="grid2">
    <div class="field"><span>Dauer (s, 0 = endlos)</span><input type="number" id="rndur" min="0" max="36000"></div>
    <div class="field"><span>Farbe</span><input type="color" id="rncol"></div>
  </div>
  <div class="rng"><div class="hd"><span>Tempo</span><span class="v" id="rnspdv"></span></div><input type="range" id="rnspd" min="25" max="400" step="5"></div>
  <div class="rng"><div class="hd"><span>Dichte</span><span class="v" id="rndensv"></span></div><input type="range" id="rndens" min="5" max="100" step="5"></div>
  <div class="field"><span>Text im Regen (optional, höchstens 32 Zeichen, ohne Umlaute)</span><input type="text" id="rntxt" maxlength="32" placeholder="z. B. WAKE UP"></div>
  <div class="row"><label>Zeichengröße am Bedienteil</label><select id="rnscale"><option value="1">klein</option><option value="2">mittel</option><option value="3">groß</option></select></div>
  <div class="row"><label>Musikgesteuert<br><span class="src">Helligkeit folgt dem Pegel, der Takt geht an die anderen Geräte</span></label><input type="checkbox" id="rnbeat"></div>
  <h2 style="margin-top:16px">Bildschirmschoner</h2>
  <div class="row"><label>Matrix-Regen als Bildschirmschoner</label><select id="rnsaver"><option value="0">aus</option><option value="1">nur hier</option><option value="2">für alle Geräte</option></select></div>
  <div class="row"><label>nach</label><select id="rnsavm"></select></div>
  <div class="hint" id="rnsavhint" style="margin-top:4px"></div>
  <h2 style="margin-top:16px">Synchronisieren</h2>
  <div class="row"><label>Mit anderen Geräten (UDP)</label><input type="checkbox" id="rnsync"></div>
  <div class="row"><label>Broadcast statt Multicast<br><span class="src">falls Router oder Repeater Multicast filtern</span></label><input type="checkbox" id="rnbc"></div>
  <div class="grid2">
    <div class="field"><span>Netzname (optional)</span><input type="text" id="rnnet" maxlength="16" autocomplete="off"></div>
    <div class="field"><span>Gruppe (optional)</span><input type="text" id="rngrp" maxlength="16" autocomplete="off"></div>
  </div>
  <div class="btns"><button class="pri grow" id="rnsave">Speichern</button></div>
  <div class="msg" id="rncfgmsg"></div>
  <div class="hint">Multicast 239.255.77.1, Port 7701 (Protokoll: docs/matrix-sync.md im Repo). Mit Netzname reagieren nur Geräte mit demselben Netznamen aufeinander, z. B. um Testgeräte zu trennen. Gruppe: dieses Gerät reagiert zusätzlich auf Starts, die nur an diese Gruppe gehen.</div>
</details>
</div>
<div class="stack">
<details class="card" id="fwcard"><summary><h2>Firmware</h2></summary>
  <div class="kv" id="ouInfo"><span>Installiert</span><span>–</span></div>
  <div class="btns" style="flex-wrap:wrap;align-items:center"><button id="ouChk">Jetzt prüfen</button><button class="pri" id="ouInst" style="display:none"></button>
    <a id="ouRel" target="_blank" rel="noopener" style="color:var(--dim);font-size:13px;margin-left:4px">Was ist neu?</a></div>
  <label class="ck"><input type="checkbox" id="ouDaily"> einmal am Tag nach neuer Version schauen</label>
  <div class="msg" id="oumsg"></div>
  <div class="hint">Lädt die Firmware des Bedienteils aus den GitHub-Releases und prüft sie (HTTPS, Größe, SHA-256), bevor sie aktiviert wird. Das Radio stoppt dafür kurz, danach startet das Bedienteil neu. Die DSPi selbst wird weiterhin per USB am PC aktualisiert.</div>
</details>

<details class="card" id="dispcard"><summary><h2>Display</h2></summary>
  <div class="rng"><div class="hd"><span>Helligkeit</span><span class="v" id="v-bright"></span></div>
    <input type="range" data-k="bright" min="10" max="100" step="10" data-u="%" data-set="change"></div>
  <div class="row"><label>Standby nach</label><select data-k="standby"><option value="0">aus</option><option value="1">1 min</option><option value="2">2 min</option><option value="3">5 min</option><option value="4">10 min</option><option value="5">30 min</option></select></div>
  <div class="rng"><div class="hd"><span>Standby-Helligkeit</span><span class="v" id="v-standbybright"></span></div>
    <input type="range" data-k="standbybright" min="0" max="50" step="5" data-u="%" data-set="change"></div>
  <div class="rng"><div class="hd"><span>Nacht-Limit</span><span class="v" id="v-nightlimit"></span></div>
    <input type="range" data-k="nightlimit" min="-50" max="0" step="1" data-u="dB" data-set="change"></div>
</details>

<details class="card" id="statcard"><summary><h2>Status</h2></summary>
  <div class="kv" id="status"></div>
</details>

</div>
<details class="full card" id="histcard"><summary><h2>Verlauf</h2></summary>
  <div class="eqtop"><div class="seg" id="hrange"><button data-r="d" class="on">24 Stunden</button><button data-r="w">7 Tage</button></div><span class="src" id="hinfo" style="flex:1;text-align:right"></span></div>
  <div class="hgrid" id="hcharts"></div>
  <div class="hint">Das Bedienteil misst alle 10 s und speichert je Minute (24 h) bzw. je 10 Minuten (7 Tage) einen Wert – Speicher und Puffer als Minimum, sonst als Mittelwert. Nach einem Neustart beginnt der Verlauf neu.</div>
</details>
</div>
</main>
<footer class="credit"><span id="foot"></span><br>
Klangbearbeitung: <a href="https://github.com/WeebLabs/DSPi" target="_blank" rel="noopener">DSPi von WeebLabs</a> &nbsp;·&nbsp; Bedienteil: <a href="https://github.com/Lowtec192/DSPI-Display" target="_blank" rel="noopener">DSPI-Display</a></footer>
<script>
const $=id=>document.getElementById(id),qa=s=>[...document.querySelectorAll(s)];
let S=null,C=null,drag=0,dragVol=null,touched=0,sleepChoice=0;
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
  S=s;rnSync(s);$('app').classList.toggle('off',!s.online);
  $('apcard').style.display=s.ap?'block':'none';
  if(Date.now()-drag<1200&&dragVol!==null)s.vol=dragVol;   // eigene Aenderung nicht vom alten Stand ueberschreiben lassen
  $('mute').classList.toggle('on',s.mute);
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
  limLive();
  if(s.mxGen!==undefined&&s.mxGen!==mxGen&&$('mxcard').open&&!mxPop)mxLoad();
  $('foot').textContent=(s.fw||'DSPi nicht verbunden')+'  ·  CPU '+s.cpu+' %';
  $('hdr').textContent=s.online?((s.dev?s.dev+'  ·  ':'')+'P'+s.preset+(s.presetName?' '+s.presetName:'')+'  ·  '+s.source+'  ·  '+(s.mute?'MUTE':(+s.vol).toFixed(1)+' dB')):(s.ap?'WLAN-Setup':'DSPi nicht verbunden');
}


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
    '<div class="out"><div class="hd"><b>Ausgang '+o.n+esc(chLbl((S&&S.nIn||2)+o.n-1))+'</b><span>stumm <button class="sw red" data-out="'+o.n+'"></button></span></div>'+
    '<div class="grid2"><div class="rng"><div class="hd"><span>Pegel</span><span class="v" id="v-og'+o.n+'"></span></div><input type="range" min="-40" max="12" step="0.5" data-og="'+o.n+'"></div>'+
    '<div class="rng"><div class="hd"><span>Delay</span><span class="v" id="v-od'+o.n+'"></span></div><input type="range" min="0" max="20" step="0.1" data-od="'+o.n+'"></div></div><div class="lim" id="lim-'+(o.n-1)+'"></div></div>').join('')||'<div class="hint">Keine aktiven Ausgänge.</div>';
    limRender();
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
  if(c.layout){lSlots(c);liveCheck(c)}
  // Display
  setRange('bright',c.display.bright);setSel('standby',c.display.standby);setRange('standbybright',c.display.standbyBright);setRange('nightlimit',c.display.nightLimit);
  // Netzwerk
  const n=c.net;
  $('netinfo').innerHTML=kv([['Status',n.ap?'Setup-Hotspot „'+n.apSsid+'“':n.wifiState],['Netz',n.ssid||'–'],['IP',n.ip?n.ip+'  ('+n.host+'.local)':'–'],['Signal',n.rssi?n.rssi+' dBm':'–'],['MQTT',n.mqttHost?(n.mqttConnected?'verbunden':'getrennt'):'aus']]);
  if(!$('ssid').value&&document.activeElement!==$('ssid'))$('ssid').value=n.ssid;
  $('wpass').placeholder=n.ssid?'leer lassen = bisheriges behalten':'WLAN-Passwort';
  if(!$('mhost').dataset.init){$('mhost').dataset.init=1;$('mhost').value=n.mqttHost;$('mport').value=n.mqttPort;$('muser').value=n.mqttUser;$('mbase').value=n.mqttBase;$('mpass').placeholder=n.mqttHasPass?'gespeichert, leer = behalten':'';setSw($('mann'),n.mqttAnnounce)}
  if(n.ap&&location.hash!=='#einstellungen')location.hash='einstellungen';
  // Status
  const st=c.status;
  $('status').innerHTML=kv([['Bedienteil',st.bt||'–'],['DSPi-Firmware',st.fw||'–'],['Temperatur',st.temp?st.temp.toFixed(1)+' °C':'–'],['CPU-Last',st.cpu0+' % / '+st.cpu1+' %'],['Samplerate',st.rate?st.rate+' Hz':'–'],['Puffer',st.buf>=0?st.buf+' %':'–'],['Takt / Spannung',st.clk+' MHz / '+st.coreV.toFixed(2)+' V'],['Laufzeit',Math.floor(st.uptime/3600)+' h '+String(Math.floor(st.uptime/60)%60).padStart(2,'0')+' min'],['Letzter Neustart',st.reset||'–'],['Gerätename DSPi',S&&S.dev||'–'],
    ['Benachrichtigungen',c.notify?'an ('+c.notifyCount+' empfangen)':'aus – in der DSPi Console bei der UART-Steuerung einschalten (sonst fragt das Bedienteil regelmäßig ab)']]);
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
  drawEqRta(g,k);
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

// ---- Homescreen-Designer ----
const LT={1:'Text',2:'Lautstärke',3:'Pegelanzeige',4:'Lautstärkebalken',5:'Preset-Punkte',6:'Radio-Symbol',7:'Rechteck',8:'Linie',9:'Bild',10:'Spektrum',11:'WLAN-Symbol',12:'Zustandsbild',13:'Matrix-Regen'};
// Schriften wie am Gerät: [Name, Hoehe am Geraet, CSS-Groesse, fett, mono]
const LF=[['Klein 6×8',8,8,0,1],['Normal 16',16,13,0,0],['Groß 26',26,21,0,0],['7-Segment 48 (Ziffern)',48,44,1,1],['Sans 9',22,13,0,0],['Sans 12',29,17,0,0],['Sans 18',42,25,0,0],['Sans 24',56,33,0,0],['Sans fett 9',22,13,1,0],['Sans fett 12',29,17,1,0],['Sans fett 18',42,25,1,0],['Sans fett 24',56,33,1,0]];
const LD=[[0,'oben links'],[1,'oben Mitte'],[2,'oben rechts'],[4,'Mitte links'],[5,'Mitte'],[6,'Mitte rechts'],[8,'unten links'],[9,'unten Mitte'],[10,'unten rechts']];
const LPH=['time','timesec','date','weekday','clock','vol','pnum','pname','source','input','station','title','rstate','badges','cpu','mode','temp','ip','rssi','fw','buf'];
let LY=null,lSel=-1,lDrag=null,lImgs=[],lImgCache={},lSlot=0,lBoxes=[];
const SC=3; // interne Aufloesung der Vorschau
function c565(c){const r=(c>>11)&31,g=(c>>5)&63,b=c&31;return'#'+[(r<<3)|(r>>2),(g<<2)|(g>>4),(b<<3)|(b>>2)].map(v=>v.toString(16).padStart(2,'0')).join('')}
function h565(h){const r=parseInt(h.slice(1,3),16),g=parseInt(h.slice(3,5),16),b=parseInt(h.slice(5,7),16);return((r&0xF8)<<8)|((g&0xFC)<<3)|(b>>3)}
function lParse(t){const L={name:'Layout',bg:0,el:[]};t.split('\n').forEach(l=>{l=l.replace(/\r$/,'');if(l.startsWith('N|'))L.name=l.slice(2);else if(l.startsWith('G|'))L.bg=parseInt(l.slice(2),16)||0;
  else if(l.startsWith('E|')){const f=l.slice(2).split('|');if(f.length<13)return;const n=f.slice(0,10).map(Number);
    L.el.push({type:n[0],x:n[1],y:n[2],w:n[3],h:n[4],font:n[5],size:n[6],datum:n[7],cond:n[8],flags:n[9],c1:parseInt(f[10],16),c2:parseInt(f[11],16),text:f[12]||'',
      fx:f.length>=16?(+f[13]||0):0,fxs:f.length>=16?Math.max(1,Math.min(3,+f[14]||1)):1,fxc:f.length>=16?(parseInt(f[15],16)||0):0,rows:[]})}
  else if(l.startsWith('R|')&&L.el.length){const f=l.slice(2).split('|');if(f.length>=3)L.el[L.el.length-1].rows.push({th:+f[0]||0,frames:Math.max(1,+f[1]||1),file:f.slice(2).join('|')})}});return L}
function lSer(L){const hx=v=>(v&0xFFFF).toString(16).toUpperCase().padStart(4,'0'),cl=s=>String(s).replace(/[|\n\r]/g,' ');
  return 'N|'+cl(L.name).slice(0,23)+'\nG|'+hx(L.bg)+'\n'+L.el.map(e=>['E',e.type,e.x,e.y,e.w,e.h,e.font,e.size,e.datum,e.cond,e.flags,hx(e.c1),hx(e.c2),cl(e.text).slice(0,47),e.fx||0,e.fxs||1,hx(e.fxc||0)].join('|')+(e.rows||[]).map(r=>'\nR|'+Math.round(r.th)+'|'+(r.frames||1)+'|'+cl(r.file).slice(0,31)).join('')).join('\n')+'\n'}
function lExpand(t){const r=S&&S.radio||{},d=new Date(),p2=n=>String(n).padStart(2,'0');
  const V={pnum:S?S.preset:1,pname:S?S.presetName:'',station:r.on?r.name:'',title:r.on?r.title:'',rstate:r.on?r.state:'aus',input:S?S.source:'',
    source:r.on?(r.err?'Radio  '+r.err:r.state==='spielt'?'Radio  '+r.name:'Radio  '+r.state):(S?S.source:''),
    time:p2(d.getHours())+':'+p2(d.getMinutes()),timesec:p2(d.getHours())+':'+p2(d.getMinutes())+':'+p2(d.getSeconds()),date:p2(d.getDate())+'.'+p2(d.getMonth()+1)+'.'+d.getFullYear(),
    weekday:['Sonntag','Montag','Dienstag','Mittwoch','Donnerstag','Freitag','Samstag'][d.getDay()],
    vol:S?(S.mute?'MUTE':(+S.vol).toFixed(1)):'',cpu:S?S.cpu:0,mode:'Master',fw:S?S.fw:'',buf:r.buf||0,
    temp:C&&C.status&&C.status.temp?C.status.temp.toFixed(1):'',ip:C&&C.net?C.net.ip:'',rssi:C&&C.net?C.net.rssi:'',
    badges:S?(S.ap?'WLAN-Setup':S.night&&S.sleep?"Nacht  Sleep "+S.sleep+"'":S.night?'Nacht':S.sleep?'Sleep '+S.sleep+' min':''):''};
  V.clock=V.time;return t.replace(/\{(\w{1,12})\}/g,(m,k)=>k in V?String(V[k]):m)}
function lGrad(k,x,w){const g=k.createLinearGradient(x,0,x+w,0);[[0,'#1e5ac8'],[.55,'#00beff'],[.8,'#32d7aa'],[.93,'#ebc83c'],[1,'#fa7832']].forEach(s=>g.addColorStop(s[0],s[1]));return g}
function lFont(k,id,size){const f=LF[id]||LF[1];k.font=(f[3]?'700 ':'')+(f[2]*Math.max(1,size))+'px '+(f[4]?'ui-monospace,Menlo,Consolas,monospace':'system-ui,Arial,sans-serif');return f[1]*Math.max(1,size)}
function lBox(e,w,fh){const hx=e.datum&3,vy=e.datum>>2;return{x:e.x-(hx==1?w/2:hx==2?w:0),y:e.y-(vy==1?fh/2:vy==2?fh:0),w:w,h:fh}}
function lVisible(e){const on=S&&S.radio&&S.radio.on;return e.cond==1?on:e.cond==2?!on:true}
// ---- Pegel: alle Kanaele kommen als S.ch=[[Pegel,Spitze],...]; im Browser weich nachgefuehrt (faellt wie am Geraet mit 30 dB/s)
const MV={};let mvT=0;
function mvUpdate(){const now=performance.now(),dt=mvT?Math.min(.5,(now-mvT)/1000):0;mvT=now;((S&&S.ch)||[]).forEach((v,i)=>{const p=MV[i];MV[i]=p===undefined?v[0]:Math.max(v[0],p-30*dt)})}
function mLevel(c){const v=S&&S.ch&&S.ch[c];if(!v)return[-30-c*3,-24];const d=MV[c];return[d===undefined?v[0]:d,v[1]]}
function mCounts(){const nIn=S&&S.nIn||2,nOut=S&&S.ch&&S.ch.length?S.ch.length-nIn:(S&&S.nOut)||3;return[nIn,nOut]}
function chLbl(c){const n=C&&C.chNames&&C.chNames[c];return n?' – '+n:''}
function mDefLabel(o,x){const[nIn]=mCounts(),n=C&&C.chNames&&C.chNames[o?nIn+x-1:x-1];return n?n.slice(0,3):o?String(x):x==1?'L':x==2?'R':String(x)}
// Kanalauswahl "i1:L i2:R o1-3 o4:SW" (leer = L/R + aktive Ausgaenge) - wie meterList() am Geraet
function mList(e){const[nIn,nOut]=mCounts(),t=(e.text||'').trim();
  if(!t)return S&&S.meters&&S.meters.length?S.meters.map((m,i)=>({c:m.c,l:m.l,o:i>=2})):[{c:0,l:'L',o:0},{c:1,l:'R',o:0}].concat([1,2,3].map(j=>({c:1+j,l:String(j),o:1})));
  const r=[];t.split(/[\s,;]+/).forEach(tok=>{const m=/^([io])(\d+)(?:-(\d+))?(?::(\S+))?$/i.exec(tok);if(!m)return;const o=m[1].toLowerCase()==='o',a=+m[2],b=m[3]?+m[3]:a;
    for(let x=a;x<=b;x++){if(x<1||(o?x>nOut:x>nIn))continue;r.push({c:o?nIn+x-1:x-1,o:o,l:m[4]&&a===b?m[4].slice(0,3):mDefLabel(o,x)})}});return r}
// ---- Kontrast-Effekte wie am Geraet (fxBox / fxText) ----
function fxBoxW(k,e,x,y,w,h){if(!e.fx||w<=0||h<=0)return;const s=e.fxs||1;k.save();k.fillStyle=c565(e.fxc||0);
  if(e.fx==1){k.globalAlpha*=150/255;k.fillRect(x+s+1,y+s+1,w,h)}else if(e.fx==2){k.globalAlpha*=110/255;k.fillRect(x-s-1,y-s-1,w+2*s+2,h+2*s+2)}
  else{k.globalAlpha*=165/255;k.fillRect(x-s-2,y-s-1,w+2*s+4,h+2*s+2)}k.restore()}
function fxTextW(k,e,t,x,y,col){const s=e.fxs||1;if(e.fx==1){k.fillStyle=c565(e.fxc||0);k.fillText(t,x+s,y+s)}
  else if(e.fx==2){k.fillStyle=c565(e.fxc||0);for(let dy=-s;dy<=s;dy+=s)for(let dx=-s;dx<=s;dx+=s)if(dx||dy)k.fillText(t,x+dx,y+dy)}k.fillStyle=col;k.fillText(t,x,y)}
// Umriss einer Grafik (fuer Effekte und Auswahl)
function lGeom(e){const F1=e.flags&1;switch(e.type){
  case 3:return{x:e.x,y:e.y,w:Math.max(10,e.w),h:Math.max(8,e.h)+(F1?11:0)};
  case 4:case 7:return{x:e.x,y:e.y,w:Math.max(1,e.w),h:Math.max(1,e.h)};
  case 5:{const r=Math.max(1,e.size);return{x:e.x-r,y:e.y-r,w:29*r+1,h:2*r+1}}
  case 6:{const s=Math.max(4,e.size);return{x:e.x,y:e.y-s/2,w:s,h:s}}
  case 8:return{x:Math.min(e.x,e.x+e.w),y:Math.min(e.y,e.y+e.h),w:Math.abs(e.w)+1,h:Math.abs(e.h)+1};
  case 10:return{x:e.x,y:e.y,w:Math.max(20,e.w),h:Math.max(10,e.h)};
  case 11:return{x:e.x,y:e.y,w:Math.max(8,e.w),h:Math.max(6,e.h)};
  case 13:return{x:e.x,y:e.y,w:Math.max(6,e.w),h:Math.max(8,e.h)};
  case 12:{const r=stRowFor(e,true),im=r&&lImg(r.file);if(im&&im.complete&&im.naturalWidth)return{x:e.x,y:e.y,w:im.naturalWidth/(r.frames||1),h:im.naturalHeight};return{x:e.x,y:e.y,w:32,h:32}}
  case 9:{const im=lImg(e.text);let w=e.w,h=e.h;if(im&&im.complete&&im.naturalWidth&&(w<=0||h<=0)){w=im.naturalWidth;h=im.naturalHeight}return{x:e.x,y:e.y,w:w>0?w:60,h:h>0?h:40}}}return null}
function lFxGraphic(k,e){if(!e.fx||e.type<3)return;
  if(e.type==5){const r=Math.max(1,e.size),st=r*3,s=e.fxs||1;k.save();k.fillStyle=c565(e.fxc||0);   // jeder Preset-Punkt einzeln
    for(let j=0;j<10;j++){const x=e.x+j*st;k.globalAlpha=(e.fx==1?150:e.fx==2?110:165)/255;k.beginPath();
      if(e.fx==1)k.arc(x+s,e.y+s,r,0,7);else k.arc(x,e.y,r+s+(e.fx==3?1:0),0,7);k.fill()}k.restore();return}
  if(e.type==8&&e.fx!=3){const s=e.fxs||1;k.save();k.strokeStyle=c565(e.fxc||0);if(e.fx==1){k.lineWidth=Math.max(1,e.size);k.beginPath();k.moveTo(e.x+s,e.y+s);k.lineTo(e.x+e.w+s,e.y+e.h+s)}
    else{k.lineWidth=Math.max(1,e.size)+2*s;k.beginPath();k.moveTo(e.x,e.y);k.lineTo(e.x+e.w,e.y+e.h)}k.stroke();k.restore();return}
  const g=lGeom(e);if(g)fxBoxW(k,e,g.x,g.y,g.w,g.h)}
// Zeichnet ein Layout wie am Geraet. ed = Designer (Auswahl, unsichtbare Elemente blass, Platzhalter sichtbar)
function lRender(c,L,ed){
  if(!c||!L)return[];if(c.width!==320*SC){c.width=320*SC;c.height=170*SC}
  const k=c.getContext('2d');k.setTransform(SC,0,0,SC,0,0);k.fillStyle=c565(L.bg);k.fillRect(0,0,320,170);k.textBaseline='middle';const boxes=[];
  if(!ed&&S&&S.rain){const R=S.rain;k.fillStyle='#000';k.fillRect(0,0,320,170);   // Vollbild-Regen wie am Geraet
    rnRender(k,0,0,320,170,R.sc,{seed:R.seed,spd:R.spd,dens:R.dens,dur:R.dur},Math.round(performance.now()-RNB.base),R.col,R.txt,rnRev('live:'+R.seed,R.txt),R.g);return boxes}
  L.el.forEach((e,i)=>{let b=null;const vis=lVisible(e);if(!vis&&!ed)return;k.globalAlpha=vis?1:.25;lFxGraphic(k,e);
    if(e.type==1){let t=lExpand(e.text);if(!t){if(!ed)return;t=e.text;k.globalAlpha=.35}const fh=lFont(k,e.font,e.size);let col=c565(e.c1);
      if((e.flags&4)&&S&&S.radio&&S.radio.on)col=S.radio.err?'#ffa500':'#00bfff';
      const tw=k.measureText(t).width,mq=(e.flags&1)&&e.w>0&&tw>e.w;b=lBox(e,mq?e.w:tw,fh);
      if(e.fx==3)fxBoxW(k,e,b.x,b.y,b.w,b.h);
      if(e.flags&2){k.fillStyle=c565(e.c2);k.fillRect(b.x-3,b.y-2,b.w+6,b.h+4)}
      k.save();if(mq){k.beginPath();k.rect(b.x-3,b.y-3,b.w+6,b.h+6);k.clip();const off=(Date.now()/40)%(tw+40);fxTextW(k,e,t,b.x-off,b.y+fh/2,col);fxTextW(k,e,t,b.x-off+tw+40,b.y+fh/2,col)}
      else fxTextW(k,e,t,b.x,b.y+fh/2,col);k.restore();if(mq)b.w=e.w}
    else if(e.type==2){const mute=S&&S.mute;let t=mute?'MUTE':(S?(+S.vol).toFixed(1):'-23.5');const fh=mute?lFont(k,2,2*Math.max(1,e.size)):lFont(k,e.font,e.size);
      const tw=k.measureText(t).width,dbw=(!mute&&(e.flags&1))?24:0;b=lBox(e,tw,fh);if(e.fx==3)fxBoxW(k,e,b.x,b.y,tw+dbw,fh);  // Kasten ab der Zahl, "dB" rechts daneben
      fxTextW(k,e,t,b.x,b.y+fh/2,c565(mute?e.c2:e.c1));
      if(dbw){lFont(k,1,1);k.fillStyle='#d3d3d3';k.fillText('dB',b.x+tw+4,b.y+fh-7);b.w+=28}}
    else if(e.type==3){const w=Math.max(10,e.w),h=Math.max(8,e.h),ml=mList(e),n=ml.length;let grp=0;for(let j=1;j<n;j++)if(ml[j].o!=ml[j-1].o)grp++;
      const bw=n?Math.max(3,Math.min(12,Math.floor((w-2*(n-1)-grp*4)/n))):0;let x=e.x+w-(bw*n+2*(n-1)+grp*4);
      const yOf=db=>e.y+h-Math.max(0,Math.min(1,(db+48)/48))*h,yY=yOf(-12),yR=yOf(-3);
      ml.forEach((mm,j)=>{if(j&&mm.o!=ml[j-1].o)x+=4;const[lv,hd]=mLevel(mm.c);k.fillStyle='#181c20';k.fillRect(x,e.y,bw,h);const top=yOf(lv),bot=e.y+h;
        if(top<bot){if(bot>yY){k.fillStyle='#00fc40';k.fillRect(x,Math.max(top,yY),bw,bot-Math.max(top,yY))}if(top<yY){k.fillStyle='#ffd400';k.fillRect(x,Math.max(top,yR),bw,yY-Math.max(top,yR))}
          if(top<yR){k.fillStyle='#ff1410';k.fillRect(x,top,bw,yR-top)}}
        if(hd>-47){k.fillStyle=hd>-.1?'#ff1410':'#fff';k.fillRect(x,yOf(hd),bw,2)}
        if(mm.o&&S&&S.gr){const g=S.gr[mm.c-(S.nIn||2)]||0;if(g>.2){k.fillStyle='#ffa500';k.fillRect(x,e.y,bw,Math.max(2,Math.min(g,24)/48*h))}}
        if(S&&S.clipCh&&(S.clipCh>>>mm.c)&1){k.strokeStyle='#ff1410';k.lineWidth=1;k.strokeRect(x-.5,e.y-.5,bw+1,h+1)}
        if(e.flags&1){lFont(k,0,1);k.fillStyle=mm.o?c565(e.c1):'#d3d3d3';k.textAlign='center';k.fillText(mm.l||'',x+bw/2,e.y+h+7);k.textAlign='left'}x+=bw+2});
      b={x:e.x,y:e.y,w:w,h:h+((e.flags&1)?11:0)}}
    else if(e.type==4){const w=e.w,h=e.h,f=S?Math.max(0,Math.min(1,(Math.max(-60,S.vol)+60)/60)):.6;const r=Math.min(4,h/2);
      k.strokeStyle=c565(e.c2);k.lineWidth=1;k.beginPath();k.roundRect(e.x+.5,e.y+.5,w-1,h-1,r);k.stroke();
      k.fillStyle=S&&S.mute?'#424242':(e.flags&1)?lGrad(k,e.x,w):c565(e.c1);k.beginPath();k.roundRect(e.x,e.y,w*f,h,r);k.fill();b={x:e.x,y:e.y,w:w,h:h}}
    else if(e.type==5){const r=Math.max(1,e.size),st=r*3,p=S?S.preset-1:1,used=S?S.presets.map(q=>q.n-1):[0,1,2];
      for(let j=0;j<10;j++){const x=e.x+j*st;k.beginPath();if(j===p){k.arc(x,e.y,r,0,7);k.fillStyle=c565(e.c1);k.fill()}else{k.arc(x,e.y,used.includes(j)?r:Math.max(1,r/2),0,7);k.strokeStyle=used.includes(j)?c565(e.c2):'#424242';k.lineWidth=1;k.stroke()}}
      b={x:e.x-r,y:e.y-r,w:9*st+2*r,h:2*r}}
    else if(e.type==6){const s=Math.max(4,e.size),on=S&&S.radio&&S.radio.on;k.fillStyle=on?(S.radio.err?'#ffa500':c565(e.c1)):c565(e.c2);
      if(on){k.beginPath();k.moveTo(e.x,e.y-s/2);k.lineTo(e.x,e.y+s/2);k.lineTo(e.x+s*.9,e.y);k.fill()}else{const q=s*.8;k.fillRect(e.x+1,e.y-q/2,q,q)}b={x:e.x,y:e.y-s/2,w:s,h:s}}
    else if(e.type==7){k.beginPath();k.roundRect(e.x+((e.flags&1)?0:.5),e.y+((e.flags&1)?0:.5),Math.max(1,e.w),Math.max(1,e.h),e.size);if(e.flags&1){k.fillStyle=c565(e.c1);k.fill()}else{k.strokeStyle=c565(e.c1);k.lineWidth=1;k.stroke()}
      b={x:e.x,y:e.y,w:Math.max(1,e.w),h:Math.max(1,e.h)}}
    else if(e.type==8){k.strokeStyle=c565(e.c1);k.lineWidth=Math.max(1,e.size);k.beginPath();k.moveTo(e.x,e.y);k.lineTo(e.x+e.w,e.y+e.h);k.stroke();
      b={x:Math.min(e.x,e.x+e.w),y:Math.min(e.y,e.y+e.h)-3,w:Math.abs(e.w)||2,h:Math.abs(e.h)+6}}
    else if(e.type==10){const w=Math.max(20,e.w),h=Math.max(10,e.h),sp=rtaSpec(e.text),d=rtaGet(sp.tap,sp.ch),nb=d?d.valid||37:31,bw=w/nb;
      for(let j=0;j<nb;j++){let a,p;if(d){a=d.avg[j];p=d.pk[j]}else if(ed){a=-30-18*Math.abs(Math.sin(j*.45))-j*.6;p=a+6}else{a=-72;p=-72}
        const fa=Math.max(0,Math.min(1,(a+72)/72)),fp=Math.max(0,Math.min(1,(p+72)/72)),x0=e.x+Math.floor(j*bw),x1=e.x+Math.floor((j+1)*bw)-1,ww=Math.max(1,x1-x0+1);
        k.fillStyle=c565(e.c1);if(fa>0)k.fillRect(x0,e.y+h-fa*h,ww,fa*h);if((e.flags&1)&&fp>0){k.fillStyle=c565(e.c2);k.fillRect(x0,e.y+h-fp*h,ww,1)}}
      b={x:e.x,y:e.y,w:w,h:h}}
    else if(e.type==11){b=wifiDraw(k,e)}
    else if(e.type==13){const w=Math.max(6,e.w),h=Math.max(8,e.h);
      if(ed){k.strokeStyle='#3a4048';k.setLineDash([3,3]);k.strokeRect(e.x+.5,e.y+.5,w-1,h-1);k.setLineDash([])}
      rnRender(k,e.x,e.y,w,h,e.size||1,{seed:(0xC0FFEE+i*7919)>>>0,dens:Math.max(1,Math.min(100,e.c2&255)),spd:Math.max(25,Math.min(400,(e.c2>>8)*5)),dur:0},
        Date.now()&0x3FFFFFFF,c565(e.c1),e.text,rnRev(c.id+':'+i,e.text),(e.flags&1)?rnBeatGain():1);b={x:e.x,y:e.y,w:w,h:h}}
    else if(e.type==12){const r=stRowFor(e,ed),im=r&&lImg(r.file);if(im&&im.complete&&im.naturalWidth){const fr=r.frames||1,fw=im.naturalWidth/fr,h=im.naturalHeight,n=fr>1?Math.floor(Date.now()*Math.max(1,e.size)/1000)%fr:0;
        k.drawImage(im,n*fw,0,fw,h,e.x,e.y,fw,h);b={x:e.x,y:e.y,w:fw,h:h}}
      else{b={x:e.x,y:e.y,w:32,h:32};if(ed){k.strokeStyle='#7a828a';k.setLineDash([3,3]);k.strokeRect(e.x+.5,e.y+.5,32,32);k.setLineDash([]);lFont(k,0,1);k.fillStyle='#7a828a';k.fillText(e.rows&&e.rows.length?'kein Bild':'Tabelle',e.x+2,e.y+16)}}}
    else if(e.type==9){const im=lImg(e.text);let w=e.w,h=e.h;if(im&&im.complete&&im.naturalWidth){if(w<=0||h<=0){w=im.naturalWidth;h=im.naturalHeight}k.drawImage(im,e.x,e.y,w,h)}
      else{w=w>0?w:60;h=h>0?h:40;if(ed){k.strokeStyle='#7a828a';k.setLineDash([3,3]);k.strokeRect(e.x+.5,e.y+.5,w,h);k.setLineDash([]);lFont(k,0,1);k.fillStyle='#7a828a';k.fillText(e.text||'Bild wählen',e.x+3,e.y+8)}}b={x:e.x,y:e.y,w:w,h:h}}
    k.globalAlpha=1;boxes[i]=b});
  // Clip-Warnung wie am Geraet: roter Rand blinkt
  if(!ed&&S&&S.clip&&Math.floor(Date.now()/150)%2==0){k.strokeStyle='#ff1410';k.lineWidth=3;k.strokeRect(1.5,1.5,317,167)}
  return boxes}
function lDraw(){
  const c=$('lcv');if(!c||!LY)return;lBoxes=lRender(c,LY,true);const k=c.getContext('2d');
  const sb=lBoxes[lSel];if(sb){k.strokeStyle='#00bfff';k.lineWidth=1/SC*2;k.setLineDash([4/SC*2,3/SC*2]);k.strokeRect(sb.x-1,sb.y-1,sb.w+2,sb.h+2);k.setLineDash([]);
    if(lResizable(LY.el[lSel])){k.fillStyle='#00bfff';k.fillRect(sb.x+sb.w-2,sb.y+sb.h-2,5,5)}}}
function lResizable(e){return e&&[1,3,4,7,8,9,10,11,13].includes(e.type)}
function lImg(n){if(!n)return null;if(!lImgCache[n]){const im=new Image();im.onload=()=>lDraw();im.src='/api/img?n='+encodeURIComponent(n);lImgCache[n]=im}return lImgCache[n]}
// ---- Liste und Eigenschaften ----
function lList(){const el=$('lelist');el.innerHTML='';LY.el.forEach((e,i)=>{const r=document.createElement('div');r.className='lrow'+(i===lSel?' sel':'');
  r.innerHTML='<span class="bn">'+(i+1)+'</span><span class="lt"><b>'+LT[e.type]+'</b> <small>'+esc(e.type==1||e.type==9||e.type==3||e.type==13?e.text:e.type==12?(STSRC[e.text]||['?'])[0]+' · '+(e.rows||[]).length+' Zeilen':'')+'</small></span><button data-a="up" title="nach hinten">▲</button><button data-a="dn" title="nach vorne">▼</button><button data-a="cp" title="kopieren">⧉</button><button data-a="rm" title="löschen">✕</button>';
  r.onclick=ev=>{const a=ev.target.dataset.a;if(a==='up'&&i>0){[LY.el[i-1],LY.el[i]]=[LY.el[i],LY.el[i-1]];lSel=i-1}else if(a==='dn'&&i<LY.el.length-1){[LY.el[i+1],LY.el[i]]=[LY.el[i],LY.el[i+1]];lSel=i+1}
    else if(a==='cp'){const c=Object.assign({},e,{x:e.x+6,y:e.y+6});LY.el.splice(i+1,0,c);lSel=i+1}else if(a==='rm'){LY.el.splice(i,1);lSel=-1}else lSel=i;lChanged(true)};el.appendChild(r)})}
function lField(lbl,html){return'<label class="lf"><span>'+lbl+'</span>'+html+'</label>'}
function lNum(k,lbl,mn,mx){const e=LY.el[lSel];return lField(lbl,'<input type="number" data-p="'+k+'" min="'+mn+'" max="'+mx+'" value="'+e[k]+'">')}
function lSelF(k,lbl,opts){const e=LY.el[lSel];return lField(lbl,'<select data-p="'+k+'">'+opts.map(o=>'<option value="'+o[0]+'"'+(+e[k]===o[0]?' selected':'')+'>'+o[1]+'</option>').join('')+'</select>')}
function lCol(k,lbl){const e=LY.el[lSel];return lField(lbl,'<input type="color" data-p="'+k+'" value="'+c565(e[k])+'">')}
function lFlag(bit,lbl){const e=LY.el[lSel];return'<label class="lck"><input type="checkbox" data-f="'+bit+'"'+((e.flags&bit)?' checked':'')+'> '+lbl+'</label>'}
function lProps(){const p=$('lprops');const e=LY.el[lSel];if(!e){p.innerHTML='<div class="hint">Kein Element gewählt. Auf ein Element in der Vorschau klicken oder unten eins hinzufügen.</div>';return}
  const fonts=LF.map((f,i)=>[i,f[0]]),conds=[[0,'immer'],[1,'nur wenn Radio an'],[2,'nur wenn Radio aus']];
  let h='<div class="lph"><b>'+LT[e.type]+'</b></div><div class="lpg">'+lNum('x','X',-400,720)+lNum('y','Y',-400,570);
  if(e.type==1)h+=lSelF('font','Schrift',fonts)+lNum('size','Größe ×',1,4)+lSelF('datum','Ausrichtung',LD)+lCol('c1','Farbe')+lNum('w','Breite (Lauftext)',0,640)+lCol('c2','Hintergrund');
  if(e.type==2)h+=lSelF('font','Schrift',fonts)+lNum('size','Größe ×',1,4)+lSelF('datum','Ausrichtung',LD)+lCol('c1','Farbe')+lCol('c2','Farbe MUTE');
  if(e.type==3)h+=lNum('w','Breite',10,320)+lNum('h','Höhe',8,170)+lCol('c1','Beschriftung');
  if(e.type==4)h+=lNum('w','Breite',4,320)+lNum('h','Höhe',2,60)+lCol('c1','Farbe')+lCol('c2','Rahmen');
  if(e.type==5)h+=lNum('size','Radius',1,12)+lCol('c1','aktiv')+lCol('c2','belegt');
  if(e.type==6)h+=lNum('size','Größe',4,60)+lCol('c1','Farbe an')+lCol('c2','Farbe aus');
  if(e.type==7)h+=lNum('w','Breite',1,320)+lNum('h','Höhe',1,170)+lNum('size','Eckenradius',0,60)+lCol('c1','Farbe');
  if(e.type==8)h+=lNum('w','Länge X',-320,320)+lNum('h','Länge Y',-170,170)+lNum('size','Stärke',1,12)+lCol('c1','Farbe');
  if(e.type==10){const[nIn,nOut]=mCounts(),opts=[];for(let x=1;x<=nIn;x++)opts.push(['i'+x,'Eingang '+x+chLbl(x-1)]);for(let x=1;x<=nOut;x++)opts.push(['o'+x,'Ausgang '+x+chLbl(nIn+x-1)]);
    h+=lField('Kanal','<select data-p="text">'+opts.map(o=>'<option value="'+o[0]+'"'+(o[0]===(e.text||'i1')?' selected':'')+'>'+esc(o[1])+'</option>').join('')+'</select>')+lNum('w','Breite',20,320)+lNum('h','Höhe',10,170)+lCol('c1','Balken')+lCol('c2','Spitzen')}
  if(e.type==13)h+=lNum('w','Breite',6,320)+lNum('h','Höhe',8,170)+lSelF('size','Zeichengröße',[[1,'klein'],[2,'mittel'],[3,'groß']])+lCol('c1','Farbe')
    +lField('Tempo %','<input type="number" data-rn="spd" min="25" max="400" step="5" value="'+((e.c2>>8)*5)+'">')+lField('Dichte %','<input type="number" data-rn="dens" min="1" max="100" value="'+(e.c2&255)+'">');
  if(e.type==11)h+=lNum('w','Breite',8,120)+lNum('h','Höhe',6,100)+lCol('c1','Farbe aktiv')+lCol('c2','Farbe inaktiv');
  if(e.type==9)h+=lField('Bild','<select data-p="text">'+['<option value="">– wählen –</option>'].concat(lImgs.map(m=>'<option'+(m.n===e.text?' selected':'')+'>'+esc(m.n)+'</option>')).join('')+'</select>')+lNum('w','Breite (0 = Original)',0,320)+lNum('h','Höhe (0 = Original)',0,240);
  h+=lSelF('cond','Anzeigen',conds)+'</div>';
  h+='<div class="lpg" style="margin-top:8px">'+lSelF('fx','Kontrast',[[0,'kein'],[1,'Schatten'],[2,'Schein'],[3,'Hinterlegung']])+lNum('fxs','Stärke',1,3)+lCol('fxc','Effektfarbe')+'</div>';
  if(e.type==1)h+=lField('Text','<input type="text" data-p="text" maxlength="47" value="'+esc(e.text)+'" style="width:100%">')+'<div class="chips lchips">'+LPH.map(x=>'<button data-ph="'+x+'">{'+x+'}</button>').join('')+'</div>'+lFlag(1,'Lauftext, wenn breiter als „Breite“')+lFlag(2,'Hintergrund zeichnen')+lFlag(4,'Farbe folgt Radio (cyan / orange bei Fehler)');
  if(e.type==2)h+=lFlag(1,'„dB“ anzeigen');
  if(e.type==3)h+=lFlag(1,'Beschriftung')+lMeterPick(e);
  if(e.type==4)h+=lFlag(1,'Farbverlauf (sonst Farbe)')+lFlag(2,'Nacht-Limit markieren');
  if(e.type==7)h+=lFlag(1,'gefüllt');
  if(e.type==11)h+=lFlag(1,'Balken statt Fächer')+lFlag(2,'dBm-Wert daneben')+lFlag(4,'Farbe nach Stärke (grün / gelb / rot)');
  if(e.type==12)h+=stProps(e);
  if(e.type==13)h+=lField('Text (optional)','<input type="text" data-p="text" maxlength="47" value="'+esc(e.text)+'" style="width:100%">')+lFlag(1,'musikgesteuert (Helligkeit folgt dem Pegel)')+'<div class="hint">Der Text erscheint in der Mitte, sobald der Regen die Spalten durchlaufen hat. Für Vollbild, Bildschirmschoner und den Start auf allen Geräten: Karte „Matrix-Regen“.</div>';
  if(e.type==10)h+=lFlag(1,'Spitzen anzeigen')+'<div class="hint">Die DSPi misst das Spektrum nur, solange ein Spektrum-Element angezeigt wird. Alle Spektren eines Layouts sollten an Eingängen oder alle an Ausgängen liegen.</div>';
  p.innerHTML=h;
  if(e.type==12)stBind(p,e);
  p.querySelectorAll('[data-rn]').forEach(inp=>inp.oninput=inp.onchange=()=>{const sp=+p.querySelector('[data-rn="spd"]').value||100,de=+p.querySelector('[data-rn="dens"]').value||60;
    e.c2=(Math.max(5,Math.min(80,Math.round(sp/5)))<<8)|Math.max(1,Math.min(100,de));lChanged()});
  p.querySelectorAll('[data-p]').forEach(inp=>{const k=inp.dataset.p;inp.oninput=inp.onchange=()=>{let v=inp.value;
    if(inp.type==='color')v=h565(v);else if(k!=='text')v=parseInt(v)||0;e[k]=v;if(k==='text'&&e.type==9){e.w=0;e.h=0}
    if(k==='text')lList();lChanged()}});  // Eigenschaften nicht neu aufbauen, sonst verliert das Textfeld den Cursor
  p.querySelectorAll('[data-f]').forEach(cb=>cb.onchange=()=>{const b=+cb.dataset.f;e.flags=cb.checked?(e.flags|b):(e.flags&~b);lChanged()});
  p.querySelectorAll('[data-mc],[data-ml]').forEach(x=>x.oninput=x.onchange=()=>{e.text=lMeterSpec(p);const w=p.querySelector('.lmc .w');if(w)w.textContent=e.text.length>47?'Zu viele Beschriftungen – Auswahl wird gekürzt.':'';lList();lChanged()});
  p.querySelectorAll('[data-ph]').forEach(b=>b.onclick=()=>{const t=p.querySelector('[data-p="text"]');e.text=(e.text+'{'+b.dataset.ph+'}').slice(0,47);t.value=e.text;lList();lChanged();t.focus()})}
// Kanalauswahl der Pegelanzeige: Haekchen + optionale Beschriftung je Kanal
function lMeterParse(t){const m={};(t||'').trim().split(/[\s,;]+/).forEach(tok=>{const r=/^([io])(\d+)(?:-(\d+))?(?::(\S+))?$/i.exec(tok);if(!r)return;const a=+r[2],b=r[3]?+r[3]:a;
  for(let x=a;x<=b;x++)m[r[1].toLowerCase()+x]=r[4]&&a===b?r[4].slice(0,3):''});return m}
function lMeterPick(e){const[nIn,nOut]=mCounts(),sel=lMeterParse(e.text);
  const row=(k,o,x)=>'<label><input type="checkbox" data-mc="'+k+'"'+(k in sel?' checked':'')+'>'+(o?'A':'E')+x+' <input type="text" data-ml="'+k+'" maxlength="3" placeholder="'+mDefLabel(o,x)+'" value="'+esc(sel[k]||'')+'"></label>';
  let h='<div class="lmc"><b>Kanäle</b> <small class="src">nichts angehakt = automatisch (L/R + aktive Ausgänge)</small><div class="g">';
  for(let x=1;x<=nIn;x++)h+=row('i'+x,0,x);h+='</div><div class="g">';for(let x=1;x<=nOut;x++)h+=row('o'+x,1,x);return h+'</div><div class="w"></div></div>'}
function lMeterSpec(p){const it=[];p.querySelectorAll('[data-mc]').forEach(cb=>{if(!cb.checked)return;const k=cb.dataset.mc,l=p.querySelector('[data-ml="'+k+'"]').value.replace(/[\s,;|:]/g,'').slice(0,3);it.push({t:k[0],n:+k.slice(1),l:l})});
  const out=[];for(let i=0;i<it.length;i++){const a=it[i];if(a.l){out.push(a.t+a.n+':'+a.l);continue}let j=i;while(j+1<it.length&&!it[j+1].l&&it[j+1].t===a.t&&it[j+1].n===it[j].n+1)j++;
    out.push(j>i?a.t+a.n+'-'+it[j].n:a.t+a.n);i=j}return out.join(' ')}
function lSyncProps(){const e=LY.el[lSel];if(!e)return;$('lprops').querySelectorAll('[data-p]').forEach(inp=>{if(inp.type==='number'&&document.activeElement!==inp)inp.value=e[inp.dataset.p]})}
let lLiveT=0,lLiveH=0;
function lChanged(full){if(full){lList();lProps()}else lSyncProps();lDraw();if($('llive').checked)lLive()}
function lLive(){const go=()=>{lLiveT=Date.now();fetch('/api/layout/preview',{method:'POST',body:new URLSearchParams({l:lSer(LY)})}).catch(()=>{})};
  clearTimeout(lLiveH);if(Date.now()-lLiveT>200)go();else lLiveH=setTimeout(go,210)}
function lEndLive(){try{navigator.sendBeacon('/api/layout/preview',new URLSearchParams({end:'1'}))}catch(e){}}
function lMsg(t,err){$('lmsg').style.color=err?'var(--red)':'';$('lmsg').textContent=t}
function lLoad(slot){lSlot=slot;return fetch('/api/layout?slot='+slot).then(r=>r.text()).then(t=>{LY=lParse(t);lSel=-1;$('lname').value=LY.name;$('lbg').value=c565(LY.bg);lChanged(true);lMsg(slot?'':'Standardlayout geladen – zum Speichern einen Speicherplatz 1–4 wählen.')}).catch(()=>lMsg('Laden fehlgeschlagen',1))}
function lSlots(c){const L=c.layout;if(!L)return;$('lnofat').style.display=L.fat?'none':'block';const s=$('lslot'),k=JSON.stringify(L.slots)+L.active;if(s.dataset.k===k)return;s.dataset.k=k;
  const cur=s.value;s.innerHTML=L.slots.map(x=>'<option value="'+x.n+'">'+(x.n?x.n+': ':'')+esc(x.name)+(x.n===L.active?'  (aktiv)':'')+'</option>').join('');s.value=cur!==''?cur:String(L.active);
  if(!LY&&$('laycard').open)lLoad(+s.value)}
function lImgList(){return fetch('/api/imgs').then(r=>r.json()).then(j=>{lImgs=j.imgs||[];const el=$('limgs');el.innerHTML=lImgs.length?'':'<div class="hint" style="margin:0">Noch keine Bilder.</div>';
  lImgs.forEach(m=>{const b=document.createElement('span');b.className='limg';b.innerHTML='<img src="/api/img?n='+encodeURIComponent(m.n)+'"><small>'+esc(m.n)+'<br>'+m.w+'×'+m.h+'</small><button data-a="use" title="als Element einfügen">+</button><button data-a="rm" title="löschen">✕</button>';
    b.onclick=ev=>{const a=ev.target.dataset.a;if(a==='use'){LY.el.push({type:9,x:0,y:0,w:0,h:0,font:0,size:1,datum:0,cond:0,flags:0,c1:0xFFFF,c2:0,text:m.n,fx:0,fxs:1,fxc:0,rows:[]});lSel=LY.el.length-1;lChanged(true)}
      else if(a==='rm'&&confirm('Bild '+m.n+' löschen?'))fetch('/api/imgdel',{method:'POST',body:new URLSearchParams({n:m.n})}).then(()=>{delete lImgCache[m.n];lImgList()})};el.appendChild(b)});if(lSel>=0)lProps()}).catch(()=>{})}
const LNEW={13:{w:120,h:60,size:1,c1:0x07E8,c2:(20<<8)|60,text:'',flags:0},11:{w:22,h:16,c1:0xFFFF,c2:0x4208,flags:0},12:{w:0,h:0,font:0,size:4,text:'wifi'},10:{w:120,h:40,c1:0x05FF,c2:0xFFFF,flags:1,text:'i1'},1:{w:0,h:0,font:1,size:1,datum:0,c1:0xFFFF,c2:0x18E3,text:'Text'},2:{font:3,size:1,datum:5,c1:0xFFFF,c2:0xF800,flags:1},3:{w:90,h:60,c1:0x05FF,flags:1},4:{w:300,h:12,c1:0x05FF,c2:0x4208,flags:3},
  5:{size:4,c1:0x05FF,c2:0xD69A},6:{size:10,c1:0x05FF,c2:0x4208},7:{w:120,h:50,size:6,c1:0x18E3,flags:1},8:{w:300,h:0,size:1,c1:0x4208},9:{w:0,h:0,text:''}};
$('ladd').onclick=()=>{if(!LY)return;const t=+$('laddtype').value;LY.el.push(Object.assign({type:t,x:20,y:20,w:0,h:0,font:1,size:1,datum:0,cond:0,flags:0,c1:0xFFFF,c2:0,text:'',fx:0,fxs:1,fxc:0,rows:[]},JSON.parse(JSON.stringify(LNEW[t]||{}))));lSel=LY.el.length-1;lChanged(true)};
$('lbg').oninput=()=>{if(!LY)return;LY.bg=h565($('lbg').value);lChanged()};
$('lname').oninput=()=>{if(LY)LY.name=$('lname').value};
$('lslot').onchange=()=>lLoad(+$('lslot').value);
$('llive').onchange=()=>{if($('llive').checked)lLive();else lEndLive()};
$('lsave').onclick=()=>{if(!LY)return;let slot=lSlot;if(!slot){const fr=C&&C.layout?C.layout.slots.find(x=>x.n&&!x.used):null;const a=prompt('In welchem Speicherplatz speichern (1–4)?',fr?fr.n:1);slot=parseInt(a);if(!(slot>=1&&slot<=4))return}
  LY.name=$('lname').value||('Layout '+slot);if(!lSlot&&LY.name==='Standard'){LY.name='Layout '+slot;$('lname').value=LY.name}fetch('/api/layout/save',{method:'POST',body:new URLSearchParams({slot:slot,l:lSer(LY)})}).then(r=>r.text().then(t=>({ok:r.ok,t}))).then(x=>{lMsg(x.ok?'In Speicherplatz '+slot+' '+x.t+'.':x.t,!x.ok);if(x.ok){lSlot=slot;$('lslot').dataset.k='';liveKey='';loadConfig().then(()=>{$('lslot').value=String(slot)})}})};
$('lact').onclick=()=>cmd('layout='+lSlot).then(()=>{lMsg('Aktiviert.');$('lslot').dataset.k='';liveKey='';loadConfig()});
$('ldel').onclick=()=>{if(!lSlot){lMsg('Das Standardlayout kann nicht gelöscht werden.',1);return}if(!confirm('Layout '+lSlot+' löschen?'))return;
  fetch('/api/layout/delete',{method:'POST',body:new URLSearchParams({slot:lSlot})}).then(()=>{$('lslot').dataset.k='';loadConfig().then(()=>lLoad(lSlot))})};
// ---- Export / Import: eine Datei mit Layout-Text(en) und allen benutzten Bildern (als data:-URL) ----
function lUsedImgs(L){const n=new Set();L.el.forEach(e=>{if(e.type==9&&e.text)n.add(e.text);(e.rows||[]).forEach(r=>{if(r.file)n.add(r.file)})});return[...n]}
function blobUrl(b){return new Promise((ok,no)=>{const r=new FileReader();r.onload=()=>ok(r.result);r.onerror=no;r.readAsDataURL(b)})}
function imgData(n){return fetch('/api/img?n='+encodeURIComponent(n)).then(r=>r.ok?r.blob():null).then(b=>b?blobUrl(b):null)}
function lDownload(obj,name){const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([JSON.stringify(obj)],{type:'application/json'}));a.download=name.replace(/[^\wäöüÄÖÜß -]+/g,'_')+'.dspi-layout';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),5000)}
async function lPack(list){const imgs={},miss=[];for(const L of list.map(x=>lParse(x.text)))for(const n of lUsedImgs(L))if(!(n in imgs)){const d=await imgData(n);if(d)imgs[n]=d;else miss.push(n)}
  return{obj:{format:'dspi-layout',v:1,fw:C&&C.status&&C.status.bt||'',date:new Date().toISOString(),layouts:list,images:imgs},miss}}
$('lexp').onclick=async()=>{if(!LY)return;lMsg('Exportiere …');LY.name=$('lname').value||LY.name;
  const p=await lPack([{name:LY.name,slot:null,text:lSer(LY)}]);lDownload(p.obj,LY.name||'Layout');lMsg('Exportiert'+(p.miss.length?' – fehlende Bilder: '+p.miss.join(', '):'')+'.',p.miss.length>0)};
$('lbak').onclick=async()=>{const sl=(C&&C.layout&&C.layout.slots||[]).filter(x=>x.used&&x.n>=1);   /* Platz 0 = festes Standardlayout */if(!sl.length){lMsg('Keine gespeicherten Layouts.',1);return}lMsg('Sichere '+sl.length+' Layouts …');
  const list=[];for(const x of sl){const t=await fetch('/api/layout?slot='+x.n).then(r=>r.text());list.push({name:x.name||('Layout '+x.n),slot:x.n,text:t})}
  const p=await lPack(list);lDownload(p.obj,'DSPi-Layouts '+new Date().toISOString().slice(0,10));lMsg(list.length+' Layouts gesichert'+(p.miss.length?' – fehlende Bilder: '+p.miss.join(', '):'')+'.',p.miss.length>0)};
$('limp').onclick=()=>$('limpf').click();
async function lUploadImg(n,url){const b=await fetch(url).then(r=>r.blob()),fd=new FormData();fd.append('file',b,n);const r=await fetch('/api/img',{method:'POST',body:fd});delete lImgCache[n];if(!r.ok)throw new Error(n+': '+await r.text())}
function lRename(text,from,to){return text.split('\n').map(l=>{const f=l.split('|');if(l.startsWith('E|9|')&&f[13]===from){f[13]=to;return f.join('|')}if(l.startsWith('R|')&&f.slice(3).join('|')===from)return f.slice(0,3).join('|')+'|'+to;return l}).join('\n')}
$('limpf').onchange=async()=>{const file=$('limpf').files[0];$('limpf').value='';if(!file)return;let d;
  const raw=await file.text();
  try{d=JSON.parse(raw)}catch(e){   // alter Export (nur Layout-Text, ohne Bilder)
    if(/^(N|G|E)\|/m.test(raw))d={format:'dspi-layout',layouts:[{name:null,slot:null,text:raw}],images:{}};else{lMsg('Keine gültige Layout-Datei.',1);return}}
  if(d.format!=='dspi-layout'||!Array.isArray(d.layouts)||!d.layouts.length){lMsg('Keine DSPi-Layout-Datei.',1);return}
  const backup=d.layouts.length>1||d.layouts[0].slot;
  if(backup&&!confirm('Sicherung mit '+d.layouts.length+' Layouts'+(d.date?' vom '+d.date.slice(0,10):'')+' einspielen? Die Speicherplätze '+d.layouts.map(x=>x.slot).filter(Boolean).join(', ')+' werden überschrieben.'))return;
  try{await lImgList();const have=new Set(lImgs.map(m=>m.n));let up=0,ren=0;
    for(const[n,url]of Object.entries(d.images||{})){let name=n;
      if(have.has(n)){const cur=await imgData(n);if(cur===url)continue;
        if(!confirm('Ein Bild „'+n+'“ gibt es schon mit anderem Inhalt.\nOK = überschreiben, Abbrechen = importiertes Bild umbenennen.')){let k=2,same=false;const base=n.replace(/\.png$/i,'').slice(0,24);
          for(;;){name=base+'_'+k+++'.png';if(!have.has(name))break;if(await imgData(name)===url){same=true;break}}   // gleiche Kopie schon da -> weiterverwenden
          d.layouts.forEach(L=>L.text=lRename(L.text,n,name));ren++;if(same)continue}}
      lMsg('Lade Bild '+name+' …');await lUploadImg(name,url);have.add(name);up++}
    const unknown=d.layouts.reduce((c,L)=>c+L.text.split('\n').filter(l=>l.startsWith('E|')&&!(+l.split('|')[1] in LT)).length,0);
    const note=(up?up+(up==1?' Bild':' Bilder')+' hochgeladen. ':'')+(ren?ren+(ren==1?' Bild':' Bilder')+' umbenannt (Name war schon mit anderem Inhalt belegt). ':'')+(unknown?unknown+' Elemente kennt diese Firmware nicht (neuere Version?) – sie fallen beim Speichern weg. ':'');
    if(backup){for(const L of d.layouts){const slot=+L.slot;if(!(slot>=1&&slot<=4))continue;const P=lParse(L.text);P.name=L.name||('Layout '+slot);const t=lSer(P);
        const r=await fetch('/api/layout/save',{method:'POST',body:new URLSearchParams({slot:slot,l:t})});if(!r.ok)throw new Error('Platz '+slot+': '+await r.text())}
      $('lslot').dataset.k='';liveKey='';await loadConfig();await lLoad(lSlot||1);lImgList();lMsg('Sicherung eingespielt. '+note,unknown>0)}
    else{LY=lParse(d.layouts[0].text);if(d.layouts[0].name)LY.name=d.layouts[0].name;lSlot=0;lSel=-1;$('lname').value=LY.name;$('lbg').value=c565(LY.bg);lChanged(true);lImgList();
      lMsg('„'+LY.name+'“ importiert – noch nicht gespeichert. Mit „Speichern & aktivieren“ in einen Speicherplatz übernehmen. '+note,unknown>0)}}
  catch(e){lMsg('Import abgebrochen: '+e.message,1)}};
$('lstd').onclick=()=>{fetch('/api/layout?slot=0').then(r=>r.text()).then(t=>{const nm=LY?LY.name:'Layout';LY=lParse(t);LY.name=nm;lSel=-1;lChanged(true);lMsg('Standardelemente übernommen (noch nicht gespeichert).')})};
$('lup').onclick=()=>{const f=$('lfile').files[0];if(!f){lMsg('Bitte zuerst ein Bild auswählen.',1);return}
  createImageBitmap(f).then(bm=>{let w=bm.width,h=bm.height;if($('lfit').checked){const s=Math.min(1,320/w,170/h);w=Math.round(w*s);h=Math.round(h*s)}else{w=Math.min(w,320);h=Math.min(h,240)}
    const cv=document.createElement('canvas');cv.width=w;cv.height=h;cv.getContext('2d').drawImage(bm,0,0,w,h);
    cv.toBlob(b=>{const n=f.name.replace(/\.[^.]+$/,'').replace(/[^\w-]+/g,'_').slice(0,28)+'.png';const fd=new FormData();fd.append('file',b,n);lMsg('Lade hoch …');
      fetch('/api/img',{method:'POST',body:fd}).then(r=>r.text().then(t=>({ok:r.ok,t}))).then(x=>{lMsg(x.ok?n+' hochgeladen ('+w+'×'+h+').':x.t,!x.ok);delete lImgCache[n];lImgList();$('lfile').value=''})},'image/png')}).catch(()=>lMsg('Bild konnte nicht gelesen werden.',1))};
$('lph').innerHTML=LPH.map(x=>'<code>{'+x+'}</code>').join(' ');
$('laycard').addEventListener('toggle',()=>{if($('laycard').open){if(!LY)lLoad(+($('lslot').value||0));lImgList()}else lEndLive()});
window.addEventListener('pagehide',lEndLive);
(function(){const c=$('lcv');const pos=ev=>{const r=c.getBoundingClientRect();return[(ev.clientX-r.left)*320/r.width,(ev.clientY-r.top)*170/r.height]};
  c.addEventListener('pointerdown',ev=>{if(!LY)return;const[x,y]=pos(ev);let hit=-1,rs=false;const sb=lBoxes[lSel];
    if(sb&&lResizable(LY.el[lSel])&&Math.abs(x-(sb.x+sb.w))<6&&Math.abs(y-(sb.y+sb.h))<6){hit=lSel;rs=true}
    else for(let i=LY.el.length-1;i>=0;i--){const b=lBoxes[i];if(b&&x>=b.x-2&&x<=b.x+b.w+2&&y>=b.y-2&&y<=b.y+b.h+2){hit=i;break}}
    if(hit!==lSel){lSel=hit;lList();lProps()}if(hit<0){lDraw();return}const e=LY.el[hit];
    lDrag={i:hit,rs:rs,x0:x,y0:y,ex:e.x,ey:e.y,ew:e.w>0||e.type==8?e.w:(lBoxes[hit]?Math.round(lBoxes[hit].w):0),eh:e.h>0||e.type==8?e.h:(lBoxes[hit]?Math.round(lBoxes[hit].h):0)};c.setPointerCapture(ev.pointerId);c.focus();ev.preventDefault();lDraw()});
  c.addEventListener('pointermove',ev=>{if(!lDrag)return;const[x,y]=pos(ev),e=LY.el[lDrag.i],dx=Math.round(x-lDrag.x0),dy=Math.round(y-lDrag.y0);
    if(lDrag.rs){e.w=lDrag.ew+dx;if(e.type!==8)e.w=Math.max(e.type==1?0:2,e.w);if(e.type!==1){e.h=lDrag.eh+dy;if(e.type!==8)e.h=Math.max(2,e.h)}}else{e.x=lDrag.ex+dx;e.y=lDrag.ey+dy}lChanged()});
  const up=()=>{lDrag=null};c.addEventListener('pointerup',up);c.addEventListener('pointercancel',up);
  c.addEventListener('keydown',ev=>{const e=LY&&LY.el[lSel];if(!e)return;const s=ev.shiftKey?5:1,m={ArrowLeft:[-s,0],ArrowRight:[s,0],ArrowUp:[0,-s],ArrowDown:[0,s]}[ev.key];
    if(m){e.x+=m[0];e.y+=m[1];lChanged();ev.preventDefault()}else if(ev.key==='Delete'){LY.el.splice(lSel,1);lSel=-1;lChanged(true)}})})();
setInterval(()=>{if(LY&&$('laycard').open&&!lDrag)lDraw()},500);
setInterval(()=>{if(LY&&$('laycard').open&&$('llive').checked)lLive()},25000);  // Vorschau am Geraet wach halten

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
function poll(){fetch('/api/state').then(r=>r.json()).then(render).catch(()=>{$('hdr').textContent='Bedienteil nicht erreichbar'}).finally(()=>setTimeout(poll,document.hidden?3000:300))}
function loadConfig(){return fetch('/api/config').then(r=>r.json()).then(renderConfig).catch(()=>{})}
function cfgLoop(){if(!document.hidden&&Date.now()-touched>2000)loadConfig();setTimeout(cfgLoop,5000)}
// ---- WLAN-Symbol (wie drawWifi am Geraet) ----
let wfShown=0,wfT=0;
function mix565(a,b,t){t=Math.max(0,Math.min(1,t));const ca=c565(a),cb=c565(b),p=h=>[1,3,5].map(i=>parseInt(h.substr(i,2),16)),A=p(ca),B=p(cb);return'rgb('+A.map((v,i)=>Math.round(v+(B[i]-v)*t)).join(',')+')'}
function wifiDraw(k,e){const now=Date.now(),dt=wfT?Math.min(.5,(now-wfT)/1000):0;wfT=now;const W=S&&S.wifi||{st:3,rssi:-60},ws=W.st,w=Math.max(8,e.w),h=Math.max(6,e.h);
  const tg=ws<=4?ws:0;wfShown=wfShown<tg?Math.min(tg,wfShown+4*dt):Math.max(tg,wfShown-4*dt);
  let on=e.c1;if((e.flags&4)&&ws<=4)on=ws>=3?0x07E0:ws==2?0xFFE0:0xFB20;
  const amt=i=>ws==6?(Math.floor(now/250)%5===i?1:0):ws>4?0:Math.max(0,Math.min(1,wfShown-(i-1)));
  if(e.flags&1){const gap=Math.max(1,Math.floor(w/12)),bw=Math.max(1,Math.floor((w-3*gap)/4));for(let i=1;i<=4;i++){const bh=Math.floor(h*i/4),x=e.x+(i-1)*(bw+gap),y=e.y+h-bh,a=amt(i);
      k.fillStyle=c565(e.c2);k.fillRect(x,y,bw,bh);if(a>0){const fh=Math.max(1,bh*a);k.fillStyle=c565(on);k.fillRect(x,y+bh-fh,bw,fh)}}}
  else{const cx=e.x+w/2,cy=e.y+h-1,th=Math.max(1,Math.floor(h/7)),r1=h/4;k.fillStyle=mix565(e.c2,on,amt(1));k.beginPath();k.arc(cx,cy-th/2,Math.max(1,r1*.55),0,7);k.fill();
    for(let i=2;i<=4;i++){const ro=h*i/4,ri=Math.max(0,ro-th);k.fillStyle=mix565(e.c2,on,amt(i));k.beginPath();k.arc(cx,cy,ro,1.25*Math.PI,1.75*Math.PI);k.arc(cx,cy,ri,1.75*Math.PI,1.25*Math.PI,true);k.closePath();k.fill()}}
  lFont(k,0,1);if(ws==7){k.fillStyle=c565(e.c1);k.textAlign='center';k.fillText('AP',e.x+w/2,e.y+h/2);k.textAlign='left'}
  if(ws==5&&Math.floor(now/500)%2==0){k.strokeStyle='#ff1410';k.lineWidth=2;k.beginPath();k.moveTo(e.x+1,e.y+1);k.lineTo(e.x+w-2,e.y+h-2);k.moveTo(e.x+w-2,e.y+1);k.lineTo(e.x+1,e.y+h-2);k.stroke()}
  if((e.flags&2)&&ws<=4){k.fillStyle=c565(e.c1);k.fillText(W.rssi+' dBm',e.x+w+3,e.y+h-4)}
  return{x:e.x,y:e.y,w:w,h:h}}
// ---- Zustandsbild: Quellen, Zustaende, Tabelle ----
const STSRC={wifi:['WLAN-Zustand',['0 Balken','1 Balken','2 Balken','3 Balken','4 Balken','getrennt','verbindet','Hotspot']],radio:['Radio',['aus','spielt','Fehler','verbindet / puffert']],
  mute:['Mute',['aus','an']],input:['Eingang',['USB','S/PDIF','I2S','ADAT','S/PDIF 2','S/PDIF 3','S/PDIF 4']],preset:['Preset',[null,'P1','P2','P3','P4','P5','P6','P7','P8','P9','P10']],clip:['Clip',['nein','ja']],
  rssi:['WLAN-Signal','dBm'],vol:['Lautstärke','dB'],lvl:['Pegel L/R','dB'],cpu:['CPU-Last DSPi','%'],temp:['Temperatur DSPi','°C'],rbuf:['Radio-Puffer','%'],lim:['Limiter-Absenkung','dB']};
function stRowFor(e,ed){const rows=e.rows||[];if(!rows.length)return null;const v=S&&S.sv?S.sv[e.text]:undefined;
  if(v===undefined)return ed?rows[0]:null;let best=null;rows.forEach(r=>{if(v>=r.th&&(!best||r.th>best.th))best=r});return best}
function stProps(e){const src=STSRC[e.text]||STSRC.wifi,disc=Array.isArray(src[1]);
  let h=lField('Quelle','<select data-st="src">'+Object.keys(STSRC).map(k=>'<option value="'+k+'"'+(k===e.text?' selected':'')+'>'+STSRC[k][0]+(Array.isArray(STSRC[k][1])?'':' ('+STSRC[k][1]+')')+'</option>').join('')+'</select>');
  h+='<div class="lpg">'+(disc?'':lNum('font','Hysterese',0,15))+lNum('size','Bilder/s (Bildstreifen)',1,30)+'</div>';
  h+='<div class="lmc"><b>'+(disc?'Zustand → Bild':'ab Wert → Bild')+'</b> <small class="src">'+(S&&S.sv&&S.sv[e.text]!==undefined?'aktuell: '+(disc?(src[1][Math.round(S.sv[e.text])]||S.sv[e.text]):S.sv[e.text]+' '+src[1]):'')+'</small>';
  const imgOpt=sel=>'<option value="">– kein Bild –</option>'+lImgs.map(m=>'<option'+(m.n===sel?' selected':'')+'>'+esc(m.n)+'</option>').join('');
  (e.rows||[]).forEach((r,i)=>{h+='<div class="strow">'+(disc?'<select data-sr="'+i+'" data-f="th">'+src[1].map((n,v)=>n===null?'':'<option value="'+v+'"'+(v===r.th?' selected':'')+'>'+n+'</option>').join('')+'</select>'
      :'<input type="number" data-sr="'+i+'" data-f="th" value="'+r.th+'" title="ab diesem Wert">')+'<select data-sr="'+i+'" data-f="file">'+imgOpt(r.file)+'</select><input type="number" min="1" max="32" data-sr="'+i+'" data-f="frames" value="'+(r.frames||1)+'" title="Einzelbilder im Bildstreifen"><button data-srdel="'+i+'">✕</button></div>'});
  h+='<div class="btns" style="margin-top:6px"><button id="sradd">+ Zeile</button>'+(disc?'<button id="sraddall">alle Zustände anlegen</button>':'')+'</div>';
  return h+'<div class="hint">Bilder vorher unter „Bilder“ hochladen. Bildstreifen: mehrere gleich breite Einzelbilder nebeneinander in einem PNG, die Zahl rechts sagt wie viele. '+(disc?'':'Es gilt die Zeile mit der größten Schwelle ≤ Wert; die Hysterese verhindert Flackern an einer Grenze.')+' Höchstens 20 Zeilen je Layout.</div></div>'}
function stBind(p,e){const src=()=>STSRC[e.text]||STSRC.wifi,used=()=>LY.el.reduce((n,x)=>n+((x.rows||[]).length),0);
  const s=p.querySelector('[data-st="src"]');if(s)s.onchange=()=>{e.text=s.value;e.rows=[];lList();lChanged(true)};
  p.querySelectorAll('[data-sr]').forEach(x=>x.oninput=x.onchange=()=>{const r=e.rows[+x.dataset.sr],f=x.dataset.f;r[f]=f==='file'?x.value:(+x.value||0);if(f==='frames')r.frames=Math.max(1,Math.min(32,r.frames));lChanged()});
  p.querySelectorAll('[data-srdel]').forEach(b=>b.onclick=()=>{e.rows.splice(+b.dataset.srdel,1);lChanged(true)});
  const a=p.querySelector('#sradd');if(a)a.onclick=()=>{if(used()>=20){lMsg('Höchstens 20 Zeilen je Layout.');return}const d=Array.isArray(src()[1]);const last=e.rows.length?e.rows[e.rows.length-1].th:(e.text==='preset'?1:0);
    e.rows.push({th:d?Math.min(last+(e.rows.length?1:0),src()[1].length-1):last+(e.rows.length?10:0),frames:1,file:''});lChanged(true)};
  const aa=p.querySelector('#sraddall');if(aa)aa.onclick=()=>{const st=src()[1];st.forEach((n,v)=>{if(n===null||e.rows.some(r=>r.th===v)||used()>=20)return;e.rows.push({th:v,frames:1,file:''})});e.rows.sort((x,y)=>x.th-y.th);lChanged(true)}}

// ---- Spektrum (Daten aus /api/state: [Abgriff, Kanal, Baender, avgHex, pkHex]) ----
function rtaSpec(t){const m=/^([io])(\d+)/i.exec((t||'').trim());return m?{tap:m[1].toLowerCase()==='o'?1:0,ch:+m[2]-1}:{tap:0,ch:0}}
function rtaGet(tap,ch){const r=S&&S.rta&&S.rta.find(x=>x[0]===tap&&x[1]===ch);if(!r)return null;if(!r._d){const h=s=>{const o=[];for(let i=0;i<s.length;i+=2)o.push((parseInt(s.substr(i,2),16)-243)/2);return o};r._d={valid:r[2],avg:h(r[3]),pk:h(r[4])}}return r._d}
let rtaKeep=0;
function eqRtaTarget(){const ch=+$('eqch').value,nIn=S&&S.nIn||2;return ch<nIn?{tap:0,ch:ch}:{tap:1,ch:ch-nIn}}
setInterval(()=>{if(!$('eqrta').checked||!$('tab-eq').classList.contains('on')||document.hidden||$('eqch').value==='')return;
  if(Date.now()-rtaKeep>2000){rtaKeep=Date.now();const t=eqRtaTarget();fetch('/api/rta?tap='+t.tap+'&ch='+t.ch).catch(()=>{})}if(typeof drawEq==='function'&&EQ)drawEq()},150);
function drawEqRta(g,k){if(!$('eqrta').checked||!C||!C.rtaF)return;const t=eqRtaTarget(),d=rtaGet(t.tap,t.ch);if(!d)return;const F=C.rtaF,n=Math.min(d.valid||F.length,F.length);
  k.save();for(let i=0;i<n;i++){const f0=i?Math.sqrt(F[i-1]*F[i]):F[i]/1.12,f1=i<n-1?Math.sqrt(F[i]*F[i+1]):F[i]*1.12,x0=g.x(Math.max(20,f0)),x1=g.x(Math.min(20000,f1));if(x1<=0||x0>=g.W)continue;
    const a=Math.max(0,Math.min(1,(d.avg[i]+72)/72)),p=Math.max(0,Math.min(1,(d.pk[i]+72)/72));k.fillStyle='rgba(255,122,26,.22)';k.fillRect(x0+1,g.H-a*g.H*.85,x1-x0-2,a*g.H*.85);
    k.fillStyle='rgba(255,122,26,.6)';k.fillRect(x0+1,g.H-p*g.H*.85,x1-x0-2,1.5)}k.restore()}

// ---- Effekte, LG Sound Sync, Limiter, Preamp je Eingang (/api/fx) ----
const TUBES=['Eigene','12AX7 / ECC83','5751','12AT7 / ECC81','12AY7','12AU7 / ECC82','6SN7','6SL7','6DJ8 / ECC88','EF86','6SJ7','EL84','EL34','6L6 / 5881','6V6','KT88 / 6550','300B / 2A3'];
const FXUI=[
  {t:'Psycho-Bass',on:'psy.on',h:'Erzeugt Obertöne, damit kleine Lautsprecher tiefen Bass hörbar machen.',c:[['psy.cut','Grenzfrequenz Lautsprecher',30,300,5,'Hz'],['psy.harm','Obertöne',-24,12,.5,'dB'],['psy.char','Charakter (gerade ↔ ungerade)',0,100,5,'%'],['psy.drive','Antrieb',0,18,.5,'dB'],['psy.orig','Original-Bass',-60,0,1,'dB']]},
  {t:'Subharmonic-Synth',on:'sub.on',h:'Erzeugt echten Tiefbass eine Oktave unter dem Signal.',c:[['sub.low','24–36 Hz',-30,12,.5,'dB'],['sub.high','36–56 Hz',-30,12,.5,'dB'],['sub.top','56–80 Hz',-30,12,.5,'dB'],['sub.boost','Tiefbass-Anhebung',0,6,.5,'dB']]},
  {t:'Röhren-Vorstufe',on:'tube.on',c:[['tube.type','Röhre',0,16,1,'',TUBES],['tube.drive','Antrieb',-30,24,.5,'dB'],['tube.mix','Mischung',0,100,5,'%']]},
  {t:'Stereo-Breite',on:'spat.on',c:[['spat.mode','Modus',0,1,1,'',['Breite','Übersprechkompensation']],['spat.width','Breite',0,200,5,'%'],['spat.bass','Breite im Bass',0,200,5,'%']]},
  {t:'Upmixer',on:'up.on',rp:1,h:'Macht aus Stereo Center und Surround. Die Zuordnung zu den Ausgängen wird in der DSPi Console eingestellt.',c:[['up.center','Center',0,2,1,'',['Passiv','Adaptiv','Aus']],['up.sur','Surround',0,2,1,'',['Aus','Passiv','Adaptiv']],['up.str','Stärke',0,100,5,'%']]},
  {t:'Crossfeed-Voreinstellung',c:[['cf.preset','Voreinstellung',0,3,1,'',['Standard','Chu Moy','Meier','Eigene']]]},
  {t:'LG Sound Sync',on:'lg.on',h:'Ein LG-Fernseher am optischen Eingang steuert die Lautstärke mit.',c:[]}];
const UPWHY=['läuft','aus','kein Profil für diese Kanalzahl','Abtastrate über 48 kHz','Quellkanal fehlt','blendet aus','nichts zugeordnet – Routing in der DSPi Console einstellen'];
let FX=null,fxT={},fxTouch=0;
function fxLoad(){if(!$('tab-bedienung').classList.contains('on')||document.hidden||Date.now()-fxTouch<3000)return;fetch('/api/fx',{cache:'no-store'}).then(r=>r.json()).then(j=>{FX=j;fxRender()}).catch(()=>{})}
function fxSet(k,v,extra){fxTouch=Date.now();const b=new URLSearchParams(Object.assign({k:k,v:v},extra||{}));
  const key=k+JSON.stringify(extra||{});clearTimeout(fxT[key]);fxT[key]=setTimeout(()=>fetch('/api/fx',{method:'POST',body:b}).then(r=>r.ok?null:r.text().then(t=>{$('fxbody').insertAdjacentHTML('afterbegin','<div class="msg" style="color:var(--red)">'+esc(t)+'</div>')})).catch(()=>{}),120)}
function fxFmt(v,u,st){v=+v;return(u==='dB'&&v>0?'+':'')+(st<1?v.toFixed(1):Math.round(v))+(u?' '+u:'')}
function fxRender(){const v=FX&&FX.v||{},box=$('fxbody');if(!FX||!FX.online){box.innerHTML='<div class="hint">DSPi nicht verbunden.</div>';return}
  const k0=JSON.stringify(Object.keys(v))+FX.rp2350;if(box.dataset.k!==k0){box.dataset.k=k0;box.innerHTML=FXUI.filter(g=>!g.rp||FX.rp2350).map((g,gi)=>{
    let h='<div class="fxg'+(g.on&&!v[g.on]?' off':'')+'" data-g="'+gi+'"><div class="hd"><b>'+g.t+'</b>'+(g.on?'<button class="sw" data-fxon="'+g.on+'"></button>':'')+'</div><div class="bd">';
    if(g.h)h+='<div class="st">'+g.h+'</div>';
    g.c.forEach(c=>{if(!(c[0] in v))return;if(c[6])h+='<div class="row" style="border:0;padding:3px 0"><label>'+c[1]+'</label><select data-fx="'+c[0]+'">'+c[6].map((n,i)=>'<option value="'+i+'">'+n+'</option>').join('')+'</select></div>';
      else h+='<div class="rng"><div class="hd"><span>'+c[1]+'</span><span class="v" id="fxv-'+c[0]+'"></span></div><input type="range" data-fx="'+c[0]+'" min="'+c[2]+'" max="'+c[3]+'" step="'+c[4]+'"></div>'});
    return h+'<div class="st" data-st="'+gi+'"></div></div></div>'}).join('');
    qa('[data-fxon]').forEach(b=>b.onclick=()=>{const on=!b.classList.contains('on');setSw(b,on);b.closest('.fxg').classList.toggle('off',!on);if(FX.v)FX.v[b.dataset.fxon]=on?1:0;fxSet(b.dataset.fxon,on?1:0)});
    qa('[data-fx]').forEach(el=>{const c=FXUI.flatMap(g=>g.c).find(x=>x[0]===el.dataset.fx);el.oninput=el.onchange=()=>{if(c&&!c[6])$('fxv-'+c[0]).textContent=fxFmt(el.value,c[5],c[4]);fxSet(el.dataset.fx,el.value)}})}
  qa('[data-fxon]').forEach(b=>{setSw(b,v[b.dataset.fxon]);b.closest('.fxg').classList.toggle('off',!v[b.dataset.fxon])});
  qa('[data-fx]').forEach(el=>{const k=el.dataset.fx;if(!(k in v)||document.activeElement===el)return;el.value=el.tagName==='SELECT'?String(Math.round(v[k])):v[k];const c=FXUI.flatMap(g=>g.c).find(x=>x[0]===k);if(c&&!c[6])$('fxv-'+k).textContent=fxFmt(v[k],c[5],c[4])});
  FXUI.forEach((g,gi)=>{const el=document.querySelector('[data-st="'+gi+'"]');if(!el)return;
    if(g.on==='lg.on'&&FX.lg)el.textContent=FX.lg.present?('LG-Signal erkannt · Lautstärke '+(FX.lg.vol<0?'–':FX.lg.vol)+(FX.lg.mute?' · stumm':'')):'kein LG-Signal am optischen Eingang';
    if(g.on==='up.on'&&FX.upst)el.textContent='Status: '+(UPWHY[FX.upst.why]||'?')});
  // Preamp je Eingang
  const pc=$('prech'),pre=FX.pre||[];if(pc.dataset.n!=pre.length){pc.dataset.n=pre.length;pc.innerHTML=pre.map((p,i)=>'<div class="rng"><div class="hd"><span>Eingang '+(i+1)+esc(chLbl(i))+'</span><span class="v" id="prev'+i+'"></span></div><input type="range" data-pre="'+i+'" min="-30" max="12" step="0.5"></div>').join('');
    qa('[data-pre]').forEach(r=>r.oninput=()=>{$('prev'+r.dataset.pre).textContent=fmt(r.value,'dB');fxSet('pre',r.value,{c:r.dataset.pre})})}
  pre.forEach((p,i)=>{const r=document.querySelector('[data-pre="'+i+'"]');if(r&&document.activeElement!==r){r.value=p;$('prev'+i).textContent=fmt(p,'dB')}});
  limRender()}
// Limiter je Ausgang (in der Karte "Ausgänge")
function limRender(){(FX&&FX.lim||[]).forEach(l=>{const box=$('lim-'+l.o);if(!box)return;
  if(!box.dataset.init){box.dataset.init=1;box.innerHTML='<div class="lh">Limiter <button class="sw sm" data-lim="'+l.o+'"></button><span class="gr" id="limg'+l.o+'"></span></div><div class="rng"><div class="hd"><span class="src">Schwelle</span><span class="v" id="limt'+l.o+'"></span></div><input type="range" min="-30" max="0" step="0.5" data-limt="'+l.o+'"></div>'+
      '<div class="rng"><div class="hd"><span class="src">Release</span><span class="v" id="limr'+l.o+'"></span></div><input type="range" min="10" max="1000" step="10" data-limr="'+l.o+'"></div>';
    box.querySelector('[data-lim]').onclick=e=>{const b=e.target,on=!b.classList.contains('on');setSw(b,on);fxSet('lim.on',on?1:0,{o:l.o})};
    const t=box.querySelector('[data-limt]'),r=box.querySelector('[data-limr]');t.oninput=()=>{$('limt'+l.o).textContent=fmt(t.value,'dB');fxSet('lim.thr',t.value,{o:l.o})};r.oninput=()=>{$('limr'+l.o).textContent=r.value+' ms';fxSet('lim.rel',r.value,{o:l.o})}}
  setSw(box.querySelector('[data-lim]'),l.on);const t=box.querySelector('[data-limt]'),r=box.querySelector('[data-limr]');
  if(document.activeElement!==t){t.value=l.thr;$('limt'+l.o).textContent=fmt(l.thr,'dB')}if(document.activeElement!==r){r.value=l.rel;$('limr'+l.o).textContent=l.rel+' ms'}
  box.title=l.link?'Gekoppelt in Gruppe '+l.link+' (Einstellung gilt für die ganze Gruppe)':''})}
function limLive(){if(!S||!S.gr)return;S.gr.forEach((g,o)=>{const el=$('limg'+o);if(el)el.textContent=g>0.05?'−'+g.toFixed(1)+' dB':''})}
setInterval(fxLoad,10000);

// ---- IR-Fernbedienung (/api/ir) ----
let IR=null,irPoll=0;
const IRACT=()=>{const vn=IR?IR.volNoun:1;return[['Lautstärke +',vn,2,0x10,0],['Lautstärke −',vn,3,0x10,0],['Stumm ein/aus',2,4,0,0],['Preset vor',6,2,4,0],['Preset zurück',6,3,4,0],['Preset …',6,5,0,-1],
  ['Eingang wechseln',7,2,4,0],['Loudness ein/aus',3,4,0,0],['Leveller ein/aus',5,4,0,0],['Crossfeed ein/aus',4,4,0,0],['EQ-Bypass ein/aus',9,4,0,0],
  ['Psycho-Bass ein/aus',41,4,0,0],['Subharmonic ein/aus',57,4,0,0],['Röhre ein/aus',70,4,0,0],['Upmixer ein/aus',35,4,0,0],['LG Sound Sync ein/aus',10,4,0,0]]};
function irName(c){const a=IRACT().find(x=>x[1]===c.noun&&x[2]===c.act&&(x[5]===undefined));const m=IRACT().find(x=>x[1]===c.noun&&x[2]===c.act);
  if(c.noun===6&&c.act===5)return'Preset '+(c.val+1);return m?m[0]:'Noun '+c.noun+' / Aktion '+c.act}
function irProto(p){return['','NEC','RC5','RC6','Signatur'][p]||'?'}
function irLoad(){if(!$('ircard').open)return;fetch('/api/ir',{cache:'no-store'}).then(r=>r.json()).then(j=>{IR=j;irRender()}).catch(()=>{})}
function irRender(){if(!IR||!IR.online)return;$('irinfo').innerHTML=kv([['Empfänger',IR.slot>=0?'an GPIO '+IR.pin+' der DSPi':'nicht eingerichtet'],['Tasten',IR.cmds.length+' von 16']]);
  const ps=$('irpin');if(!ps.dataset.init){ps.dataset.init=1;ps.innerHTML=Array.from({length:30},(_,i)=>'<option value="'+i+'">GP'+i+'</option>').join('')}if(IR.slot>=0&&document.activeElement!==ps)ps.value=String(IR.pin);
  $('irrxdel').style.display=IR.slot>=0?'':'none';
  const as=$('iract');if(!as.dataset.init){as.dataset.init=1;as.innerHTML=IRACT().map((a,i)=>'<option value="'+i+'">'+a[0]+'</option>').join('');$('irpre').innerHTML=Array.from({length:10},(_,i)=>'<option value="'+i+'">P'+(i+1)+'</option>').join('')}
  $('irlist').innerHTML=IR.cmds.map(c=>'<div><span>'+esc(irName(c))+'</span><small>'+irProto(c.proto)+' '+(c.code>>>0).toString(16).toUpperCase()+'</small><button data-irdel="'+c.n+'" title="löschen">✕</button></div>').join('')||'<div class="hint" style="border:0;background:none;padding:0">Noch keine Tasten angelernt.</div>';
  qa('[data-irdel]').forEach(b=>b.onclick=()=>{if(!confirm('Taste löschen?'))return;irPost({action:'del',n:b.dataset.irdel}).then(irLoad)})}
function irPost(o){return fetch('/api/ir',{method:'POST',body:new URLSearchParams(o)}).then(r=>r.text().then(t=>{$('irmsg').style.color=r.ok?'':'var(--red)';$('irmsg').textContent=r.ok?'':t;return r.ok}))}
$('iract').onchange=()=>{$('irpre').style.display=IRACT()[+$('iract').value][5]<0?'':'none'};
$('irrx').onclick=()=>{$('irmsg').textContent='Richte Empfänger ein …';irPost({action:'rx',pin:$('irpin').value}).then(ok=>{if(ok)$('irmsg').textContent='Empfänger eingerichtet.';irLoad()})};
$('irrxdel').onclick=()=>{if(confirm('IR-Empfänger entfernen? Angelernte Tasten bleiben gespeichert.'))irPost({action:'rx',pin:-1}).then(irLoad)};
$('irlearn').onclick=()=>{if(!IR)return;if(IR.slot<0){$('irmsg').textContent='Erst den Empfänger einrichten.';return}
  const used=IR.cmds.map(c=>c.n),free=[...Array(16).keys()].find(i=>!used.includes(i));if(free===undefined){$('irmsg').textContent='Alle 16 Plätze belegt.';return}
  const a=IRACT()[+$('iract').value],val=a[5]<0?+$('irpre').value:a[4];
  irPost({action:'learn'}).then(ok=>{if(!ok)return;$('irmsg').style.color='';$('irmsg').textContent='Jetzt die Taste auf der Fernbedienung drücken … (10 s)';clearInterval(irPoll);
    irPoll=setInterval(()=>fetch('/api/ir?learn=1',{cache:'no-store'}).then(r=>r.json()).then(j=>{if(j.state===2){clearInterval(irPoll);$('irmsg').textContent='Erkannt ('+irProto(j.proto)+'), speichere …';
        irPost({action:'set',n:free,noun:a[1],act:a[2],flags:a[3],val:val,proto:j.proto,code:j.code}).then(ok=>{if(ok)$('irmsg').textContent='„'+a[0]+(a[5]<0?' '+(val+1):'')+'“ angelernt.';irLoad()})}
      else if(j.state===3||j.state===0){clearInterval(irPoll);$('irmsg').textContent='Keine Taste erkannt (Zeit abgelaufen).'}}).catch(()=>{}),300)})};
$('ircard').addEventListener('toggle',()=>{if($('ircard').open)irLoad()});

// ---- Matrix-Regen: gleiche Rechenvorschrift wie am Geraet (MatrixRain.h, docs/matrix-sync.md) ----
const RNGS='1f10140c04040210080c0a080808041f1110080402001f0404041f00081f080c0a0908041f1414121209041f041f0404041e121108040201021e0908080402001f1010101f000a1f0a0a08040200031013100807001f1008040a11021f120a02021c1e121508040201001515100804020e001f0404040204041f04040201001f100a040a01000a0a1211110001011f0101011e041f0415150404000e041f04041c0e001f1008040211111110080402000112100804030e11131519110e040c040404040e0e11010204081f1f02040201110e02060a121f02021f101e0101110e1f0102040808080e11110e11110e0e11110f01020c1f01020408101f00001f001f00000004150e150400';
const RNG=[];for(let i=0;i<RNGS.length;i+=14){const g=[];for(let r=0;r<7;r++)g.push(parseInt(RNGS.substr(i+r*2,2),16));RNG.push(g)}
const rnMix=x=>{x>>>=0;x^=x>>>16;x=Math.imul(x,0x7feb352d);x^=x>>>15;x=Math.imul(x,0x846ca68b);x^=x>>>16;return x>>>0};
const rnHash=(s,c,n,j)=>{let h=rnMix((s^0x9E3779B9)>>>0);h=rnMix(h^c);h=rnMix(h^n);return rnMix(h^j)};
function rnTmax(p,H){const vm=Math.max(1,Math.floor(600*p.spd/100));return Math.floor((H+16)*100000/vm)}
function rnDrops(p,c,H,t,f){if(t<0)return;let n0=Math.trunc((t-rnTmax(p,H))/400);if(n0<0)n0=0;const n1=Math.floor(t/400);
  for(let n=n0;n<=n1;n++){if(rnHash(p.seed,c,n,0)%100>=p.dens)continue;const s=n*400+rnHash(p.seed,c,n,1)%400;if(p.dur&&s>=p.dur)continue;if(t<s)continue;
    const v=Math.floor((600+rnHash(p.seed,c,n,2)%1000)*p.spd/100),L=4+rnHash(p.seed,c,n,3)%12,y=Math.floor((t-s)*v/100000);if(y-L>=H)continue;f(y,L)}}
const rnRevs={};function rnRev(key,txt){let r=rnRevs[key];if(!r||r.t!==txt){r=rnRevs[key]={t:txt,s:new Set()}}return r.s}
let RNB={seed:-1,base:0};
function rnSync(s){const R=s&&s.rain;if(!R){RNB.seed=-1;return}const b=performance.now()-R.t;if(RNB.seed!==R.seed||Math.abs(b-RNB.base)>150){RNB.seed=R.seed;RNB.base=b}}
function rnBeatGain(){const a=S&&S.ch&&S.ch[0],b=S&&S.ch&&S.ch[1];if(!a)return 1;const db=Math.max(a[0],b?b[0]:-48);return .4+.6*Math.max(0,Math.min(1,(db+48)/48))}
function rnRgb(h){return[parseInt(h.slice(1,3),16),parseInt(h.slice(3,5),16),parseInt(h.slice(5,7),16)]}
function rnCss(c,f){return'rgb('+c.map(v=>Math.round(v*f)).join(',')+')'}
function rnRender(k,x0,y0,w,h,s,p,t,col,txt,rev,gain){
  s=Math.max(1,Math.min(3,s|0));const cw=5*s+1,ch=7*s+1;let W=Math.floor(w/cw);const H=Math.floor(h/ch);if(W<1||H<1)return;W=Math.min(W,64);
  const ox=x0+Math.floor((w-W*cw)/2)+1,oy=y0+Math.floor((h-H*ch)/2)+1;gain=Math.max(0,Math.min(1,gain==null?1:gain));
  const cc=rnRgb(col||'#00ff41'),hd=cc.map(v=>v+(255-v)*.7),tc=cc.map(v=>v+(255-v)*.45);
  txt=(txt||'').replace(/[^\x20-\x7e]/g,'?');const tl=Math.min(txt.length,W),trow=Math.floor(H/2),tc0=Math.floor((W-tl)/2);
  const glyph=(x,y,g,css)=>{const b=RNG[g%RNG.length];k.fillStyle=css;for(let r=0;r<7;r++){const row=b[r];let q=0;while(q<5){if(!(row&(16>>q))){q++;continue}const q0=q;while(q<5&&(row&(16>>q)))q++;k.fillRect(x+q0*s,y+r*s,(q-q0)*s,s)}}};
  k.save();k.beginPath();k.rect(x0,y0,w,h);k.clip();
  for(let c=0;c<W;c++)rnDrops(p,c,H,t,(y,L)=>{for(let q=L-1;q>=0;q--){const row=y-q;if(row<0||row>=H)continue;let g,css;
      if(q===0){g=rnHash((p.seed^0x5BD1E995)>>>0,c,row,Math.floor(t/70)>>>0)%RNG.length;css=rnCss(hd,gain)}
      else{const ph=rnMix((Math.imul(c,7919)+Math.imul(row,104729)+p.seed)>>>0),per=300+ph%900;g=rnMix((ph^Math.floor((t+ph%per)/per))>>>0)%RNG.length;const f=1-q/L;css=rnCss(cc,(.1+.9*f*f)*gain)}
      glyph(ox+c*cw,oy+row*ch,g,css)}
    if(rev&&tl&&c>=tc0&&c<tc0+tl&&y>=trow)rev.add(c)});
  if(tl&&rev){k.font='700 '+(8*s)+'px ui-monospace,Menlo,Consolas,monospace';k.textBaseline='top';
    for(let i=0;i<tl;i++){const c=tc0+i;if(!rev.has(c))continue;const x=ox+c*cw,y=oy+trow*ch;k.fillStyle='#000';k.fillRect(x-1,y-1,cw,ch);k.fillStyle=rnCss(tc,gain);k.fillText(txt[i],x,y)}
    k.textBaseline='middle'}
  k.restore()}
// ---- Karten „Matrix-Regen“ (Bedienung und Einstellungen) ----
let RN=null,rnPoll=0;
function rnLoad(){return fetch('/api/rain',{cache:'no-store'}).then(r=>r.json()).then(j=>{RN=j;rnUi()}).catch(()=>{})}
function rnUi(){if(!RN)return;const r=RN.run,c=RN.cfg;
  let t='aus';if(r.on){t='läuft '+(r.shared?'auf allen Geräten':'nur hier');if(r.src)t+=' · gestartet von '+r.src;if(r.saver)t+=' · Bildschirmschoner';
    t+=r.dur?' · noch '+Math.max(0,r.dur-Math.floor(Math.max(0,r.t)/1000))+' s':' · bis Stopp';if(!r.shown)t+=' · Display zeigt gerade Menü oder EQ'}
  $('rnstate').textContent=t;$('rnstop').disabled=!r.on;
  $('rnall').disabled=!c.sync||!RN.udp;$('rnall').title=!c.sync?'Synchronisieren ist ausgeschaltet (Einstellungen)':!RN.udp?'UDP nicht bereit – WLAN verbunden?':'';
  const rows=[['Synchron',c.sync?(RN.udp?(c.bcast?'Broadcast':'Multicast')+' · Port 7701':'wartet auf WLAN'):'aus'],['Uhrzeit',RN.time?'NTP ok':'fehlt – Start nur annähernd gleichzeitig']];
  const ps=RN.peers||[];if(c.sync)rows.push(['Andere Geräte',ps.length?ps.length:'noch keine gemeldet']);
  $('rnpeers').innerHTML=kv(rows)+ps.map(x=>'<span>'+esc(x.src||'?')+'</span><span>'+esc([x.kind,x.grp?'Gruppe '+x.grp:'',x.ip,x.ver?'v'+x.ver:''].filter(Boolean).join(' · '))+'</span>').join('');
  rnSavHint()}
function rnSavHint(){if(!RN)return;const sv=+$('rnsaver').value,m=RN.saverMin[+$('rnsavm').value]||0,sb=RN.standbyMin;let h='';
  if(sv){h=sb?(m>=sb?'Achtung: Standby kommt schon nach '+sb+' min – der Bildschirmschoner würde nie erscheinen.':'Läuft bis zur nächsten Bedienung, spätestens bis zum Standby nach '+sb+' min.'):'Läuft bis zur nächsten Bedienung (Standby ist aus).';
    if(sv==2)h+=' Die anderen Geräte hören dann mit auf.'}
  $('rnsavhint').textContent=h;$('rnsavhint').style.display=h?'':'none'}
function rnCfgFill(){if(!RN)return;const c=RN.cfg;$('rndur').value=c.dur;$('rncol').value=c.col.toLowerCase();$('rnspd').value=c.spd;$('rndens').value=c.dens;$('rntxt').value=c.txt;
  $('rnscale').value=String(c.scale);$('rnbeat').checked=c.beat;$('rnsaver').value=String(c.saver);
  $('rnsavm').innerHTML=RN.saverMin.map((m,i)=>'<option value="'+i+'">'+m+' min</option>').join('');$('rnsavm').value=String(c.saverIdx);
  $('rnsync').checked=c.sync;$('rnbc').checked=c.bcast;$('rnnet').value=c.net;$('rngrp').value=c.grp;rnRng();rnSavHint()}
function rnRng(){$('rnspdv').textContent=$('rnspd').value+' %';$('rndensv').textContent=$('rndens').value+' %'}
function rnPost(o,msg){return fetch('/api/rain',{method:'POST',body:new URLSearchParams(o)}).then(r=>r.text().then(t=>{$(msg).style.color=r.ok?'':'var(--red)';$(msg).textContent=r.ok?'':t;return r.ok}))}
function rnTick(){clearTimeout(rnPoll);if(!$('raincard').open&&!$('rncfgcard').open)return;rnLoad().finally(()=>{rnPoll=setTimeout(rnTick,document.hidden?5000:1500)})}
$('rnall').onclick=()=>rnPost({action:'start',scope:'all'},'rnmsg').then(rnLoad);
$('rnloc').onclick=()=>rnPost({action:'start',scope:'local'},'rnmsg').then(rnLoad);
$('rnstop').onclick=()=>rnPost({action:'stop'},'rnmsg').then(()=>setTimeout(rnLoad,1200));
$('rnspd').oninput=$('rndens').oninput=rnRng;$('rnsaver').onchange=$('rnsavm').onchange=rnSavHint;
$('rntxt').oninput=()=>{const v=$('rntxt').value,c=v.replace(/[^\x20-\x7e]/g,'');if(c!==v)$('rntxt').value=c};
$('rnsave').onclick=()=>rnPost({action:'cfg',dur:$('rndur').value,col:$('rncol').value,spd:$('rnspd').value,dens:$('rndens').value,txt:$('rntxt').value,scale:$('rnscale').value,
  beat:$('rnbeat').checked?1:0,saver:$('rnsaver').value,saverIdx:$('rnsavm').value,sync:$('rnsync').checked?1:0,bcast:$('rnbc').checked?1:0,net:$('rnnet').value,grp:$('rngrp').value},'rncfgmsg')
  .then(ok=>{if(ok){$('rncfgmsg').textContent='Gespeichert.';rnLoad()}});
$('raincard').addEventListener('toggle',rnTick);
$('rncfgcard').addEventListener('toggle',()=>{if($('rncfgcard').open)rnLoad().then(rnCfgFill);rnTick()});

// ---- Live-Abbild des Displays (Bedienungsseite) ----
let LIVE=null,liveKey='',dLast=0;
function liveCheck(c){const L=c.layout,k=L.active+'|'+JSON.stringify(L.slots);if(k===liveKey)return;liveKey=k;
  fetch('/api/layout?slot='+L.active).then(r=>r.text()).then(t=>{LIVE=lParse(t)}).catch(()=>{liveKey=''})}
function dLoop(t){requestAnimationFrame(dLoop);if(document.hidden||t-dLast<33)return;dLast=t;mvUpdate();
  if(LIVE&&$('tab-bedienung').classList.contains('on'))lRender($('dcv'),LIVE,false);
  if(LY&&$('laycard').open&&$('tab-designer').classList.contains('on')&&LY.el.some(e=>e.type==13))lDraw()}
requestAnimationFrame(dLoop);
function curVol(){return S?+S.vol:0}
function setVol(v){if(!S)return;const mn=Math.max(S.min,-60),mx=S.max;v=Math.round(Math.max(mn,Math.min(mx,v))*2)/2;if(v===S.vol)return;
  drag=Date.now();dragVol=v;S.vol=v;send('vol',v)}
(function(){const c=$('dcv');let px=null,moved=false,v0=0,acc=0;
  c.addEventListener('wheel',ev=>{if(!S)return;ev.preventDefault();acc+=ev.deltaY;while(Math.abs(acc)>=50){setVol(curVol()+(acc<0?.5:-.5));acc-=Math.sign(acc)*50}},{passive:false});
  c.addEventListener('pointerdown',ev=>{px=ev.clientX;moved=false;v0=curVol();try{c.setPointerCapture(ev.pointerId)}catch(e){}});
  c.addEventListener('pointermove',ev=>{if(px===null)return;const dx=ev.clientX-px;if(Math.abs(dx)>6)moved=true;if(moved)setVol(v0+dx/6)});
  c.addEventListener('pointerup',()=>{if(px!==null&&!moved)cmd('mute=toggle');px=null});
  c.addEventListener('pointercancel',()=>{px=null})})();

// ---- Verlauf der Systemwerte ----
const HCH=[{t:'RAM intern',u:'kB',s:[[0,'frei','#ff7a1a'],[1,'größter Block','#4caf50']],z:1},{t:'PSRAM frei',u:'kB',s:[[2,'frei','#00bfff']],z:1},
  {t:'WLAN-Signal',u:'dBm',s:[[3,'Signal','#ffb300']]},{t:'Radio-Puffer',u:'%',s:[[4,'Puffer','#b48cff']],min:0,max:100},
  {t:'DSPi CPU-Last',u:'%',s:[[5,'Kern 0','#ff7a1a'],[6,'Kern 1','#00bfff']],min:0,max:100},{t:'DSPi Temperatur',u:'°C',s:[[7,'Temperatur','#e53935',.1]]},
  {t:'DSPi USB-Puffer · Clips',u:'%',s:[[8,'Puffer','#4caf50']],min:0,max:100,clips:9}];
let HD=null,hRange='d',hT=0,hFetched=0;
function hLoad(){if(!$('histcard').open)return;fetch('/api/history?r='+hRange,{cache:'no-store'}).then(r=>r.json()).then(j=>{HD=j;hFetched=Date.now();hDrawAll()}).catch(()=>{})}
function hClipNames(r){const m=((r[10]||0)&0xFFFF)|(((r[11]||0)&0xFFFF)<<16);if(!m)return'';const nIn=S&&S.nIn||2,n=[];for(let c=0;c<32;c++)if(m&(1<<c)){const nm=C&&C.chNames&&C.chNames[c];n.push(nm||(c<nIn?(c==0?'L':c==1?'R':'E'+(c+1)):'A'+(c-nIn+1)))}return' ('+n.join(', ')+')'}
function hTime(i){const n=HD.d.length;return hFetched-(HD.age+(n-1-i)*HD.step)*1000}
function hFmtT(t,long){const d=new Date(t),p=x=>String(x).padStart(2,'0');return(long||hRange==='w'?['So','Mo','Di','Mi','Do','Fr','Sa'][d.getDay()]+' '+p(d.getDate())+'.'+p(d.getMonth()+1)+'. ':'')+p(d.getHours())+':'+p(d.getMinutes())}
function hDrawAll(){const box=$('hcharts');if(!HD)return;if(box.children.length!==HCH.length){box.innerHTML=HCH.map((c,i)=>'<div class="hc"><div class="ht"><span>'+c.t+' ('+c.u+')</span><b id="hv'+i+'"></b></div><canvas data-h="'+i+'"></canvas><div class="tip"></div></div>').join('');
    qa('#hcharts canvas').forEach(cv=>{const i=+cv.dataset.h;cv.onmousemove=ev=>{const r=cv.getBoundingClientRect();hDraw(i,ev.clientX-r.left)};cv.onmouseleave=()=>hDraw(i,null)})}
  const up=HD.up,h=Math.floor(up/3600),m=Math.floor(up/60)%60;$('hinfo').textContent='Laufzeit '+h+' h '+String(m).padStart(2,'0')+' min  ·  letzter Neustart: '+(HD.reset||'–');
  HCH.forEach((c,i)=>hDraw(i,null))}
function hDraw(i,mx){const cv=document.querySelector('#hcharts canvas[data-h="'+i+'"]');if(!cv||!HD)return;const c=HCH[i],dpr=devicePixelRatio||1,W=cv.clientWidth,H=cv.clientHeight;
  if(cv.width!==Math.round(W*dpr)){cv.width=Math.round(W*dpr);cv.height=Math.round(H*dpr)}const k=cv.getContext('2d');k.setTransform(dpr,0,0,dpr,0,0);k.clearRect(0,0,W,H);
  const span=(hRange==='w'?7*24:24)*3600e3,t1=hFetched,t0=t1-span,L=36,R=W-4,T=6,B=H-16,xOf=t=>L+(t-t0)/span*(R-L);
  let lo=Infinity,hi=-Infinity;HD.d.forEach(r=>c.s.forEach(q=>{const v=r[q[0]];if(v!==null){const y=v*(q[3]||1);lo=Math.min(lo,y);hi=Math.max(hi,y)}}));
  if(c.min!==undefined){lo=c.min;hi=c.max}else if(lo===Infinity){lo=0;hi=1}else{const pad=(hi-lo)*.1||1;lo-=pad;hi+=pad;if(c.z)lo=0}
  const yOf=v=>B-(v-lo)/(hi-lo)*(B-T);
  k.font='10px system-ui,sans-serif';k.fillStyle='#8a8f99';k.strokeStyle='#2c3038';k.lineWidth=1;k.textBaseline='middle';
  const dec=hi-lo<6?1:0;[hi,(hi+lo)/2,lo].forEach((v,n)=>{const y=Math.round(yOf(v))+.5;k.beginPath();k.moveTo(L,y);k.lineTo(R,y);k.stroke();k.textAlign='right';k.textBaseline=n==2?'bottom':n==0?'top':'middle';k.fillText(v.toFixed(dec),L-4,y)});
  const stepH=hRange==='w'?24:3,d0=new Date(t0);d0.setMinutes(0,0,0);if(hRange==='w')d0.setHours(0);k.textAlign='center';k.textBaseline='top';
  for(let t=d0.getTime();t<=t1;t+=3600e3){const d=new Date(t);if(t<t0||(hRange==='w'?d.getHours()!==0:d.getHours()%stepH))continue;const x=Math.round(xOf(t))+.5;k.beginPath();k.moveTo(x,T);k.lineTo(x,B);k.stroke();if(x<L+14||x>R-14)continue;
    k.fillText(hRange==='w'?['So','Mo','Di','Mi','Do','Fr','Sa'][d.getDay()]:String(d.getHours()).padStart(2,'0')+':00',x,B+3)}
  if(c.clips!==undefined){k.fillStyle='#e53935';HD.d.forEach((r,j)=>{if(r[c.clips]>0){const x=xOf(hTime(j));k.fillRect(x-1,B-6,2,6)}})}
  c.s.forEach(q=>{k.strokeStyle=q[2];k.lineWidth=1.5;k.beginPath();let pen=false;HD.d.forEach((r,j)=>{const v=r[q[0]];if(v===null){pen=false;return}const x=xOf(hTime(j)),y=yOf(v*(q[3]||1));pen?k.lineTo(x,y):k.moveTo(x,y);pen=true});k.stroke()});
  const tip=cv.parentNode.querySelector('.tip'),hv=$('hv'+i),n=HD.d.length;
  const fmtRow=j=>c.s.map(q=>{const v=HD.d[j][q[0]];return q[1]+' '+(v===null?'–':(q[3]?(v*q[3]).toFixed(1):v))}).join('  ·  ')+(c.clips!==undefined&&HD.d[j][c.clips]?'  ·  Clips '+HD.d[j][c.clips]+hClipNames(HD.d[j]):'');
  hv.textContent=n?fmtRow(n-1):'';
  if(mx===null||!n||mx<L){tip.style.display='none';return}
  const tt=t0+(mx-L)/(R-L)*span;let best=0,bd=Infinity;for(let j=0;j<n;j++){const dd=Math.abs(hTime(j)-tt);if(dd<bd){bd=dd;best=j}}
  if(bd>HD.step*1500){tip.style.display='none';return}
  const x=xOf(hTime(best));k.strokeStyle='#e6e6e6';k.lineWidth=1;k.beginPath();k.moveTo(x,T);k.lineTo(x,B);k.stroke();
  tip.textContent=hFmtT(hTime(best),true)+'  ·  '+fmtRow(best);tip.style.display='block';const tw=tip.offsetWidth;tip.style.left=Math.max(4,Math.min(W-tw+6,x-tw/2+10))+'px'}
qa('#hrange button').forEach(b=>b.onclick=()=>{hRange=b.dataset.r;qa('#hrange button').forEach(x=>x.classList.toggle('on',x===b));HD=null;hLoad()});
$('histcard').addEventListener('toggle',()=>{if($('histcard').open)hLoad()});
setInterval(hLoad,60000);addEventListener('resize',()=>{if(HD)hDrawAll()});

// ---- Routing-Matrix (/api/matrix) ----
let MX=null,mxGen=-1,mxPop=null;
function mxLoad(){if(!$('mxcard').open||mxPop)return;fetch('/api/matrix',{cache:'no-store'}).then(r=>r.json()).then(j=>{MX=j;mxGen=j.gen;mxRender()}).catch(()=>{})}
function mxInName(i){const n=C&&C.chNames&&C.chNames[i];return'Eingang '+(i+1)+(i<2?(i?' R':' L'):'')+(n?' – '+n:'')}
const MXSRC=['USB','S/PDIF','I2S','ADAT','S/PDIF 2','S/PDIF 3','S/PDIF 4'];
function mxOutName(o){const n=C&&C.chNames&&C.chNames[(S&&S.nIn||2)+o];return'A'+(o+1)+(n?'<small>'+esc(n)+'</small>':'')}
function mxCell(x){if(!x)return'<td class="na">–</td>';const[en,ph,g]=x;return'<td class="'+(en?'on':'')+(en&&g>0?' hot':'')+'">'+(en?(g>0?'+':'')+(+g).toFixed(1).replace('.0','')+(ph?' Ø':''):'·')+'</td>'}
function mxRender(){const box=$('mxgrid');if(!MX||!MX.online){box.innerHTML='<div class="hint">DSPi nicht verbunden.</div>';return}const hide=$('mxhide').checked,outs=[];
  for(let o=0;o<MX.nOut;o++)if(!hide||(MX.outEn>>o)&1)outs.push(o);
  let h='<table class="mx"><tr><th></th>'+outs.map(o=>'<th'+(((MX.outEn>>o)&1)?'':' style="opacity:.5"')+'>'+mxOutName(o)+'</th>').join('')+'</tr>';
  const act=MX.act||2,sn=(C&&C.srcNames&&C.srcNames[MX.src])||MXSRC[MX.src]||'?';
  $('mxsrcinfo').textContent=sn+' speist '+(act>1?'Eingang 1–'+act:'Eingang 1')+(act<MX.nIn?'  ·  Eingang '+(act+1)+'–'+MX.nIn+' sind bei dieser Quelle still (nur USB-8-Kanal bzw. I2S mit 4–8 Kanälen)':'');
  if(document.activeElement!==$('mxsrc'))$('mxsrc').value=String(Math.min(MX.src,2));
  for(let i=0;i<MX.nIn;i++)h+='<tr'+(i>=act?' style="opacity:.45" title="bei der aktuellen Quelle ohne Signal"':'')+'><th class="r">'+esc(mxInName(i))+'</th>'+outs.map(o=>mxCell(MX.x[i][o]).replace('<td','<td data-i="'+i+'" data-o="'+o+'"')).join('')+'</tr>';
  box.innerHTML=h+'</table>';
  qa('#mxgrid td[data-i]').forEach(td=>{const i=+td.dataset.i,o=+td.dataset.o;let lp=0,long=false;
    td.onpointerdown=ev=>{long=false;lp=setTimeout(()=>{long=true;mxEdit(i,o,td)},500)};td.onpointerup=td.onpointerleave=()=>clearTimeout(lp);
    td.onclick=()=>{if(long||!MX.x[i][o])return;const x=MX.x[i][o];x[0]=x[0]?0:1;mxSend(i,o);mxRender()};
    td.oncontextmenu=ev=>{ev.preventDefault();clearTimeout(lp);mxEdit(i,o,td)}})}
function mxSend(i,o){const x=MX.x[i][o];return fetch('/api/matrix',{method:'POST',body:new URLSearchParams({in:i,out:o,en:x[0],ph:x[1],g:x[2]})}).then(r=>{if(!r.ok)r.text().then(t=>alert('Matrix: '+t))})}
function mxEdit(i,o,td){if(!MX.x[i][o])return;mxClose();const x=MX.x[i][o],r=td.getBoundingClientRect(),d=document.createElement('div');d.className='mxpop';
  d.innerHTML='<b>'+esc(mxInName(i))+' → Ausgang '+(o+1)+'</b><div class="row" style="border:0"><label>verbunden</label><button class="sw" id="mxen"></button></div>'+
    '<div class="rng"><div class="hd"><span>Pegel</span><span class="v" id="mxgv"></span></div><input type="range" id="mxg" min="-60" max="12" step="0.5"></div>'+
    '<div class="row"><label>Phase drehen</label><button class="sw" id="mxph"></button></div><div class="btns"><button class="grow" id="mx0">0 dB</button><button class="grow" id="mx6">−6 dB</button><button class="pri grow" id="mxok">Fertig</button></div>';
  document.body.appendChild(d);d.style.left=Math.max(8,Math.min(innerWidth-272,r.left))+'px';d.style.top=Math.max(8,Math.min(innerHeight-d.offsetHeight-8,r.bottom+6))+'px';mxPop=d;
  const upd=()=>{setSw($('mxen'),x[0]);setSw($('mxph'),x[1]);$('mxg').value=x[2];$('mxgv').textContent=fmt(x[2],'dB')},snd=()=>{clearTimeout(mxEdit.t);mxEdit.t=setTimeout(()=>mxSend(i,o),120);mxRenderKeep()};upd();
  $('mxen').onclick=()=>{x[0]=x[0]?0:1;upd();snd()};$('mxph').onclick=()=>{x[1]=x[1]?0:1;upd();snd()};
  $('mxg').oninput=()=>{x[2]=+$('mxg').value;if(!x[0])x[0]=1;upd();snd()};$('mx0').onclick=()=>{x[2]=0;x[0]=1;upd();snd()};$('mx6').onclick=()=>{x[2]=-6;x[0]=1;upd();snd()};$('mxok').onclick=mxClose}
function mxRenderKeep(){const p=mxPop;mxPop=null;mxRender();mxPop=p}
function mxClose(){if(mxPop){mxPop.remove();mxPop=null}}
document.addEventListener('pointerdown',ev=>{if(mxPop&&!mxPop.contains(ev.target)&&!ev.target.closest('#mxgrid'))mxClose()});
$('mxhide').onchange=mxRender;
$('mxsrc').onchange=()=>{send('input',$('mxsrc').value);setTimeout(()=>{mxGen=-1;mxLoad()},700)};
$('mxrevert').onclick=()=>{if(!confirm('Gespeichertes Preset neu laden? Alle ungespeicherten Änderungen (Matrix, EQ, Effekte …) gehen verloren.'))return;
  fetch('/api/matrix',{method:'POST',body:new URLSearchParams({action:'revert'})}).then(()=>{mxGen=-1;mxLoad();loadConfig()})};
$('mxcard').addEventListener('toggle',()=>{if($('mxcard').open)mxLoad();else mxClose()});

// ---- Hintergrundbild (wie Statusdisplay app.js) ----
let BG=null,bgSalt='',bgCur='';
function bgUrl(c){const d=devicePixelRatio||1,w=Math.min(2560,Math.round(innerWidth*d)),h=Math.min(1600,Math.round(innerHeight*d));
  const seed=c.pin?c.pin:c.change>0&&!bgSalt?'sd'+Math.floor(Date.now()/(c.change*60000)):'r'+(bgSalt||Math.random().toString(36).slice(2));
  bgCur=seed;const q=[];if(c.gray)q.push('grayscale');if(+c.blur)q.push('blur='+c.blur);
  return `https://picsum.photos/seed/${seed}/${w}/${h}`+(q.length?'?'+q.join('&'):'')}
function bgTrans(t){t=Math.max(0,Math.min(100,+t||0))/100;const r=document.documentElement.style;
  r.setProperty('--bgdim',(.88-.78*t).toFixed(3));r.setProperty('--cardA',(.96-.42*t).toFixed(3))}
function bgApply(c){BG=c||BG;const b=document.body;if(!BG||!BG.bg){b.classList.remove('hasbg');return}
  bgTrans(BG.trans??30);const u=bgUrl(BG),im=new Image();
  im.onload=()=>{document.documentElement.style.setProperty('--bgimg',`url("${u}")`);b.classList.remove('hasbg');void b.offsetWidth;b.classList.add('hasbg')};im.src=u}
function uiUpd(){const on=$('uiBg').checked;['uiBlur','uiGray','uiNext','uiTr','uiPin'].forEach(k=>$(k).disabled=!on);$('uiChg').disabled=!on||$('uiPin').checked}
function uiForm(){return{bg:$('uiBg').checked,change:+$('uiChg').value,blur:+$('uiBlur').value,gray:$('uiGray').checked,trans:+$('uiTr').value,pin:$('uiPin').checked?bgCur:''}}
function uiSave(){const c=uiForm(),b=new URLSearchParams({bg:c.bg?1:0,change:c.change,blur:c.blur,gray:c.gray?1:0,trans:c.trans,pin:c.pin});
  fetch('/api/ui',{method:'POST',body:b}).catch(()=>{});bgApply(c)}
function uiLoad(){fetch('/api/ui',{cache:'no-store'}).then(r=>r.json()).then(j=>{$('uiBg').checked=j.bg;$('uiChg').value=j.change;$('uiBlur').value=j.blur;$('uiGray').checked=j.gray;
  $('uiTr').value=j.trans??30;$('uiTrV').textContent=$('uiTr').value+' %';$('uiPin').checked=!!j.pin;uiUpd();bgApply(j)}).catch(()=>{})}
['uiBg','uiChg','uiBlur','uiGray','uiPin'].forEach(k=>$(k).addEventListener('change',()=>{uiUpd();uiSave()}));
$('uiTr').addEventListener('input',()=>{$('uiTrV').textContent=$('uiTr').value+' %';bgTrans($('uiTr').value)});
$('uiTr').addEventListener('change',uiSave);
$('uiNext').onclick=()=>{bgSalt=Math.random().toString(36).slice(2);$('uiPin').checked=false;uiUpd();uiSave()};
uiLoad();

// ---- Firmware-Update von GitHub ----
let OU=null,ouT=0;
const ago=s=>s==null?'':s<90?'gerade eben':s<5400?'vor '+Math.round(s/60)+' min':s<172800?'vor '+Math.round(s/3600)+' h':'vor '+Math.round(s/86400)+' Tagen';
function ouLoad(){fetch('/api/online',{cache:'no-store'}).then(r=>r.json()).then(o=>{OU=o;
  const rows=[['Installiert',o.current]];
  if(o.checking)rows.push(['GitHub','prüfe …']);
  else if(o.latest)rows.push(['Neueste',o.latest+(o.newer?'  –  neu ('+(o.size/1048576).toFixed(2)+' MB)':'  –  aktuell')]);
  if(o.checked_s!=null&&!o.checking)rows.push(['Geprüft',ago(o.checked_s)]);
  if(o.error)rows.push(['Hinweis',o.error]);
  if(o.detail&&(o.error||o.install_error))rows.push(['Details',o.detail]);
  if(o.install_error)rows.push(['Update '+(o.install_version||''),o.install_error]);
  if(!o.repo)rows.push(['Online-Update','aus (FW_REPO leer)']);
  $('ouInfo').innerHTML=kv(rows);$('ouDaily').checked=!!o.daily;
  $('ouInst').style.display=o.newer&&!o.installing?'':'none';$('ouInst').textContent='Auf '+(o.latest||'')+' aktualisieren';
  $('ouRel').href=o.latest?`${o.releases}/tag/v${o.latest}`:o.releases;
  if(!o.checking&&$('oumsg').textContent.startsWith('prüfe'))$('oumsg').textContent='';
  clearTimeout(ouT);if(o.checking)ouT=setTimeout(ouLoad,1500)}).catch(()=>{})}
$('ouChk').onclick=()=>fetch('/api/online',{method:'POST',body:new URLSearchParams({action:'check'})}).then(()=>{$('oumsg').textContent='prüfe GitHub …';setTimeout(ouLoad,600)});
$('ouDaily').onchange=()=>fetch('/api/online',{method:'POST',body:new URLSearchParams({daily:$('ouDaily').checked?1:0})});
$('ouInst').onclick=()=>{if(!OU||!confirm('Firmware '+OU.latest+' von GitHub laden und installieren? Das Bedienteil startet danach neu (rund eine Minute).'))return;
  fetch('/api/online',{method:'POST',body:new URLSearchParams({action:'install',version:OU.latest})}).then(r=>r.text()).then(t=>{
    $('oumsg').textContent='Update auf '+OU.latest+' läuft – Fortschritt am Display, die Seite lädt danach neu …';$('ouInst').style.display='none';
    setTimeout(()=>location.reload(),70000)}).catch(()=>{$('oumsg').textContent='Fehler beim Senden'})};
ouLoad();

// ---- Reiter (Navigation im Kopf); Karten eines Reiters sind immer offen ----
const TABS=['bedienung','eq','designer','einstellungen'];
function showTab(t){if(!TABS.includes(t))t='bedienung';
  TABS.forEach(x=>{const on=x===t;$('tab-'+x).classList.toggle('on',on);
    qa('#tab-'+x+' > details.card, #tab-'+x+' > .stack > details.card').forEach(d=>{if(d.open!==on)d.open=on})});
  qa('.nav a').forEach(a=>a.classList.toggle('on',a.dataset.tab===t));
  if(t==='bedienung'){fxTouch=0;setTimeout(fxLoad,50)}}
addEventListener('hashchange',()=>showTab(location.hash.slice(1)));
showTab(location.hash.slice(1));
poll();loadConfig();loadRadioList();setTimeout(cfgLoop,5000);
</script></body></html>
)HTML";
