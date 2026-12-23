// =============================================================================
//  web_page.h - Trang web giam sat / dieu khien lo say (luu trong bo nho flash)
//  Mo bang dien thoai: quet ma QR tren man hinh CYD, hoac vao http://192.168.4.1
// =============================================================================
#pragma once
#include <Arduino.h>

static const char WEB_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Lò sấy nông sản</title>
<style>
:root{--bg:#0f141a;--card:#1a222c;--line:#2a3542;--tx:#eef2f6;--mut:#93a1b0;--hot:#ff8a3d;--wet:#3db8ff;--ok:#34c77b;--bad:#ff4d4f}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--tx);font:16px/1.4 system-ui,Segoe UI,Roboto,sans-serif}
main{max-width:520px;margin:0 auto;padding:14px}
h1{font-size:19px;margin:4px 0 12px;display:flex;justify-content:space-between;align-items:center}
.pill{font-size:13px;padding:5px 12px;border-radius:99px;background:var(--line)}
.pill.run{background:var(--ok);color:#04130b}.pill.fault{background:var(--bad)}.pill.done{background:var(--wet);color:#04111a}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:12px}
.card small{color:var(--mut);letter-spacing:.04em}
.big{font-size:40px;font-weight:650;line-height:1.1}.big span{font-size:18px;color:var(--mut)}
.hot .big{color:var(--hot)}.wet .big{color:var(--wet)}
.bar{height:8px;border-radius:9px;background:var(--line);overflow:hidden;margin-top:8px}.bar i{display:block;height:100%;width:0;background:var(--hot);transition:width .5s}
.bar.t i{background:var(--ok)}
label{display:block;color:var(--mut);font-size:13px;margin:10px 0 4px}
input:disabled{opacity:.5}input,select{width:100%;padding:11px;border-radius:10px;border:1px solid var(--line);background:#0f141a;color:var(--tx);font-size:16px}
button{width:100%;padding:14px;border:0;border-radius:12px;font-size:17px;font-weight:650;color:#fff;background:var(--line);margin-top:10px}
button.go{background:var(--ok);color:#04130b}button.stop{background:var(--bad)}
.row{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px}
#msg{min-height:22px;color:var(--hot);font-size:14px;margin-top:8px;text-align:center}
details{margin-top:10px}summary{color:var(--mut);cursor:pointer;padding:6px 0}
</style></head><body><main>
<h1>Lò sấy nông sản <span id="st" class="pill">…</span></h1>
<div class="grid">
 <div class="card hot"><small>NHIỆT ĐỘ</small><div class="big"><b id="t">--</b><span> °C</span></div><small>Đặt: <b id="sv">--</b> °C</small></div>
 <div class="card wet"><small>ĐỘ ẨM</small><div class="big"><b id="h">--</b><span> %</span></div><small>Kết thúc khi ≤ <b id="hs">--</b></small></div>
 <div class="card"><small>THỜI GIAN</small><div><b id="el">--:--</b> / <span id="tm">--:--</span></div><div class="bar t"><i id="bt"></i></div></div>
 <div class="card"><small>CÔNG SUẤT SƯỞI</small><div><b id="pw">0</b> %</div><div class="bar"><i id="bp"></i></div></div>
</div>
<button id="btn" onclick="run()">…</button>
<div id="msg"></div>
<div class="card" style="margin-top:10px">
 <small>THÔNG SỐ SẤY</small>
 <label>Loại nông sản</label><select id="pre" onchange="pick()"></select>
 <div class="row">
  <div><label>Nhiệt độ (°C)</label><input id="isv" type="number" min="25" max="75" step="0.5"></div>
  <div><label id="lhs">Độ ẩm (%)</label><input id="ihs" type="number" min="0" max="90"></div>
  <div><label>Thời gian (phút)</label><input id="itm" type="number" min="10" max="720" step="10"></div>
 </div>
 <button onclick="save()">LƯU THÔNG SỐ</button>
 <details><summary>PID Tuning</summary>
  <div class="row">
   <div><label>Kp (0–8)</label><input id="kp" type="number" min="0" max="8" step="0.1"></div>
   <div><label>Ki (0–0.2)</label><input id="ki" type="number" min="0" max="0.2" step="0.005"></div>
   <div><label>Kd (0–60)</label><input id="kd" type="number" min="0" max="60" step="1"></div>
  </div>
  <button onclick="pid()">LƯU PID</button>
 </details>
</div>
</main>
<script>
const $=i=>document.getElementById(i),ST=['SẴN SÀNG','ĐANG SẤY','HOÀN THÀNH','LỖI'],CL=['','run','done','fault'];
const FT=['','Lỗi cảm biến DHT22','Quá nhiệt'],DN=['','Hết thời gian','Đạt độ ẩm','Đã dừng'];
const ACK=['Đã lưu','Đang sấy – không đổi được thông số','Giá trị ngoài giới hạn','Sai định dạng','Cảm biến chưa sẵn sàng','Đang có lỗi – hãy xóa lỗi trước'];
let S=null,P=[],filled=false;
const hm=s=>{s=Math.floor(s/60);return String(Math.floor(s/60)).padStart(2,'0')+':'+String(s%60).padStart(2,'0')};
function show(m){$('msg').textContent=m;setTimeout(()=>{$('msg').textContent=''},3000)}
async function post(u,o){const r=await fetch(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(o)});const j=await r.json();show(ACK[j.ack]||'');tick();return j}
function fill(){$('isv').value=S.sv;$('ihs').value=S.hs;$('itm').value=S.tm;$('pre').value=S.preset;$('kp').value=S.kp;$('ki').value=S.ki;$('kd').value=S.kd;$('ihs').disabled=!!S.hl;if(S.hl)$('lhs').textContent='Độ ẩm (%) 🔒';filled=true}
async function tick(){try{const r=await fetch('/api/status');S=await r.json()}catch(e){$('st').textContent='MẤT KẾT NỐI';$('st').className='pill fault';return}
 $('st').textContent=S.state==3?FT[S.fault]:(S.state==2?ST[2]+' · '+DN[S.done]:ST[S.state]);$('st').className='pill '+CL[S.state];
 $('t').textContent=S.ok?S.t.toFixed(1):'--';$('h').textContent=S.ok?S.h.toFixed(1):'--';
 $('sv').textContent=S.sv.toFixed(1);$('hs').textContent=S.hs?S.hs+' %':'tắt';
 $('el').textContent=hm(S.el);$('tm').textContent=hm(S.tm*60);$('bt').style.width=Math.min(100,S.el/(S.tm*60)*100)+'%';
 $('pw').textContent=S.pwm;$('bp').style.width=S.pwm+'%';
 const b=$('btn');if(S.state==1){b.textContent='DỪNG SẤY';b.className='stop'}else if(S.state==3){b.textContent='XÓA LỖI';b.className=''}else{b.textContent='BẮT ĐẦU SẤY';b.className='go'}
 if(!filled)fill()}
function run(){post('/api/run',{v:S.state==1?0:(S.state==3?2:1)})}
function pick(){const i=+$('pre').value;if(i<P.length){$('isv').value=P[i].sv;$('ihs').value=P[i].hs;$('itm').value=P[i].tm}}
async function save(){const j=await post('/api/set',{sv:$('isv').value,hs:$('ihs').value,tm:$('itm').value,preset:$('pre').value});if(j.ack==0)filled=false}
async function pid(){const j=await post('/api/pid',{kp:$('kp').value,ki:$('ki').value,kd:$('kd').value});if(j.ack==0)filled=false}
['isv','ihs','itm'].forEach(i=>$(i).addEventListener('input',()=>{$('pre').value=255;if(S&&S.hl)$('ihs').value=S.hs}));
(async()=>{P=await(await fetch('/api/presets')).json();const s=$('pre');P.forEach((p,i)=>s.add(new Option(p.name+' ('+p.range+')',i)));s.add(new Option('Tùy chỉnh',255));tick();setInterval(tick,1000)})();
</script></body></html>)HTML";
