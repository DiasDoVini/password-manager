#pragma once
#include <Arduino.h>

// Single-page management UI, served from flash. Kept deliberately small and
// dependency-free (vanilla JS + fetch).
static const char WEB_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Password Vault</title>
<style>
  :root{color-scheme:dark}
  *{box-sizing:border-box}
  body{font-family:system-ui,sans-serif;margin:0;background:#111;color:#eee;padding:16px}
  h1{font-size:20px;margin:0 0 16px}
  input,button,textarea{font:inherit;padding:8px;border-radius:6px;border:1px solid #444;background:#1c1c1c;color:#eee;width:100%}
  button{background:#2d6cdf;border:none;cursor:pointer;width:auto;padding:8px 14px}
  button.sec{background:#333}
  button.danger{background:#b23b3b}
  .row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
  .card{background:#1a1a1a;border:1px solid #333;border-radius:8px;padding:12px;margin-bottom:10px}
  .muted{color:#888;font-size:13px}
  label{display:block;font-size:13px;color:#aaa;margin:8px 0 2px}
  .hidden{display:none}
  code{background:#000;padding:2px 5px;border-radius:4px}
  .top{display:flex;justify-content:space-between;align-items:center;margin-bottom:16px}
</style>
</head>
<body>
<div id="login" class="hidden">
  <h1>Password Vault</h1>
  <p class="muted">Enter the PIN shown on the device screen.</p>
  <div class="row" style="max-width:260px">
    <input id="pin" type="password" inputmode="numeric" placeholder="PIN" autocomplete="off">
    <button onclick="login()">Unlock</button>
  </div>
  <p id="loginErr" class="muted" style="color:#e77"></p>
</div>

<div id="app" class="hidden">
  <div class="top">
    <h1>Password Vault</h1>
    <div class="row">
      <button class="sec" onclick="toggleSettings()">Settings</button>
      <button class="sec" onclick="logout()">Logout</button>
    </div>
  </div>

  <div id="settings" class="card hidden">
    <label>Network mode (applies next time the Web UI is started)</label>
    <select id="netMode" onchange="netModeChanged()">
      <option value="0">Own open Access Point</option>
      <option value="1">Join existing WiFi (station)</option>
    </select>
    <div id="staFields" class="hidden">
      <label>WiFi name (SSID)</label><input id="staSsid" autocomplete="off">
      <label>WiFi password</label>
      <input id="staPass" type="password" placeholder="(leave blank to keep saved)" autocomplete="off">
    </div>
    <div class="row" style="margin-top:8px">
      <button onclick="saveNet()">Save network settings</button>
    </div>
    <hr style="border-color:#333;margin:16px 0">
    <label>Change master password</label>
    <input id="newMaster" type="password" placeholder="New master password" autocomplete="off">
    <div class="row" style="margin-top:8px">
      <button onclick="changeMaster()">Update master password</button>
    </div>
    <p class="muted">Re-encrypts the whole vault under the new password.</p>
  </div>

  <div class="card">
    <label>Title</label><input id="f_title">
    <label>Username</label><input id="f_username" autocomplete="off">
    <label>Password</label><input id="f_password" autocomplete="off">
    <label>URL</label><input id="f_url">
    <label>Notes</label><textarea id="f_notes" rows="2"></textarea>
    <input id="f_index" type="hidden" value="-1">
    <div class="row" style="margin-top:10px">
      <button onclick="saveEntry()">Save</button>
      <button class="sec" onclick="clearForm()">Clear</button>
    </div>
  </div>

  <div id="list"></div>
</div>

<script>
function show(id,on){document.getElementById(id).classList.toggle('hidden',!on)}
function el(id){return document.getElementById(id)}

async function api(path,opts){
  const r=await fetch(path,opts);
  if(r.status===401){showLogin();throw new Error('unauth')}
  return r;
}
function showLogin(){show('login',true);show('app',false)}
function showApp(){show('login',false);show('app',true);load()}

async function login(){
  const pin=el('pin').value;
  const r=await fetch('/api/login',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({pin})});
  if(r.ok){el('pin').value='';el('loginErr').textContent='';showApp()}
  else{el('loginErr').textContent='Wrong PIN'}
}
async function logout(){await fetch('/api/logout',{method:'POST'});showLogin()}
function toggleSettings(){const opening=el('settings').classList.contains('hidden');show('settings',opening);if(opening)loadNet()}

function netModeChanged(){show('staFields',el('netMode').value==='1')}
async function loadNet(){
  const r=await api('/api/netcfg');const c=await r.json();
  el('netMode').value=String(c.mode);netModeChanged();
  el('staSsid').value=c.staSsid||'';
  el('staPass').placeholder=c.hasStaPass?'(leave blank to keep saved)':'WiFi password';
}
async function saveNet(){
  const body={mode:parseInt(el('netMode').value),staSsid:el('staSsid').value,staPass:el('staPass').value};
  const r=await api('/api/netcfg',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  if(r.ok){el('staPass').value='';alert('Saved. Restart the Web UI on the device (press w twice) to apply.')}
}

async function load(){
  const r=await api('/api/entries');
  const items=await r.json();
  const list=el('list');list.innerHTML='';
  if(items.length===0){list.innerHTML='<p class="muted">No entries yet.</p>'}
  items.forEach(it=>{
    const d=document.createElement('div');d.className='card';
    d.innerHTML=`<div class="row" style="justify-content:space-between">
      <div><b>${esc(it.title||'(untitled)')}</b><div class="muted">${esc(it.username||'')}</div></div>
      <div class="row">
        <button class="sec" onclick='reveal(${it.index})'>Show</button>
        <button class="sec" onclick='edit(${it.index})'>Edit</button>
        <button class="danger" onclick='del(${it.index})'>Delete</button>
      </div></div>
      <div id="rev${it.index}" class="muted hidden" style="margin-top:8px"></div>`;
    list.appendChild(d);
  });
  window._items=items;
}
function esc(s){return (s+'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}
function reveal(i){
  const it=window._items.find(x=>x.index===i);const box=el('rev'+i);
  box.innerHTML=`pass: <code>${esc(it.password)}</code>${it.url?'<br>url: '+esc(it.url):''}${it.notes?'<br>notes: '+esc(it.notes):''}`;
  show('rev'+i,box.classList.contains('hidden'));
}
function edit(i){
  const it=window._items.find(x=>x.index===i);
  el('f_title').value=it.title;el('f_username').value=it.username;el('f_password').value=it.password;
  el('f_url').value=it.url;el('f_notes').value=it.notes;el('f_index').value=i;
  window.scrollTo(0,0);
}
function clearForm(){['f_title','f_username','f_password','f_url','f_notes'].forEach(x=>el(x).value='');el('f_index').value='-1'}
async function saveEntry(){
  const body={index:parseInt(el('f_index').value),title:el('f_title').value,username:el('f_username').value,
    password:el('f_password').value,url:el('f_url').value,notes:el('f_notes').value};
  await api('/api/save',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)});
  clearForm();load();
}
async function del(i){
  if(!confirm('Delete this entry?'))return;
  await api('/api/delete',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({index:i})});
  load();
}
async function changeMaster(){
  const p=el('newMaster').value;
  if(!p){alert('Enter a new password');return}
  if(!confirm('Change the master password?'))return;
  const r=await api('/api/changemaster',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({master:p})});
  if(r.ok){el('newMaster').value='';alert('Master password updated')}
}

// Probe auth on load.
(async()=>{try{const r=await fetch('/api/entries');if(r.ok){showApp()}else{showLogin()}}catch(e){showLogin()}})();
</script>
</body>
</html>)HTML";
