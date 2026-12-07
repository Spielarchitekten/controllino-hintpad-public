/*
   Settings web page served by the Controllino (MAXI / MEGA only)
   stored in flash (PROGMEM), talks to /cfg, /state and /test
*/

#pragma once
#include <Arduino.h>

const char SETTINGS_PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Controllino Settings</title>
<style>
body{font:14px system-ui,sans-serif;margin:0;background:#f3f4f6;color:#1f2328}
main{max-width:860px;margin:auto;padding:12px 16px}
h1{font-size:19px;margin:8px 0 14px}h2{font-size:15px;margin:0 0 10px}
section{background:#fff;border-radius:8px;padding:14px;margin-bottom:12px;box-shadow:0 1px 2px #0002}
table{width:100%;border-collapse:collapse}td,th{padding:3px;text-align:left;font-weight:500;vertical-align:middle}
th{font-size:12px;color:#666}td:first-child{white-space:nowrap}
input,select{width:100%;box-sizing:border-box;padding:5px;font:inherit;border:1px solid #ccc;border-radius:4px}
.g{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:8px}
label{display:block;font-size:12px;color:#666;margin-bottom:2px}
.io span{display:inline-block;min-width:36px;margin:2px;padding:2px 5px;border-radius:4px;background:#e4e6ea;font-size:12px;text-align:center}
.n{width:96px}
.io .on{background:#1f883d;color:#fff}
button{padding:6px 12px;font:inherit;cursor:pointer;border:1px solid #bbb;border-radius:4px;background:#fff}
.p{background:#0969da;color:#fff;border-color:#0969da}
.bar{position:sticky;bottom:0;background:#f3f4f6;padding:10px 0}
small,p{color:#666;font-size:12px}code{background:#eef;padding:0 3px}
input[type=checkbox]{width:auto;vertical-align:middle}.q{white-space:nowrap;font-size:12px;color:#444}
summary{cursor:pointer;font-weight:600;padding:4px 0}details[open] summary{margin-bottom:6px}
</style></head><body><main>
<h1>Controllino &#8644; Hintpad</h1>
<section><h2>Live status</h2><div id=st class=io>loading&hellip;</div></section>
<section><h2>Network</h2><div class=g>
<div><label>Mode</label><select id=dhcp><option value=1>DHCP</option><option value=0>Static IP</option></select></div>
<div><label>IP (static / DHCP fallback)</label><input id=ip></div><div><label>Subnet mask</label><input id=mask></div>
<div><label>Gateway</label><input id=gw></div><div><label>DNS</label><input id=dns></div></div>
<p id=ni></p></section>
<section><h2>Inputs &rarr; Hintpad room events</h2><div class=g>
<div><label>Hintpad IP (empty = automatic)</label><input id=hp></div><div><label>Port</label><input id=port></div>
<div><label>Origin name</label><input id=org maxlength=31></div></div>
<p id=hpi></p>
<p>Every input change is sent as <code>POST /api/external-logs</code> with the same text as on the serial port (e.g. <code>[A0,1]</code>) as <code>content</code>. <code>&lt;RESET CONTROLLINO&gt;</code> sends all input states.</p>
<details><summary>Inputs: custom texts, debounce, short-pulse mode</summary>
<p>Empty text = default (grey). <b>Debounce</b>: how long an input must stay stable before a change is reported (default 250&nbsp;ms, 0&ndash;5000). <b>Short pulses</b> (IN0/IN1 only, off by default): read via hardware interrupt, a change is reported at once and even very short pulses are caught; the debounce time is then a lockout after each change.</p>
<table id=ins><tr><th>Input<th>Text on HIGH<th>Text on LOW<th class=n>Debounce ms</table></details></section>
<section><h2>Hintpad outgoing room events &rarr; Outputs</h2>
<p>In Hintpad, point the outgoing room event to <code>POST http://<span id=me></span>/</code>. These texts in the body always work: <code>[R0,1]</code> / <code>[D3,0]</code> switch an output on / off (same text as on the serial port), and serial commands such as <code>&lt;22,1&gt;</code>.</p>
<p><b>Custom rules</b> (optional): every rule whose trigger text appears in the request body (or URL) is executed.</p>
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
async function load(){C=await(await fetch('/cfg')).json();F.forEach(k=>$(k).value=C[k]);
$('me').textContent=C.cur;$('hpi').textContent=C.hp?'Events go to '+C.hp+' (manual).':C.hpa?'Hintpad detected automatically: '+C.hpa+'. Leave the field empty to keep it automatic.':'Automatic: the device that sends the first command to this Controllino is used as Hintpad.';$('ni').textContent=`Current IP ${C.cur} · MAC ${C.mac} · Model ${['','MINI','MAXI','MEGA'][C.model]} · v${C.ver}`;
C.ins.forEach(i=>{$('ins').insertRow().innerHTML=`<td>${i[0]}<td>${I(i[1],'['+i[0]+',1]')}<td>${I(i[2],'['+i[0]+',0]')}<td><input type=number min=0 max=5000 value=${i[3]}>${i[4]<0?'':`<label class=q><input type=checkbox${i[4]?' checked':''}> short pulses</label>`}`});
C.ev.forEach(row);if(!C.ev.length)row();st()}
async function save(){let p=new URLSearchParams();F.forEach(k=>p.append(k,$(k).value.trim()));
[...$('ins').rows].slice(1).forEach((r,i)=>{let v=r.querySelectorAll('input');p.append('ih'+i,v[0].value);p.append('il'+i,v[1].value);p.append('id'+i,v[2].value);if(v[3])p.append('iq'+i,v[3].checked?1:0)});
let rs=[...$('ev').rows].slice(1).filter(r=>r.querySelector('input').value);
for(let i=0;i<N;i++){let f=rs[i]?rs[i].querySelectorAll('input,select'):0;
p.append('et'+i,f?f[0].value:'');p.append('eo'+i,f?f[1].value:'');p.append('ea'+i,f?f[2].value:0);p.append('em'+i,f?f[3].value:0)}
try{let r=await(await fetch('/cfg',{method:'POST',body:p})).json();
msg(r.reinit?'Saved. Network restarts – reload the page at the new IP.':'Saved ✓')}catch(e){msg('Save failed')}}
async function tst(){msg('sending…');try{let r=await(await fetch('/test',{method:'POST'})).json();
msg(r.ok?'Test event sent ✓':'Hintpad not reachable (saved settings used)')}catch(e){msg('Error')}}
async function st(){try{let s=await(await fetch('/state')).json(),b=(a,n)=>a.map((v,i)=>`<span class=${v?'on':''}>${n[i]}</span>`).join('');
$('st').innerHTML=b(s.in,C.ins.map(i=>i[0]))+'<br>'+b(s.out,C.outs)}catch(e){}setTimeout(st,1500)}
load();
</script></body></html>)rawliteral";
