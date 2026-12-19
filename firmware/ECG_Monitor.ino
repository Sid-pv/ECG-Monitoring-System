/*
  ECG Monitor — ESP32 + AD8232 + 10k NTC + active buzzer
  -------------------------------------------------------
  Pinout:
    AD8232 OUTPUT -> GPIO34 (ADC1)
    AD8232 LO-    -> GPIO33
    AD8232 LO+    -> GPIO32
    AD8232 3.3V   -> ESP32 3V3
    AD8232 GND    -> ESP32 GND
    10k fixed R: 3V3 -> GPIO35 -> 10k NTC -> GND
    Active buzzer + -> GPIO25
    Active buzzer - -> GND

  Data paths:
    1) Wi-Fi SoftAP: SSID ECG-MONITOR, browser -> http://192.168.4.1
       ECG samples are streamed over WebSocket port 81.
    2) USB Serial: 115200 baud. The laptop website uses Web Serial.

  Libraries:
    - WiFi, WebServer (included with Arduino-ESP32)
    - WebSockets by Links2004 (install "WebSockets" library, 2.x)
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <math.h>

// ---------- Pins ----------
constexpr uint8_t ECG_PIN = 34;
constexpr uint8_t LO_MINUS_PIN = 33;
constexpr uint8_t LO_PLUS_PIN = 32;
constexpr uint8_t TEMP_PIN = 35;
constexpr uint8_t BUZZER_PIN = 25;

// ---------- Acquisition ----------
constexpr uint32_t FS = 250;              // Hz
constexpr uint32_t SAMPLE_PERIOD_US = 1000000UL / FS;
constexpr size_t ECG_BATCH = 10;           // 25 WebSocket packets/sec
constexpr uint32_t SENSOR_PERIOD_MS = 1000;

// ---------- Thermistor ----------
// Assumes: 3V3 -> 10k fixed resistor -> ADC node -> 10k NTC -> GND
// Change BETA if your NTC datasheet specifies another value.
constexpr float R_FIXED = 10000.0f;
constexpr float R_NOMINAL = 10000.0f;
constexpr float T_NOMINAL_K = 298.15f;    // 25 C
constexpr float NTC_BETA = 3950.0f;

// ---------- Wi-Fi ----------
const char* AP_SSID = "ECG-MONITOR";
const char* AP_PASSWORD = "ecgmonitor";    // >= 8 chars
IPAddress AP_IP(192, 168, 4, 1);
IPAddress AP_GW(192, 168, 4, 1);
IPAddress AP_MASK(255, 255, 255, 0);

// ---------- Servers ----------
WebServer httpServer(80);
WebSocketsServer wsServer(81);

// ---------- Web page ----------
const char INDEX_HTML[] PROGMEM = R"HTML(
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>ECG Monitor — ESP32 + AD8232</title>
<style>
:root{--bg:#070b10;--panel:#10161d;--panel2:#0b1117;--border:#25303a;--text:#edf3f7;--muted:#8999a8;--green:#32df86;--red:#ff536b;--yellow:#f2bd55;--cyan:#44d8ce;--blue:#5ca8ff}
*{box-sizing:border-box}html{scroll-behavior:smooth}body{margin:0;background:var(--bg);color:var(--text);font-family:Inter,system-ui,-apple-system,Segoe UI,Arial,sans-serif}
button,input,select,textarea{font:inherit}button{cursor:pointer}.app{display:flex;min-height:100vh}
.sidebar{width:250px;background:#0a0f14;border-right:1px solid var(--border);position:fixed;inset:0 auto 0 0;padding:20px 14px;z-index:5}
.brand{display:flex;gap:11px;align-items:center;padding:0 9px 18px;border-bottom:1px solid var(--border);margin-bottom:16px}.brandIcon{width:40px;height:40px;border-radius:11px;background:#f04e65;display:grid;place-items:center;font-size:21px}.brand h1{font-size:16px;margin:0}.brand span{font-size:11px;color:var(--muted)}
.navTitle{font-size:10px;color:#6f8190;letter-spacing:.13em;text-transform:uppercase;padding:0 9px;margin:15px 0 7px}.nav button{width:100%;border:0;background:transparent;color:#9cabb8;text-align:left;padding:11px 12px;border-radius:9px;margin:2px 0}.nav button:hover,.nav button.active{background:#143b29;color:#6cf1a4}
.main{margin-left:250px;width:calc(100% - 250px);padding:24px 30px}.topbar{display:flex;justify-content:space-between;gap:14px;align-items:flex-start;margin-bottom:17px}.topbar h2{font-size:25px;margin:0 0 4px}.subtitle{color:#8293a3;font-size:13px}
.connection{border:1px solid var(--border);background:#0f151b;border-radius:22px;padding:9px 14px;font-size:13px}.dot{display:inline-block;width:9px;height:9px;border-radius:50%;background:var(--red);margin-right:7px}.dot.ok{background:var(--green)}
.toolbar{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:14px}.btn{border:1px solid var(--border);background:#151d25;color:#e7eef3;border-radius:8px;padding:9px 13px}.btn.primary{background:#32d778;border-color:#32d778;color:#06110a;font-weight:750}.btn.danger{color:#ff9ba8}.btn.small{padding:7px 10px;font-size:12px}.page{display:none}.page.active{display:block}
.cards{display:grid;grid-template-columns:repeat(4,1fr);gap:11px;margin-bottom:13px}.card{background:var(--panel);border:1px solid var(--border);border-radius:12px;padding:15px}.card .label{font-size:12px;color:#9aabb9}.big{font-size:32px;font-weight:800;margin-top:6px}.unit{font-size:12px;color:#8799a8;font-weight:500}.badge{display:inline-block;margin-top:7px;padding:4px 9px;border-radius:14px;background:#19212a;color:#9fb0bd;font-size:11px}.badge.good{background:#123523;color:#45e38a}.badge.warn{background:#3c2d13;color:#f3c25a}.badge.bad{background:#421b23;color:#ff7d8b}
.panel{background:var(--panel);border:1px solid var(--border);border-radius:12px;padding:16px;margin-bottom:13px}.panelHead{display:flex;justify-content:space-between;gap:12px;align-items:center;margin-bottom:12px}.panel h3{font-size:15px;margin:0}.canvasWrap{background:#05090d;border:1px solid #18222b;border-radius:9px;overflow:hidden;position:relative}canvas{display:block;width:100%;height:430px}.ecgMeta{display:flex;gap:14px;flex-wrap:wrap;color:#7f93a3;font-size:12px;margin-top:9px}.controlRow{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
select,input,textarea{background:#0a1016;color:#e8eef3;border:1px solid #27323d;border-radius:7px;padding:9px}input[type=range]{padding:0}.sectionGrid{display:grid;grid-template-columns:1fr 1fr;gap:13px}.formGrid{display:grid;grid-template-columns:repeat(2,1fr);gap:11px}.field label{display:block;color:#8497a7;font-size:11px;margin-bottom:5px}.field input,.field textarea,.field select{width:100%}.field.full{grid-column:1/-1}
.photoBox{display:flex;gap:14px;align-items:center}.photo{width:90px;height:90px;border-radius:10px;object-fit:cover;background:#091017;border:1px dashed #33414d;display:grid;place-items:center;color:#607382;font-size:11px;text-align:center}.table{width:100%;border-collapse:collapse;font-size:13px}.table th,.table td{padding:9px;border-bottom:1px solid #202a33;text-align:left}.table th{color:#8496a5;font-weight:600}.alertList{display:grid;gap:8px}.alertItem{padding:11px;border-radius:8px;background:#151d24;border-left:3px solid var(--yellow)}
.kpi{display:grid;grid-template-columns:repeat(4,1fr);gap:10px}.kpi .card{padding:13px}.kpi .big{font-size:25px}.report{background:white;color:#111;padding:25px;border-radius:8px}.report h2{margin-top:0}.report table{width:100%;border-collapse:collapse}.report td,.report th{border:1px solid #bbb;padding:7px;text-align:left}.report .photos{display:flex;gap:20px;margin:14px 0}.report img{max-width:130px;max-height:130px;object-fit:cover;border-radius:8px}.report .wave{width:100%;height:220px;border:1px solid #aaa}
.muted{color:var(--muted)}.hidden{display:none!important}.modeGrid{display:grid;grid-template-columns:1fr 1fr;gap:10px}.mode{border:1px solid var(--border);background:#0d141b;border-radius:10px;padding:13px;text-align:left}.mode.active{border-color:#31d97c;box-shadow:0 0 0 1px #31d97c inset}.mode b{display:block;margin-bottom:3px}.statusRow{display:flex;align-items:center;gap:10px}.heartLamp{position:fixed;right:18px;bottom:18px;width:25px;height:25px;border-radius:50%;background:#3b1017;border:2px solid #ff536b;box-shadow:0 0 0 0 rgba(255,83,107,0);z-index:20}.heartLamp.beat{background:#ff536b;box-shadow:0 0 18px 5px rgba(255,83,107,.45)}
@media(max-width:1050px){.cards{grid-template-columns:repeat(2,1fr)}.sidebar{width:215px}.main{margin-left:215px;width:calc(100% - 215px)}}@media(max-width:720px){.sidebar{position:static;width:100%;height:auto}.app{display:block}.main{margin:0;width:100%;padding:17px}.nav{display:grid;grid-template-columns:repeat(2,1fr)}.cards{grid-template-columns:1fr 1fr}.formGrid,.modeGrid{grid-template-columns:1fr}.topbar{flex-direction:column}}@media(max-width:480px){.cards{grid-template-columns:1fr}.nav{grid-template-columns:1fr}.main{padding:12px}canvas{height:330px}}
</style>
</head>
<body>
<div class="app">
<aside class="sidebar">
 <div class="brand"><div class="brandIcon">♥</div><div><h1>ECG Monitor</h1><span>ESP32 + AD8232</span></div></div>
 <div class="navTitle">Monitoring</div>
 <nav class="nav">
  <button class="active" data-page="live">💓 Live ECG</button><button data-page="analysis">📊 Analysis</button>
  <button data-page="patient">👤 Patient Record</button><button data-page="doctor">👨‍⚕️ Doctor</button>
  <button data-page="sessions">📁 ECG Sessions</button><button data-page="alerts">🚨 Alerts</button><button data-page="reports">📄 Reports</button>
 </nav>
 <div class="navTitle">Device</div><nav class="nav"><button data-page="device">⚙ Device / Connection</button></nav>
</aside>

<main class="main">
<header class="topbar"><div><h2 id="pageTitle">Live ECG</h2><div class="subtitle">Real-time educational ECG acquisition from ESP32 + AD8232</div></div><div class="connection"><span id="connDot" class="dot"></span><span id="connText">Disconnected</span></div></header>

<section id="page-live" class="page active">
 <div class="toolbar">
  <button class="btn primary" id="wifiBtn">Connect Wi-Fi</button><button class="btn" id="usbBtn">Connect USB</button><button class="btn" id="disconnectBtn">Disconnect</button><button class="btn" id="clearBtn">Clear</button>
 </div>
 <div class="panel">
  <div class="panelHead"><h3>Connection mode</h3><span class="muted" id="modeText">Choose Wi-Fi or USB</span></div>
  <div class="modeGrid"><button class="mode" id="wifiMode"><b>📶 Wi-Fi / ESP32 hotspot</b><span class="muted">Phone or laptop → ECG-MONITOR → 192.168.4.1</span></button>
  <button class="mode" id="usbMode"><b>🔌 USB / Web Serial</b><span class="muted">Laptop only. ECG data travels over USB at 115200 baud.</span></button></div>
 </div>
 <div class="cards">
  <div class="card"><div class="label">ECG-derived heart rate</div><div id="bpm" class="big">-- <span class="unit">BPM</span></div><span id="bpmBadge" class="badge">Waiting</span></div>
  <div class="card"><div class="label">Temperature</div><div id="temp" class="big">-- <span class="unit">°C</span></div><span id="tempBadge" class="badge">Waiting</span></div>
  <div class="card"><div class="label">Signal / lead</div><div id="quality" class="big">Waiting</div><span id="qualityBadge" class="badge">Waiting</span></div>
  <div class="card"><div class="label">Samples received</div><div id="sampleCount" class="big">0</div><span class="badge">250 Hz target</span></div>
 </div>
 <div class="panel">
  <div class="panelHead"><h3>Electrocardiogram · live waveform</h3><div class="controlRow"><button class="btn small" id="gridBtn">ECG grid</button><button class="btn small" id="peaksBtn">R-peak markers</button></div></div>
  <div class="canvasWrap"><canvas id="ecgCanvas"></canvas></div>
  <div class="ecgMeta"><span>Sampling target: 250 Hz</span><span>ADC: 12-bit</span><span>Buffered samples: <b id="sampleMeta">0</b></span><span>Render: requestAnimationFrame</span></div>
 </div>
 <div class="panel">
  <div class="panelHead"><h3>Recording controls</h3><div class="controlRow"><button class="btn primary" id="startRec">Start recording</button><button class="btn danger" id="stopRec">Stop recording</button></div></div>
  <div class="formGrid"><div class="field"><label>Session label</label><input id="sessionLabel" value="Resting ECG"></div><div class="field"><label>Event note</label><input id="eventNote" placeholder="e.g. patient moved"></div></div>
  <div style="margin-top:12px"><button class="btn" id="eventBtn">📝 Add event marker</button> <span id="eventStatus" class="muted"></span></div>
 </div>
</section>

<section id="page-analysis" class="page">
 <div class="panel"><div class="panelHead"><h3>ECG analysis</h3><span class="muted">R-peak timing derived from the ECG stream</span></div><div class="kpi">
  <div class="card"><div class="label">ECG BPM</div><div id="aBpm" class="big">--</div></div><div class="card"><div class="label">R-R mean</div><div id="rrMean" class="big">--</div></div><div class="card"><div class="label">RMSSD</div><div id="rmssd" class="big">--</div></div><div class="card"><div class="label">R-peaks</div><div id="peakCount" class="big">0</div></div>
 </div></div>
 <div class="panel"><h3>R-R interval analysis</h3><table class="table"><thead><tr><th>#</th><th>R-R interval (ms)</th><th>Estimated BPM</th></tr></thead><tbody id="rrTable"></tbody></table></div>
</section>

<section id="page-patient" class="page"><div class="panel"><div class="panelHead"><h3>Patient record</h3><button class="btn primary" id="savePatient">Save patient</button></div>
 <div class="formGrid"><div class="field"><label>Patient name</label><input id="patientName"></div><div class="field"><label>Patient ID</label><input id="patientId"></div><div class="field"><label>Age</label><input id="patientAge" type="number"></div><div class="field"><label>Sex</label><select id="patientSex"><option></option><option>Female</option><option>Male</option><option>Other</option></select></div><div class="field full"><label>Notes</label><textarea id="patientNotes" rows="4"></textarea></div></div>
 <div class="photoBox" style="margin-top:14px"><img id="patientPhoto" class="photo" alt="Patient photo"><div><label class="muted">Patient photo</label><br><input type="file" id="patientPhotoInput" accept="image/*"></div></div>
</div></section>

<section id="page-doctor" class="page"><div class="panel"><div class="panelHead"><h3>Doctor information</h3><button class="btn primary" id="saveDoctor">Save doctor</button></div>
 <div class="formGrid"><div class="field"><label>Doctor name</label><input id="doctorName"></div><div class="field"><label>Specialty</label><input id="doctorSpecialty"></div><div class="field"><label>Clinic / hospital</label><input id="doctorClinic"></div><div class="field"><label>Contact / email</label><input id="doctorContact"></div><div class="field full"><label>Notes</label><textarea id="doctorNotes" rows="4"></textarea></div></div>
 <div class="photoBox" style="margin-top:14px"><img id="doctorPhoto" class="photo" alt="Doctor photo"><div><label class="muted">Doctor photo</label><br><input type="file" id="doctorPhotoInput" accept="image/*"></div></div>
</div></section>

<section id="page-sessions" class="page"><div class="panel"><div class="panelHead"><h3>Saved ECG sessions</h3><button class="btn" id="clearSessions">Clear history</button></div><table class="table"><thead><tr><th>Date</th><th>Session</th><th>Samples</th><th>Avg BPM</th><th>Temperature</th><th>Action</th></tr></thead><tbody id="sessionTable"></tbody></table></div></section>

<section id="page-alerts" class="page"><div class="panel"><div class="panelHead"><h3>ECG heart-rate alert</h3></div><div class="formGrid"><div class="field"><label>Alert when ECG BPM exceeds</label><input id="alertThreshold" type="number" min="40" max="220" value="100"></div><div class="field"><label>Current status</label><input id="alertState" value="Waiting" readonly></div></div></div><div class="panel"><h3>Alert history</h3><div id="alertList" class="alertList"></div></div></section>

<section id="page-reports" class="page"><div class="panel"><div class="panelHead"><h3>ECG monitoring report</h3><div class="controlRow"><button class="btn primary" id="printReport">Print / Save PDF</button><button class="btn" id="emailDoctor">Email report</button></div></div><div id="reportContent" class="report"></div></div></section>

<section id="page-device" class="page"><div class="panel"><h3>Device / connection</h3><div class="formGrid">
 <div class="field"><label>Device</label><input value="ESP32 + AD8232" readonly></div><div class="field"><label>Wi-Fi SSID</label><input value="ECG-MONITOR" readonly></div><div class="field"><label>Wi-Fi IP</label><input value="192.168.4.1" readonly></div><div class="field"><label>WebSocket</label><input value="ws://192.168.4.1:81/" readonly></div><div class="field"><label>USB baud</label><input value="115200" readonly></div><div class="field"><label>ECG GPIO</label><input value="34" readonly></div><div class="field"><label>Lead-off GPIO</label><input value="32 / 33" readonly></div><div class="field"><label>NTC ADC</label><input value="35" readonly></div><div class="field"><label>Buzzer</label><input value="GPIO25 active HIGH" readonly></div>
</div></div><div class="panel"><h3>Export</h3><div class="toolbar"><button class="btn primary" id="csvBtn">Export CSV</button><button class="btn" id="jsonBtn">Export JSON</button></div></div></section>
</main></div>
<div class="heartLamp" id="heartLamp" title="ECG beat indicator"></div>

<script>
const FS=250, MAX_BUFFER=2500, WS_URL='ws://192.168.4.1:81/';
let ws=null,port=null,reader=null,keepReading=false,serialBuffer='';
let samples=[],recordRows=[],peaks=[],rrIntervals=[],events=[],bpmHistory=[];
let bpm=null,temperature=null,lastPeakSample=-1,grid=true,showPeaks=true,recording=false,recordStart=0,recordTimer=null;
let framePending=false,leadOff=false,alertHistory=[];

const $=id=>document.getElementById(id);
function setConnection(ok,text){$('connDot').className='dot'+(ok?' ok':'');$('connText').textContent=text}
function badge(id,text,cls=''){const e=$(id);e.textContent=text;e.className='badge '+cls}
function beatLamp(){const e=$('heartLamp');e.classList.add('beat');setTimeout(()=>e.classList.remove('beat'),90)}
function addAlert(text){alertHistory.unshift({time:new Date().toLocaleTimeString(),text});alertHistory=alertHistory.slice(0,30);renderAlerts()}
function renderAlerts(){$('alertList').innerHTML=alertHistory.length?alertHistory.map(a=>`<div class="alertItem"><b>${a.time}</b> — ${a.text}</div>`).join(''):'<div class="muted">No alerts.</div>'}

function nav(){document.querySelectorAll('.nav button').forEach(b=>b.onclick=()=>{document.querySelectorAll('.nav button').forEach(x=>x.classList.remove('active'));b.classList.add('active');document.querySelectorAll('.page').forEach(p=>p.classList.remove('active'));$('page-'+b.dataset.page).classList.add('active');$('pageTitle').textContent=b.textContent.replace(/^[^ ]+ /,'');if(b.dataset.page==='reports')renderReport();if(b.dataset.page==='sessions')renderSessions();if(b.dataset.page==='analysis')renderAnalysis()})}nav();

function handleBeat(){beatLamp();if(bpm){$('bpm').innerHTML=Math.round(bpm)+' <span class="unit">BPM</span>';}}
function updateBpm(v){if(!Number.isFinite(v)||v<=0)return;bpm=v;$('bpm').innerHTML=Math.round(v)+' <span class="unit">BPM</span>';$('aBpm').textContent=Math.round(v);const th=Number($('alertThreshold').value)||100;if(v>th){badge('bpmBadge','Above limit','bad');$('alertState').value='ALERT: '+Math.round(v)+' BPM'}else{badge('bpmBadge','Within limit','good');$('alertState').value='Normal'}}
function registerBeat(sampleNumber){peaks.push({sample:sampleNumber});if(peaks.length>200)peaks.shift();if(lastPeakSample>=0){const rr=(sampleNumber-lastPeakSample)*1000/FS;if(rr>=300&&rr<=2200){rrIntervals.push(rr);if(rrIntervals.length>120)rrIntervals.shift()}}lastPeakSample=sampleNumber;const mean=rrIntervals.length?rrIntervals.reduce((a,b)=>a+b,0)/rrIntervals.length:null;if(mean)updateBpm(60000/mean);handleBeat();renderAnalysis()}
function pushSamples(arr,loff,beat,startSample,beatOffset){leadOff=!!loff;badge('qualityBadge',leadOff?'Lead off':'Signal present',leadOff?'bad':'good');$('quality').textContent=leadOff?'LEAD OFF':'OK';for(let i=0;i<arr.length;i++){const v=Number(arr[i]);const sampleNo=(startSample??(recordRows.length+i));samples.push(v);if(samples.length>MAX_BUFFER)samples.shift();recordRows.push({t:Date.now(),sample:sampleNo,ecg:v,leadOff:leadOff?1:0});if(recordRows.length>50000)recordRows.shift()}if(beat&&!leadOff&&Number.isInteger(beatOffset)&&beatOffset>=0)registerBeat(Number(startSample)+beatOffset);$('sampleCount').textContent=recordRows.length;$('sampleMeta').textContent=recordRows.length;if(!framePending){framePending=true;requestAnimationFrame(()=>{framePending=false;draw()})}}
function parseSerialLine(line){line=line.trim();if(!line)return;const p=line.split(',');if(p[0]==='E'&&p.length>=3){const sampleNo=recordRows.length;pushSamples([Number(p[1])],Number(p[2])===1,false,sampleNo,-1);return}if(p[0]==='P'&&p.length>=2){const sampleNo=Number(p[1]);const pv=Number(p[2]);registerBeat(sampleNo);if(Number.isFinite(pv))updateBpm(pv);return}if(p[0]==='S'&&p.length>=3){const t=Number(p[1]),b=Number(p[2]);if(Number.isFinite(t)){temperature=t;$('temp').innerHTML=t.toFixed(2)+' <span class="unit">°C</span>';badge('tempBadge','Live','good')}if(Number.isFinite(b))updateBpm(b)}} 
function parseWifiMessage(msg){if(msg.startsWith('B,')){const p=msg.split(',');const count=Number(p[1]);const start=Number(p[2]);const off=Number(p[3]);const lo=p[4]==='1';pushSamples(p.slice(5,5+count),lo,off>=0,start,off)}else if(msg.startsWith('S,')){const p=msg.split(',');const t=Number(p[1]),b=Number(p[2]);if(Number.isFinite(t)){temperature=t;$('temp').innerHTML=t.toFixed(2)+' <span class="unit">°C</span>';badge('tempBadge','Live','good')}if(Number.isFinite(b))updateBpm(b)}}
function draw(){const c=$('ecgCanvas'),ctx=c.getContext('2d'),r=c.getBoundingClientRect(),d=devicePixelRatio||1;if(c.width!==Math.floor(r.width*d)||c.height!==Math.floor(r.height*d)){c.width=Math.floor(r.width*d);c.height=Math.floor(r.height*d);ctx.setTransform(d,0,0,d,0,0)}const W=r.width,H=r.height;ctx.clearRect(0,0,W,H);
 if(grid){ctx.strokeStyle='rgba(230,80,90,.10)';ctx.lineWidth=1;for(let x=0;x<W;x+=25){ctx.beginPath();ctx.moveTo(x,0);ctx.lineTo(x,H);ctx.stroke()}for(let y=0;y<H;y+=25){ctx.beginPath();ctx.moveTo(0,y);ctx.lineTo(W,y);ctx.stroke()}}
 if(samples.length<2)return;const data=samples.slice(-Math.min(samples.length,1250));let min=Math.min(...data),max=Math.max(...data),span=Math.max(1,max-min),pad=22;ctx.strokeStyle='#38e38a';ctx.lineWidth=1.5;ctx.beginPath();for(let i=0;i<data.length;i++){const x=pad+i*(W-2*pad)/(data.length-1),y=H-pad-(data[i]-min)/span*(H-2*pad);if(i)ctx.lineTo(x,y);else ctx.moveTo(x,y)}ctx.stroke();
 if(showPeaks&&peaks.length){ctx.fillStyle='#ff5f72';for(const p of peaks.slice(-25)){const rel=data.length-(samples.length-p.sample);if(rel>=0&&rel<data.length){const x=pad+rel*(W-2*pad)/(data.length-1);ctx.beginPath();ctx.arc(x,25,4,0,Math.PI*2);ctx.fill()}}}}
addEventListener('resize',draw);setInterval(()=>{if(samples.length>1)draw()},100);

function connectWiFi(){disconnectAll();const u=(location.protocol==='http:'&&location.hostname)?`ws://${location.hostname}:81/`:WS_URL;ws=new WebSocket(u);ws.binaryType='arraybuffer';ws.onopen=()=>{setConnection(true,'ESP32 Wi-Fi connected');$('modeText').textContent='Wi-Fi data stream';$('wifiMode').classList.add('active');$('usbMode').classList.remove('active')};ws.onmessage=e=>{if(typeof e.data==='string')parseWifiMessage(e.data)};ws.onerror=()=>addAlert('Wi-Fi connection error');ws.onclose=()=>setConnection(false,'Wi-Fi disconnected')}
async function connectUSB(){disconnectAll();if(!('serial' in navigator)){alert('Web Serial is supported in Chrome/Edge on desktop/laptop.');return}try{port=await navigator.serial.requestPort();await port.open({baudRate:115200});setConnection(true,'ESP32 USB connected');$('modeText').textContent='USB serial data stream';$('usbMode').classList.add('active');$('wifiMode').classList.remove('active');keepReading=true;reader=port.readable.getReader();const dec=new TextDecoder();while(keepReading){const r=await reader.read();if(r.done)break;serialBuffer+=dec.decode(r.value,{stream:true});const lines=serialBuffer.split(/\r?\n/);serialBuffer=lines.pop()||'';for(const line of lines){try{parseSerialLine(line)}catch(e){console.error(e)}}}}catch(e){addAlert('USB error: '+(e.message||e));setConnection(false,'USB connection error')}finally{if(reader){try{reader.releaseLock()}catch(e){}reader=null}if(!keepReading&&port){try{await port.close()}catch(e){}port=null}}}
async function disconnectAll(){keepReading=false;if(reader){try{await reader.cancel()}catch(e){}try{reader.releaseLock()}catch(e){}reader=null}if(port){try{await port.close()}catch(e){}port=null}if(ws){try{ws.close()}catch(e){}ws=null}setConnection(false,'Disconnected')}

function clearAll(){samples=[];recordRows=[];peaks=[];rrIntervals=[];bpmHistory=[];bpm=null;lastPeakSample=-1;$('sampleCount').textContent='0';$('sampleMeta').textContent='0';$('bpm').innerHTML='-- <span class="unit">BPM</span>';$('aBpm').textContent='--';badge('bpmBadge','Waiting');badge('qualityBadge','Waiting');$('quality').textContent='Waiting';draw()}
function startRecording(){if(recording)return;recording=true;recordRows=[];events=[];recordStart=Date.now();$('recordBadge')?.classList.add('good');recordTimer=setInterval(()=>{},250)}
function stopRecording(){if(!recording)return;recording=false;clearInterval(recordTimer);const session={date:new Date().toISOString(),label:$('sessionLabel').value||'ECG Session',samples:recordRows.slice(),avgBpm:bpm,temp:temperature,events:events.slice()};const old=JSON.parse(localStorage.getItem('ecgSessions')||'[]');old.unshift(session);localStorage.setItem('ecgSessions',JSON.stringify(old.slice(0,20)));renderSessions()}
function addEvent(){if(!recording){$('eventStatus').textContent='Start recording first';return}events.push({time:Date.now(),note:$('eventNote').value||'Event'});$('eventStatus').textContent='Event added';$('eventNote').value=''}

function renderAnalysis(){const peaksCount=peaks.length;$('peakCount').textContent=peaksCount;const mean=rrIntervals.length?rrIntervals.reduce((a,b)=>a+b,0)/rrIntervals.length:null;const diffs=rrIntervals.slice(1).map((x,i)=>x-rrIntervals[i]);const rmssd=diffs.length?Math.sqrt(diffs.reduce((a,b)=>a+b*b,0)/diffs.length):null;$('rrMean').textContent=mean?Math.round(mean)+' ms':'--';$('rmssd').textContent=rmssd?Math.round(rmssd)+' ms':'--';$('rrTable').innerHTML=rrIntervals.slice(-20).reverse().map((x,i)=>`<tr><td>${i+1}</td><td>${Math.round(x)}</td><td>${Math.round(60000/x)}</td></tr>`).join('')||'<tr><td colspan="3" class="muted">R-R data will appear when R-peaks are available.</td></tr>'}

function saveForm(prefix){const obj={};document.querySelectorAll(`#page-${prefix} input,#page-${prefix} textarea,#page-${prefix} select`).forEach(e=>obj[e.id]=e.value);localStorage.setItem('ecg_'+prefix,JSON.stringify(obj))}
function loadForm(prefix){const obj=JSON.parse(localStorage.getItem('ecg_'+prefix)||'{}');Object.entries(obj).forEach(([id,v])=>{if($(id))$(id).value=v})}
function photoInput(inputId,imgId,key){$(inputId).onchange=e=>{const f=e.target.files[0];if(!f)return;const r=new FileReader();r.onload=()=>{$(imgId).src=r.result;localStorage.setItem(key,r.result)};r.readAsDataURL(f)};const s=localStorage.getItem(key);if(s)$(imgId).src=s}
loadForm('patient');loadForm('doctor');photoInput('patientPhotoInput','patientPhoto','ecg_patient_photo');photoInput('doctorPhotoInput','doctorPhoto','ecg_doctor_photo');

function renderSessions(){const s=JSON.parse(localStorage.getItem('ecgSessions')||'[]');$('sessionTable').innerHTML=s.map((x,i)=>`<tr><td>${new Date(x.date).toLocaleString()}</td><td>${x.label}</td><td>${x.samples?.length||0}</td><td>${x.avgBpm?Math.round(x.avgBpm):'--'}</td><td>${x.temp!=null?Number(x.temp).toFixed(1)+' °C':'--'}</td><td><button class="btn small" onclick="loadSession(${i})">View</button></td></tr>`).join('')||'<tr><td colspan="6" class="muted">No saved sessions.</td></tr>'}
window.loadSession=i=>{const s=JSON.parse(localStorage.getItem('ecgSessions')||'[]')[i];if(!s)return;samples=(s.samples||[]).map(x=>Number(x.ecg));temperature=s.temp??null;bpm=s.avgBpm??null;draw();updateBpm(bpm);alert('Loaded '+s.label)}
function csvData(){return 'timestamp_ms,ecg_adc,lead_off\n'+recordRows.map(r=>`${r.t},${r.ecg},${r.leadOff}`).join('\n')}
function download(name,text,type){const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([text],{type}));a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000)}
function exportCSV(){download('ecg_recording.csv',csvData(),'text/csv')}
function exportJSON(){download('ecg_recording.json',JSON.stringify({patient:JSON.parse(localStorage.getItem('ecg_patient')||'{}'),doctor:JSON.parse(localStorage.getItem('ecg_doctor')||'{}'),samples:recordRows,temperature,bpm,events},null,2),'application/json')}

function waveformDataURL(){const c=document.createElement('canvas');c.width=1200;c.height=260;const x=c.getContext('2d');x.fillStyle='#fff';x.fillRect(0,0,c.width,c.height);x.strokeStyle='#d33';x.lineWidth=1;x.beginPath();const data=samples.slice(-1200);if(data.length>1){let mn=Math.min(...data),mx=Math.max(...data),sp=Math.max(1,mx-mn);data.forEach((v,i)=>{const xx=10+i*(1180/(data.length-1)),yy=245-(v-mn)/sp*230;i?x.lineTo(xx,yy):x.moveTo(xx,yy)});x.stroke()}return c.toDataURL('image/png')}

function renderReport(){const p=JSON.parse(localStorage.getItem('ecg_patient')||'{}'),d=JSON.parse(localStorage.getItem('ecg_doctor')||'{}');const imgP=localStorage.getItem('ecg_patient_photo')||'',imgD=localStorage.getItem('ecg_doctor_photo')||'';const wave=waveformDataURL();$('reportContent').innerHTML=`<h2>ECG Monitoring Report</h2><p><b>Date:</b> ${new Date().toLocaleString()}</p><div class="photos">${imgP?`<div><b>Patient</b><br><img src="${imgP}"></div>`:''}${imgD?`<div><b>Doctor</b><br><img src="${imgD}"></div>`:''}</div><table><tr><th>Patient</th><td>${p.patientName||'--'}</td></tr><tr><th>Patient ID</th><td>${p.patientId||'--'}</td></tr><tr><th>Doctor</th><td>${d.doctorName||'--'}</td></tr><tr><th>Specialty</th><td>${d.doctorSpecialty||'--'}</td></tr><tr><th>ECG BPM</th><td>${bpm?Math.round(bpm):'--'}</td></tr><tr><th>Temperature</th><td>${temperature!=null?Number(temperature).toFixed(2)+' °C':'--'}</td></tr><tr><th>Samples</th><td>${recordRows.length}</td></tr><tr><th>Lead status</th><td>${leadOff?'Lead off':'OK'}</td></tr></table><h3>ECG waveform</h3><img class="wave" src="${wave}"><p><b>Important:</b> Educational monitoring prototype. The report is not a medical diagnosis and must not be used as a clinical device without appropriate validation, electrical safety testing, calibration and regulatory review.</p>`}

function printReport(){renderReport();const w=window.open('','_blank');w.document.write(`<html><head><title>ECG Report</title><style>body{font-family:Arial;padding:30px}table{border-collapse:collapse;width:100%}td,th{border:1px solid #aaa;padding:8px;text-align:left}.photos{display:flex;gap:20px}.photos img{max-width:130px;max-height:130px}.wave{width:100%;max-height:260px}</style></head><body>${$('reportContent').innerHTML}</body></html>`);w.document.close();w.focus();w.print()}
function emailDoctor(){const d=JSON.parse(localStorage.getItem('ecg_doctor')||'{}'),p=JSON.parse(localStorage.getItem('ecg_patient')||'{}');if(!d.doctorContact){alert('Enter the doctor email in Doctor information first.');return}const subject=encodeURIComponent('ECG Monitoring Report — '+(p.patientName||'Patient'));const body=encodeURIComponent(`ECG monitoring report\nPatient: ${p.patientName||'--'}\nPatient ID: ${p.patientId||'--'}\nECG BPM: ${bpm?Math.round(bpm):'--'}\nTemperature: ${temperature!=null?Number(temperature).toFixed(2)+' °C':'--'}\n\nThe report can be printed/saved as PDF from the Reports page.`);location.href=`mailto:${d.doctorContact}?subject=${subject}&body=${body}`}

$('wifiBtn').onclick=connectWiFi;$('usbBtn').onclick=connectUSB;$('disconnectBtn').onclick=disconnectAll;$('clearBtn').onclick=clearAll;$('wifiMode').onclick=connectWiFi;$('usbMode').onclick=connectUSB;$('gridBtn').onclick=()=>{grid=!grid;draw()};$('peaksBtn').onclick=()=>{showPeaks=!showPeaks;draw()};$('startRec').onclick=startRecording;$('stopRec').onclick=stopRecording;$('eventBtn').onclick=addEvent;$('savePatient').onclick=()=>saveForm('patient');$('saveDoctor').onclick=()=>saveForm('doctor');$('clearSessions').onclick=()=>{localStorage.removeItem('ecgSessions');renderSessions()};$('printReport').onclick=printReport;$('emailDoctor').onclick=emailDoctor;$('csvBtn').onclick=exportCSV;$('jsonBtn').onclick=exportJSON;
renderSessions();renderAlerts();renderAnalysis();draw();
</script>
</body></html>

)HTML";

// ---------- Acquisition state ----------
uint32_t nextSampleUs = 0;
uint32_t lastSensorMs = 0;
uint16_t batch[ECG_BATCH];
uint8_t batchCount = 0;
uint32_t sampleIndex = 0;

float temperatureC = NAN;
float bpm = NAN;
bool beatEvent = false;
int8_t beatOffsetInBatch = -1;
uint32_t buzzerOffUs = 0;

// ---------- ECG beat detector ----------
// The AD8232 module already performs analog conditioning. This detector adds
// a modest digital band-pass and adaptive threshold for R-peak timing.
// It is intentionally conservative and is NOT a clinical ECG algorithm.

struct OnePole {
  float y = 0;
};

OnePole hpState, lpState;
float hpPrevX = 0;
float lpPrev = 0;

float dcEstimate = 0;
float prevBand = 0;
float prevDiff = 0;
float integ = 0;
float noiseLevel = 1;
float signalLevel = 5;

uint32_t lastBeatSample = 0;
bool haveBeat = false;

constexpr float HP_FC = 0.7f;
constexpr float LP_FC = 35.0f;
constexpr float INTEGRATION_SEC = 0.12f;
constexpr float REFRACTORY_SEC = 0.28f;
constexpr float MIN_RR_SEC = 0.30f;
constexpr float MAX_RR_SEC = 2.20f;

float highPass(float x) {
  // 1st-order high-pass: y[n] = a*(y[n-1] + x[n] - x[n-1])
  const float rc = 1.0f / (2.0f * PI * HP_FC);
  const float dt = 1.0f / FS;
  const float a = rc / (rc + dt);
  hpState.y = a * (hpState.y + x - hpPrevX);
  hpPrevX = x;
  return hpState.y;
}

float lowPass(float x) {
  // 1st-order low-pass.
  const float rc = 1.0f / (2.0f * PI * LP_FC);
  const float dt = 1.0f / FS;
  const float a = dt / (rc + dt);
  lpPrev += a * (x - lpPrev);
  return lpPrev;
}

float movingIntegral(float x) {
  // Exponential approximation to a ~120 ms moving integrator.
  const float alpha = 1.0f / (FS * INTEGRATION_SEC);
  integ += alpha * (x - integ);
  return integ;
}

void triggerBeat(uint32_t idx, int8_t batchOffset) {
  beatEvent = true;
  beatOffsetInBatch = batchOffset;

  digitalWrite(BUZZER_PIN, HIGH);
  // Non-blocking 28 ms pulse. The acquisition loop must never pause for the buzzer.
  buzzerOffUs = micros() + 28000UL;

  if (haveBeat) {
    uint32_t rrSamples = idx - lastBeatSample;
    float rrSec = (float)rrSamples / FS;
    if (rrSec >= MIN_RR_SEC && rrSec <= MAX_RR_SEC) {
      float instant = 60.0f / rrSec;
      if (!isfinite(bpm)) bpm = instant;
      else bpm = 0.70f * bpm + 0.30f * instant;
    }
  }
  lastBeatSample = idx;
  haveBeat = true;
  Serial.print("P,");
  Serial.print(idx);
  Serial.print(",");
  Serial.println(isfinite(bpm) ? String(bpm, 1) : "nan");
}

void processECG(uint16_t raw, int8_t batchOffset) {
  // Lead-off is handled separately. Don't learn a beat from a disconnected lead.
  bool leadOff = digitalRead(LO_MINUS_PIN) || digitalRead(LO_PLUS_PIN);
  if (leadOff) {
    haveBeat = false;
    bpm = NAN;
    return;
  }

  float x = (float)raw;
  float hp = highPass(x);
  float band = lowPass(hp);

  // Differentiate and square: emphasizes QRS slopes.
  float diff = band - prevBand;
  prevBand = band;
  float energy = diff * diff;

  float qrs = movingIntegral(energy);

  // Slowly track the signal/noise floor.
  if (qrs < signalLevel * 0.5f) noiseLevel = 0.995f * noiseLevel + 0.005f * qrs;
  else signalLevel = 0.995f * signalLevel + 0.005f * qrs;

  float threshold = noiseLevel + 0.28f * max(1.0f, signalLevel - noiseLevel);

  static bool above = false;
  uint32_t idx = sampleIndex;

  if (!above && qrs > threshold && qrs > 2.0f * noiseLevel) {
    uint32_t since = haveBeat ? (idx - lastBeatSample) : 999999UL;
    if (since >= (uint32_t)(REFRACTORY_SEC * FS)) {
      triggerBeat(idx, batchOffset);
      above = true;
    }
  } else if (above && qrs < threshold * 0.75f) {
    above = false;
  }

  (void)prevDiff;
}

float readTemperatureC() {
  uint32_t mv = analogReadMilliVolts(TEMP_PIN);
  float v = mv / 1000.0f;

  // Guard against open/short conditions.
  if (v <= 0.02f || v >= 3.28f) return NAN;

  float rNtc = R_FIXED * (v / (3.3f - v));
  if (rNtc <= 0.0f || !isfinite(rNtc)) return NAN;

  float invT = (1.0f / T_NOMINAL_K) + (log(rNtc / R_NOMINAL) / NTC_BETA);
  float tK = 1.0f / invT;
  float tC = tK - 273.15f;

  if (tC < -40.0f || tC > 125.0f) return NAN;
  return tC;
}

void sendBatchToClients() {
  if (batchCount == 0) return;

  // Text format: B,count,startSample,beatOffset,leadOff,adc0,adc1,...
  // Batch reduces Wi-Fi/WebSocket overhead while preserving the 250-Hz stream.
  String msg;
  msg.reserve(120);
  msg += "B,";
  msg += String(batchCount);
  msg += ",";
  msg += String(sampleIndex - batchCount);
  msg += ",";
  msg += String(beatEvent ? beatOffsetInBatch : -1);
  msg += ",";

  bool leadOff = digitalRead(LO_MINUS_PIN) || digitalRead(LO_PLUS_PIN);
  msg += leadOff ? "1" : "0";

  for (uint8_t i = 0; i < batchCount; ++i) {
    msg += ",";
    msg += String(batch[i]);
  }

  wsServer.broadcastTXT(msg);
  batchCount = 0;
  beatEvent = false;
  beatOffsetInBatch = -1;
}

void sendSensorPacket() {
  temperatureC = readTemperatureC();

  String msg = "S,";
  msg += isfinite(temperatureC) ? String(temperatureC, 2) : "nan";
  msg += ",";
  msg += isfinite(bpm) ? String(bpm, 1) : "nan";
  msg += ",";
  msg += String(sampleIndex);
  msg += ",";
  msg += String(WiFi.softAPgetStationNum());

  wsServer.broadcastTXT(msg);

  // USB serial sensor packet.
  Serial.print("S,");
  Serial.print(isfinite(temperatureC) ? String(temperatureC, 2) : "nan");
  Serial.print(",");
  Serial.print(isfinite(bpm) ? String(bpm, 1) : "nan");
  Serial.print(",");
  Serial.println(sampleIndex);
}

void sendSerialBatch() {
  // USB format: one ECG sample per line. 250 lines/s at 115200 is safe.
  // The browser Web Serial parser consumes these without affecting Wi-Fi.
  // Batch is not used on USB because line framing is convenient and robust.
  // This function is intentionally empty; samples are printed immediately.
}

void wsEvent(uint8_t client, WStype_t type, uint8_t* payload, size_t length) {
  if (type == WStype_CONNECTED) {
    IPAddress ip = wsServer.remoteIP(client);
    Serial.printf("WS client %u connected: %s\n", client, ip.toString().c_str());
    wsServer.sendTXT(client, "HELLO,ECG-MONITOR,250,12");
  } else if (type == WStype_DISCONNECTED) {
    Serial.printf("WS client %u disconnected\n", client);
  } else if (type == WStype_TEXT) {
    // Future commands can be added here without changing the ECG stream.
    (void)payload;
    (void)length;
  }
}

void setupWeb() {
  httpServer.on("/", HTTP_GET, []() {
    httpServer.send_P(200, "text/html", INDEX_HTML);
  });
  httpServer.on("/health", HTTP_GET, []() {
    httpServer.send(200, "application/json",
                    "{\"device\":\"ESP32 ECG\",\"status\":\"ok\",\"sample_rate\":250}");
  });
  httpServer.begin();

  wsServer.begin();
  wsServer.onEvent(wsEvent);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(LO_MINUS_PIN, INPUT);
  pinMode(LO_PLUS_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  analogReadResolution(12);
  analogSetPinAttenuation(ECG_PIN, ADC_11db);
  analogSetPinAttenuation(TEMP_PIN, ADC_11db);

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(AP_IP, AP_GW, AP_MASK);
  if (!WiFi.softAP(AP_SSID, AP_PASSWORD, 6, 0, 4)) {
    Serial.println("ERROR: SoftAP failed.");
  }

  setupWeb();

  Serial.println();
  Serial.println("=== ECG MONITOR ===");
  Serial.print("Wi-Fi SSID: ");
  Serial.println(AP_SSID);
  Serial.print("Wi-Fi password: ");
  Serial.println(AP_PASSWORD);
  Serial.print("Web UI: http://");
  Serial.println(WiFi.softAPIP());
  Serial.println("USB serial: 115200 baud");
  Serial.println("ECG format: E,<adc>,<leadOff>");

  nextSampleUs = micros() + SAMPLE_PERIOD_US;
  lastSensorMs = millis();
}

void loop() {
  httpServer.handleClient();
  wsServer.loop();

  uint32_t now = micros();
  if (buzzerOffUs != 0 && (int32_t)(now - buzzerOffUs) >= 0) {
    digitalWrite(BUZZER_PIN, LOW);
    buzzerOffUs = 0;
  }

  // Fixed-rate scheduler. Catch up without busy-spinning indefinitely.
  if ((int32_t)(now - nextSampleUs) >= 0) {
    nextSampleUs += SAMPLE_PERIOD_US;

    uint16_t sample = analogRead(ECG_PIN);
    bool leadOff = digitalRead(LO_MINUS_PIN) || digitalRead(LO_PLUS_PIN);

    processECG(sample, batchCount);

    // Wi-Fi batch.
    batch[batchCount++] = sample;
    if (batchCount >= ECG_BATCH) sendBatchToClients();

    // USB stream.
    Serial.print("E,");
    Serial.print(sample);
    Serial.print(",");
    Serial.println(leadOff ? 1 : 0);

    sampleIndex++;
  }

  if (millis() - lastSensorMs >= SENSOR_PERIOD_MS) {
    lastSensorMs += SENSOR_PERIOD_MS;
    sendSensorPacket();
  }
}
