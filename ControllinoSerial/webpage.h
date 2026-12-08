/*
   Web pages served by the Controllino (MAXI / MEGA only), stored in flash (PROGMEM)
   - SETTINGS_PAGE  GET /      talks to /cfg, /state and /test
   - HELP_PAGE      GET /help  how to use the Ethernet features
*/

#pragma once
#include <Arduino.h>

const char SETTINGS_PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Controllino Settings</title>
<style>
body{font:14px system-ui,sans-serif;margin:0;background:#f3f4f6;color:#1f2328}
main{max-width:860px;margin:auto;padding:12px 16px}
header{display:flex;align-items:center;justify-content:space-between;margin:8px 0 14px}
h1{font-size:19px;margin:0}h2{font-size:15px;margin:0 0 10px}h3{font-size:13px;margin:14px 0 6px}
.h{display:inline-flex;align-items:center;justify-content:center;width:30px;height:30px;border-radius:50%;background:#0969da;color:#fff;font-weight:700;text-decoration:none}
section{background:#fff;border-radius:8px;padding:14px;margin-bottom:12px;box-shadow:0 1px 2px #0002}
table{width:100%;border-collapse:collapse}td,th{padding:3px;text-align:left;font-weight:500;vertical-align:middle}
th{font-size:12px;color:#666}td:first-child{white-space:nowrap}
input,select{width:100%;box-sizing:border-box;padding:5px;font:inherit;border:1px solid #ccc;border-radius:4px}
.g{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:8px}
label{display:block;font-size:12px;color:#666;margin-bottom:2px}
.io{display:grid;gap:10px}
.io>div{border-radius:6px;padding:8px 10px;border-left:4px solid}
.io b{display:block;font-size:12px;margin-bottom:4px}
.io span{display:inline-block;min-width:36px;margin:2px;padding:2px 5px;border-radius:4px;font-size:12px;text-align:center}
.gi{background:#eef4ff;border-color:#0969da!important}.gi b{color:#0550ae}.gi span{background:#d6e4fb}.gi .on{background:#0969da;color:#fff}
.go{background:#fff6e5;border-color:#d4a72c!important}.go b{color:#7d4e00}.go span{background:#f5e3bd}.go .on{background:#e5830e;color:#fff}
.go span{cursor:pointer;user-select:none;border:1px solid transparent}.go span:hover{border-color:#bf6b00}.go i{font-weight:400;font-style:normal;color:#9a6b1f}
.dg{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:6px}
.di{display:flex;align-items:center;flex-wrap:wrap;gap:4px 6px;background:#f6f8fa;border-radius:4px;padding:4px 8px;font-size:12px;color:#555}
.di b{width:30px;color:#1f2328}.di.w{grid-column:span 2}.di .q{margin-left:auto}.di input[type=number]{width:64px;padding:3px 5px}
.pf{display:flex}.pf span{white-space:nowrap;padding:5px 6px;background:#eef0f3;border:1px solid #ccc;border-right:0;border-radius:4px 0 0 4px;color:#555;font-weight:600}.pf input{border-radius:0 4px 4px 0;min-width:0}
button{padding:6px 12px;font:inherit;cursor:pointer;border:1px solid #bbb;border-radius:4px;background:#fff}
.p{background:#0969da;color:#fff;border-color:#0969da}
.bar{position:sticky;bottom:0;background:#f3f4f6;padding:10px 0}
p{color:#666;font-size:12px}
input[type=checkbox]{width:auto;vertical-align:middle;margin:0 3px 0 0}.q{display:inline-flex;align-items:center;white-space:nowrap;font-size:12px;color:#444;margin:0}
summary{cursor:pointer;font-weight:600;padding:4px 0}details[open] summary{margin-bottom:6px}
</style></head><body><main>
<header><h1>Controllino &#8644; Hintpad</h1><a class=h href="/help" title="Help">?</a></header>
<section><h2>Live status</h2><div class=io><div class=gi><b>Inputs</b><div id=si>&hellip;</div></div><div class=go><b>Outputs <i>&middot; click to switch</i></b><div id=so>&hellip;</div></div></div></section>
<section><h2>Network</h2><div class=g>
<div><label>Mode</label><select id=dhcp><option value=1>DHCP</option><option value=0>Static IP</option></select></div>
<div><label>IP (static / DHCP fallback)</label><input id=ip></div><div><label>Subnet mask</label><input id=mask></div>
<div><label>Gateway</label><input id=gw></div><div><label>DNS</label><input id=dns></div></div>
<p id=ni></p></section>
<section><h2>Inputs &rarr; Hintpad</h2><div class=g>
<div><label>Hintpad IP (empty = automatic)</label><input id=hp></div><div><label>Port</label><input id=port></div>
<div><label>Device name</label><div class=pf><span id=pre>CTRL</span><input id=org maxlength=21 placeholder="e.g. Lobby" oninput=nm()></div></div></div>
<p id=hpi></p>
<details><summary>Debounce &amp; short pulses</summary><div id=ins class=dg></div></details></section>
<section><h2>Hintpad &rarr; Outputs</h2>
<p>Commands to <b>POST http://<span id=me></span>/</b></p>
<h3>Custom rules</h3>
<table id=ev><tr><th>Trigger text<th>Output<th>Action<th>Pulse ms<th></table>
<p><button onclick=add()>+ Add rule</button></p></section>
<div class=bar><button class=p onclick=save()>Save</button> <button onclick=tst()>Send test event</button> <span id=msg></span></div>
</main><script>
let C,N=24,$=i=>document.getElementById(i),F=['dhcp','ip','mask','gw','dns','hp','port','org'],A=['Off','On','Toggle','Pulse'];
const E=s=>String(s).replace(/&/g,'&amp;').replace(/"/g,'&quot;').replace(/</g,'&lt;');
const I=(v,p)=>`<input maxlength=31 value="${E(v)}"${p?` placeholder="${p}"`:''}>`;
function row(e){e=e||['','',1,1000];let r=$('ev').insertRow();
r.innerHTML=`<td>${I(e[0])}<td><select><option value="">&ndash;</option>${C.outs.map(o=>`<option${o==e[1]?' selected':''}>${o}</option>`).join('')}</select>`+
`<td><select>${A.map((a,i)=>`<option value=${i}${i==e[2]?' selected':''}>${a}</option>`).join('')}</select>`+
`<td><input type=number min=0 max=60000 value=${e[3]}><td><button onclick="this.closest('tr').remove()">&times;</button>`}
function add(){if($('ev').rows.length<=N)row();else msg('Max. '+N+' rules')}
function msg(t){$('msg').textContent=t}
function nm(){$('pre').textContent='CTRL-'+['','MINI','MAXI','MEGA'][C.model]+($('org').value.trim()?'-':'')}
async function load(){C=await(await fetch('/cfg')).json();F.forEach(k=>$(k).value=C[k]);nm();
$('me').textContent=C.cur;$('hpi').textContent='Hintpad: '+(C.hp?C.hp+' (manual)':C.hpa?C.hpa+' (detected)':'not detected yet');$('ni').textContent=`${C.name} · Current IP ${C.cur} · MAC ${C.mac} · Model ${['','MINI','MAXI','MEGA'][C.model]} · v${C.ver}`;
$('ins').innerHTML=C.ins.map(i=>`<div class="di${i[2]<0?'':' w'}"><b>${i[0]}</b><input type=number min=0 max=5000 value=${i[1]} title="Debounce ms">ms${i[2]<0?'':`<label class=q><input type=checkbox${i[2]?' checked':''}> short pulses</label>`}</div>`).join('');
C.ev.forEach(row);if(!C.ev.length)row();st()}
async function save(){let p=new URLSearchParams();F.forEach(k=>p.append(k,$(k).value.trim()));
[...$('ins').children].forEach((r,i)=>{let v=r.querySelectorAll('input');p.append('id'+i,v[0].value);if(v[1])p.append('iq'+i,v[1].checked?1:0)});
let rs=[...$('ev').rows].slice(1).filter(r=>r.querySelector('input').value);
for(let i=0;i<N;i++){let f=rs[i]?rs[i].querySelectorAll('input,select'):0;
p.append('et'+i,f?f[0].value:'');p.append('eo'+i,f?f[1].value:'');p.append('ea'+i,f?f[2].value:0);p.append('em'+i,f?f[3].value:0)}
try{let r=await(await fetch('/cfg',{method:'POST',body:p})).json();
msg(r.reinit?'Saved. Network restarts – reload the page at the new IP.':'Saved ✓')}catch(e){msg('Save failed')}}
async function tst(){msg('sending…');try{let r=await(await fetch('/test',{method:'POST'})).json();
msg(r.ok?'Test event sent ✓':'Hintpad not reachable (saved settings used)')}catch(e){msg('Error')}}
let S;
function draw(s){S=s;let b=(e,a,n,c)=>{if(e.children.length!=a.length)e.innerHTML=n.map((x,i)=>`<span${c?` onclick=sw(${i})`:''}>${x}</span>`).join('');
a.forEach((v,i)=>{let x=e.children[i];x.className=v?'on':'';if(c)x.title='switch '+(v?'off':'on')})};
b($('si'),s.in,C.ins.map(i=>i[0]));b($('so'),s.out,C.outs,1)}
async function sw(i){try{draw(await(await fetch('/set',{method:'POST',body:`[${C.outs[i]},${S.out[i]?0:1}]`})).json())}catch(e){msg('Switching failed')}}
async function st(){try{draw(await(await fetch('/state')).json())}catch(e){}setTimeout(st,1500)}
load();
</script></body></html>)rawliteral";

const char HELP_PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Controllino Help</title>
<style>
body{font:14px/1.5 system-ui,sans-serif;margin:0;background:#f3f4f6;color:#1f2328}
main{max-width:860px;margin:auto;padding:12px 16px}
header{display:flex;align-items:center;justify-content:space-between;margin:8px 0 14px}
h1{font-size:19px;margin:0}h2{font-size:15px;margin:0 0 8px}h3{font-size:13px;margin:14px 0 4px}
a.b{padding:6px 12px;border:1px solid #bbb;border-radius:4px;background:#fff;color:#1f2328;text-decoration:none}
section{background:#fff;border-radius:8px;padding:14px;margin-bottom:12px;box-shadow:0 1px 2px #0002}
p,li{margin:4px 0}ul{padding-left:20px;margin:4px 0}
code{background:#eef;padding:0 3px;border-radius:3px}
pre{background:#f6f8fa;padding:8px;border-radius:4px;overflow-x:auto;font-size:12px;margin:6px 0}
table{border-collapse:collapse;width:100%;margin:6px 0}td,th{padding:4px 6px;text-align:left;border-bottom:1px solid #eee;vertical-align:top}th{font-size:12px;color:#666}
</style></head><body><main>
<header><h1>Help</h1><a class=b href="/">&larr; Settings</a></header>

<section><h2>Quick start (plug and play)</h2>
<ul>
<li>Connect the Controllino to the LAN. It gets its IP via DHCP (fallback: the static IP from the settings).</li>
<li>Nothing has to be configured: the LAN protocol uses the same texts as the USB serial connection.</li>
<li>The device that sent the last command to the Controllino is remembered as the Hintpad (also after a restart). All input changes are sent there.</li>
<li>USB serial keeps working in parallel, unchanged.</li>
</ul></section>

<section><h2>Inputs &rarr; Hintpad</h2>
<p>Every input change is sent to Hintpad as a room event:</p>
<pre>POST http://&lt;hintpad&gt;:4010/api/external-logs
{"data":{"content":"[A3,1]","origin":"CTRL-MEGA-Lobby"}}</pre>
<ul>
<li><code>content</code> is the same text as on the serial port: <code>[A3,1]</code> = A3 is HIGH, <code>[A3,0]</code> = LOW. Hintpad treats every message from a <code>CTRL</code> origin as a Controllino input: in Hintpad (Advanced &rarr; Controllino) switch on Ethernet and assign the input to this Controllino by its device name. These messages do not appear in the Room Events panel.</li>
<li><code>&lt;RESET CONTROLLINO&gt;</code> (via USB or LAN) and the startup report the state of every input.</li>
<li><b>Hintpad IP</b>: empty = automatic (recommended). Enter an IP only to send to a fixed address. <b>Port</b> is 4010 by default.</li>
<li><b>Device name</b> is sent as <code>origin</code>. It always starts with <code>CTRL-</code> and the model, so Hintpad can identify all Controllino messages: empty = <code>CTRL-MEGA</code> / <code>CTRL-MAXI</code>, <code>Lobby</code> = <code>CTRL-MEGA-Lobby</code>.</li>
<li><b>Send test event</b> sends <code>Controllino test event</code> with the saved settings and shows whether Hintpad was reached. Hintpad only notes it in its log, not in the Room Events panel.</li>
</ul>
<h3>Debounce &amp; short pulses</h3>
<ul>
<li><b>Debounce ms</b> (default 250, 0&ndash;5000): how long an input must stay stable before a change is reported (USB and LAN). Lower it for fast, clean signals; keep it higher for mechanical contacts that bounce.</li>
<li><b>Short pulses</b> (IN0/IN1 only, off by default): the input is read via hardware interrupt. A change is reported immediately and even very short pulses are caught; the debounce time is then a lockout after each change. Off = same behaviour as all other inputs.</li>
</ul></section>

<section><h2>Hintpad &rarr; Outputs</h2>
<p>Point the Hintpad outgoing room event to <code>POST http://<span class=me></span>/</code>. The body can be any text, e.g. JSON. These texts in the body always work, without any setup:</p>
<table><tr><th>Text in body<th>Effect</tr>
<tr><td><code>[R0,1]</code> / <code>[D3,0]</code><td>switch relay R0 on / digital output D3 off (same text the serial port reports)</tr>
<tr><td><code>&lt;22,1&gt;</code><td>serial protocol with Arduino pin numbers, as before</tr>
<tr><td><code>&lt;RESET CONTROLLINO&gt;</code><td>report all input states</tr></table>
<p>Several commands in one body are all executed. The Controllino answers <code>{"ok":true,"matched":&lt;number of executed commands&gt;}</code>.</p>
<h3>Custom rules (optional)</h3>
<p>For your own texts, e.g. a body <code>{"event":"magnet_off"}</code> with the trigger text <code>magnet_off</code>. Every rule whose trigger text appears anywhere in the body (or URL) is executed. It is a partial match: <code>door</code> also matches <code>door_2</code>, so use distinct texts.</p>
<table><tr><th>Action<th>Effect</tr>
<tr><td>Off / On<td>switches the output</tr>
<tr><td>Toggle<td>inverts the output</tr>
<tr><td>Pulse<td>switches the output on and off again after <i>Pulse ms</i> (default 1000)</tr></table></section>

<section><h2>Network</h2>
<ul>
<li><b>DHCP</b>: if no DHCP server answers within a few seconds, the static IP is used.</li>
<li><b>Static IP</b>: IP, subnet mask, gateway and DNS from the settings. After saving, the network restarts; reload the page at the new IP.</li>
<li>Serial command <code>&lt;NETINFO&gt;</code> prints the IP and the Hintpad address; <code>&lt;NETRESET&gt;</code> switches back to DHCP if the Controllino can no longer be reached.</li>
<li>The settings page has no password &ndash; use the Controllino in a closed escape-room network only.</li>
</ul></section>

<section><h2>Live status</h2>
<p>Shows the current state of all <b style="color:#0550ae">inputs</b> (blue) and <b style="color:#7d4e00">outputs</b> (orange), refreshed every 1.5&nbsp;s. Highlighted = HIGH / on. Click an output to switch it on or off (for testing; the same as sending <code>[R0,1]</code> / <code>[R0,0]</code>).</p></section>

<section><h2>HTTP API</h2>
<table><tr><th>Route<th>Description</tr>
<tr><td><code>GET /</code><td>settings page</tr>
<tr><td><code>GET /help</code><td>this page</tr>
<tr><td><code>/ctrlname</code><td>the device name as plain text, e.g. <code>CTRL-MEGA-Lobby</code> (GET or POST)</tr>
<tr><td><code>GET /cfg</code> &middot; <code>POST /cfg</code><td>read (JSON) / save (form-urlencoded) the configuration</tr>
<tr><td><code>GET /state</code><td>input/output states as JSON</tr>
<tr><td><code>POST /test</code><td>send a test room event to Hintpad</tr>
<tr><td><code>POST /set</code><td>switch outputs from the live status, body e.g. <code>[R0,1]</code>; answers with the new states</tr>
<tr><td><code>POST /</code> (any other path)<td>commands from Hintpad, see above</tr></table></section>
</main><script>document.querySelectorAll('.me').forEach(e=>e.textContent=location.host)</script></body></html>)rawliteral";
