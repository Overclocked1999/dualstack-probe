// Live dashboard served at "/". It polls /status.json, so it works unchanged
// when opened from a file during development (point it at ?src=http://probe/status.json).
#pragma once
#include <pgmspace.h>

static const char DASHBOARD_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>dualstack-probe</title>
<style>
:root{--bg:#0b0e12;--panel:#11161d;--line:#1f2731;--text:#d7dde4;--muted:#7d8894;--ok:#4ade80;--warn:#fbbf24;--bad:#f87171;--v6:#38bdf8;--mono:ui-monospace,Consolas,monospace}
*{box-sizing:border-box;margin:0;padding:0}body{background:var(--bg);color:var(--text);font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;line-height:1.5;padding:28px 18px}
.wrap{max-width:980px;margin:0 auto}h1{font-family:var(--mono);font-size:1.2rem}h1 span{color:var(--ok)}
.sub{color:var(--muted);font-family:var(--mono);font-size:.82rem;margin-top:4px}
.net{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:10px;margin:20px 0}
.kv{background:var(--panel);border:1px solid var(--line);border-radius:10px;padding:10px 14px}.kv b{display:block;font-family:var(--mono);font-size:.72rem;color:var(--muted);text-transform:uppercase;letter-spacing:.08em}.kv span{font-family:var(--mono);font-size:.9rem;overflow-wrap:anywhere}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(300px,100%),1fr));gap:14px}
.t{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:16px}.t h2{font-family:var(--mono);font-size:1rem;overflow-wrap:anywhere}.t h2 small{color:var(--muted);font-weight:400}
.v{display:inline-block;margin:8px 0 12px;font-family:var(--mono);font-size:.75rem;padding:3px 10px;border-radius:999px;border:1px solid}
.v.ok{color:var(--ok);border-color:rgba(74,222,128,.4)}.v.warn{color:var(--warn);border-color:rgba(251,191,36,.4)}.v.bad{color:var(--bad);border-color:rgba(248,113,113,.4)}.v.wait{color:var(--muted);border-color:var(--line)}
.fam{display:grid;grid-template-columns:52px 1fr auto;gap:4px 10px;align-items:center;font-family:var(--mono);font-size:.82rem;padding:6px 0;border-top:1px solid var(--line)}
.dot{width:9px;height:9px;border-radius:50%;display:inline-block;margin-right:6px}.up{background:var(--ok);box-shadow:0 0 8px var(--ok)}.down{background:var(--bad)}.none{background:#3a4552}
.addr{color:var(--muted);font-size:.74rem;overflow-wrap:anywhere;grid-column:2/4}.err{color:var(--bad);font-size:.74rem;grid-column:1/4}
.rate{color:var(--muted)}footer{margin-top:26px;color:var(--muted);font-family:var(--mono);font-size:.75rem}footer a{color:var(--v6)}
</style></head><body><div class="wrap">
<h1>dualstack<span>-probe</span> <span id="name" style="color:var(--text)"></span></h1>
<div class="sub" id="sub">loading…</div>
<div class="net" id="net"></div>
<div class="grid" id="targets"></div>
<footer><a href="status.json">status.json</a> · <a href="metrics">metrics</a> · refreshes every 10 s</footer>
</div>
<script>
const src=new URLSearchParams(location.search).get('src')||'status.json';
const esc=s=>String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const cls={'dual-stack':'ok','ipv4-only':'warn','ipv6-only':'warn','ipv6-broken':'bad','ipv4-broken':'bad','unreachable':'bad'};
const dur=s=>s<120?s+' s':s<7200?Math.round(s/60)+' min':Math.round(s/3600)+' h';
function fam(label,f){
  const state=!f.addresses.length?'none':f.ok?'up':'down';
  const right=!f.addresses.length?'no records':f.ok?f.ms+' ms':'failed';
  const rate=f.successRate==null?'':' <span class="rate">'+f.successRate+'%</span>';
  return '<div class="fam"><span><i class="dot '+state+'"></i>'+label+'</span><span>'+esc(right)+rate+'</span><span></span>'+
    (f.addresses.length?'<span></span><span class="addr">'+f.addresses.map(esc).join(', ')+'</span>':'')+
    (f.error&&!f.ok?'<span class="err">'+esc(f.error)+'</span>':'')+'</div>';
}
async function load(){
  try{
    const s=await (await fetch(src,{cache:'no-store'})).json();
    document.getElementById('name').textContent='· '+s.probe;
    document.getElementById('sub').textContent='firmware '+s.firmware+' · up '+dur(s.uptimeS)+' · '+(s.lastCheckS==null?'first check running…':'last check '+dur(Math.max(0,s.uptimeS-s.lastCheckS))+' ago')+' · every '+s.intervalS+' s';
    const n=s.network;
    document.getElementById('net').innerHTML=[['Wi-Fi',n.ssid+' ('+n.rssi+' dBm)'],['IPv4',n.ipv4],['IPv6 global',n.ipv6Global.join(', ')||'none (no IPv6 route)'],['IPv6 link-local',n.ipv6LinkLocal]]
      .map(([k,v])=>'<div class="kv"><b>'+k+'</b><span>'+esc(v)+'</span></div>').join('');
    document.getElementById('targets').innerHTML=s.targets.map(t=>'<div class="t"><h2>'+esc(t.host)+' <small>:'+t.port+'</small></h2>'+
      '<span class="v '+(t.checked?cls[t.verdict]:'wait')+'">'+esc(t.checked?t.verdict:'waiting for first check')+'</span>'+
      (t.checked?fam('IPv4',t.ipv4)+fam('IPv6',t.ipv6):'')+'</div>').join('');
  }catch(e){document.getElementById('sub').textContent='could not reach the probe: '+e.message}
}
load();setInterval(load,10000);
</script></body></html>)HTML";
