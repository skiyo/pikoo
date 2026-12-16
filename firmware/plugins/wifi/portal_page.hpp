// SPDX-License-Identifier: Apache-2.0
#pragma once
namespace pikoo::wifi {
inline constexpr char Page[] = R"HTML(<!doctype html>
<html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Pikoo Wi-Fi</title>
<style>
*{box-sizing:border-box}body{background:#edf4f4;color:#102638;font:16px/1.5 system-ui,sans-serif;margin:auto;max-width:31rem;padding:18px}
section{background:white;border-radius:20px;padding:16px;margin:16px 0;box-shadow:0 5px 24px #1242}
header,div.row{display:flex;justify-content:space-between;align-items:center;gap:8px}
h1,h2,p{margin:4px 0 8px}h1{font-size:25px}h2{font-size:18px}
button,input{font:inherit;color:inherit;border:0;border-radius:13px;min-height:46px;padding:10px 14px}
button{background:#d9f6ed;color:#06534b;cursor:pointer}button:disabled{opacity:.5}
input,#join{width:100%;margin:5px 0 14px}input{background:#eff5f7}
#join{background:#106961;color:white;font-weight:bold;margin-bottom:0}
.row{border-top:1px solid #e8f0f0;padding:6px 0}span,.choose{white-space:pre-wrap;overflow-wrap:anywhere}
.choose{background:transparent;flex:1;text-align:left;padding-left:0;color:#102638}
small{color:#476270}#status{background:#112c43;border-radius:14px;color:#fff;padding:12px 16px;position:sticky;top:5px}
.remove{background:#fff1ec;color:#963423;flex-shrink:0}
</style>
<header><h1>Pikoo · Wi-Fi</h1><button id="exit">退出</button></header>
<p id="status" role="status">正在连接 Pikoo…</p>
<small>请保持连接 Pikoo 热点，即使手机提示无法上网。3 分钟无操作会退出。仅支持 2.4 GHz。</small>
<section><header><h2>附近的网络</h2><button id="scan">刷新</button></header><div id="nearby"></div></section>
<section><h2>加入网络</h2>
<label>Wi-Fi 名称<input id="ssid" autocomplete="off" autocapitalize="none" spellcheck="false"></label>
<label>密码<input id="pwd" type="password" autocomplete="new-password" placeholder="开放网络可留空"></label>
<small>获取到路由器分配的地址后才会保存。请使用无需网页登录的网络。</small>
<p id="replacement" hidden role="status"></p>
<button id="join">验证并保存</button></section>
<section><h2 id="count">已保存</h2><div id="saved"></div></section>
<script>
'use strict';
const el=id=>document.getElementById(id),msg=s=>el('status').textContent=s;
const states={idle:'选择附近的 Wi-Fi，也可以手动输入',scanning:'正在查找网络…',testing:'正在验证，手机可能短暂断开…',
saved:'已保存，Pikoo 即将关闭热点',failed:'连接失败，请核对名称、密码和信号',
storage:'无法写入，请用 USB 检查配置',removed:'已移除网络',
invalid:'请检查输入',scan_failed:'扫描失败，可手动输入或重新扫描'};
let token='',busy=false,pending=false,done=false,last='',secured=null,saved=[];
function showReplacement(){
 const tip=el('replacement'),name=el('ssid').value;
 tip.hidden=done||!name||saved.length<10||saved.includes(name);
 tip.textContent=tip.hidden?'':'验证并保存成功后，将自动移除最久未连接的网络「'+saved[saved.length-1]+'」。';
}
function choose(ap){
 el('ssid').value=ap.ssid;el('pwd').value='';secured=ap.secured;showReplacement();el('pwd').focus();
}
function row(parent,name,action,label,remove=false){
 const r=document.createElement('div');r.className='row';
 const b=document.createElement('button'),t=document.createElement(remove?'span':'small');
 b.className=remove?'remove':'choose';b.textContent=remove?label:name;t.textContent=remove?name:label;
 b.onclick=action;r.append(remove?t:b,remove?b:t);el(parent).append(r);
}
function update(s){
 token=s.token;busy=s.status==='testing'||s.status==='scanning';done=s.status==='saved';
 saved=s.saved;showReplacement();
 msg(states[s.status]||'请重试');el('count').textContent='最近连接 · '+saved.length+'/10';
 el('saved').replaceChildren();el('nearby').replaceChildren();
 for(const a of s.nearby)row('nearby',a.ssid,()=>choose(a),(a.secured?'🔒 ':'开放 ')+a.rssi+' dBm');
 for(const name of s.saved)row('saved',name,()=>{if(confirm('从 Pikoo 移除 '+name+'？'))send('forget\n'+name)},'移除',true);
 if(!s.nearby.length)el('nearby').textContent=busy?'…':'未找到附近网络';
 for(const b of document.querySelectorAll('button'))b.disabled=done||(busy&&b.id!=='exit');
}
async function sync(){
 if(done)return;
 if(!pending)try{
  const r=await fetch('/state',{cache:'no-store'});if(!r.ok)throw Error();
  const data=await r.text();if(!pending&&last!==data){update(JSON.parse(data));last=data}
 }catch{if(!done){last='';msg('请检查 Pikoo 屏幕和手机热点连接')}}
 setTimeout(sync,1000);
}
async function send(body){
 if(!token||pending||done||(busy&&body!=='exit'))return;
 pending=true;last='';msg('处理中…');
 try{
  const r=await fetch('/action',{method:'POST',headers:{'X-Pikoo':token},body});
  if(!r.ok)throw Error();
  if(body==='exit'){done=true;msg('已退出')}
  if(body.startsWith('join\n'))el('pwd').value='';
 }catch{msg('未能提交，请检查连接后重试')}
 finally{pending=false}
}
el('ssid').oninput=()=>{secured=null;showReplacement()};
el('join').onclick=()=>{
 const n=el('ssid').value,p=el('pwd').value,len=s=>new TextEncoder().encode(s).length;
 if(!n||len(n)>32||len(p)>63||((p||secured)&&len(p)<8))return alert('网络名需 1–32 字节，密码需 8–63 字节');
 if(!p&&!confirm('确认加入开放网络？'))return;
 send('join\n'+n+'\n'+p);
};
el('scan').onclick=()=>send('scan');el('exit').onclick=()=>send('exit');sync();
</script></html>)HTML";
} // namespace pikoo::wifi
