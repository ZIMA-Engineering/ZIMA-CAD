"use strict";
const $=id=>document.getElementById(id);
const tag=(name,text)=>{const el=document.createElement(name);if(text!=null)el.textContent=text;return el};
const button=(text,action)=>{
  const el=tag("button",text);el.type="button";el.onclick=action;return el;
};
let t,lang,me,current=".",generation=0,admin;
const expanded=new Set(),cache=new Map(),selected=new Set();
const filters=Array.from($("filters").querySelectorAll("input"));
function clearError(){ $("issue").hidden=$("error").hidden=true }
function report(code){
  const box=$($("manage").open?"issue":"error");
  box.textContent=t[code]||t.problem;box.hidden=false;
}
function reset(){
  ++generation;
  me=null;admin=null;current=".";cache.clear();expanded.clear();selected.clear();
  $("manage").close();
  $("browser").hidden=$("admin").hidden=$("logout").hidden=true;
  $("login").hidden=false;$("me").textContent="";
  for(const key of ["tree","rows","overview","crumbs","sources","devices","users","grants","path"])$(key).replaceChildren();
  for(const input of document.querySelectorAll("input"))input.value="";
}
async function api(url,data){
  try{
    const r=await fetch(url,data?{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(data)}:{});
    if(!r.ok){
      if(r.status===401)reset();
      if(url!=="/api/me")report(r.status);
      return null;
    }
    return await r.json();
  }catch{report("problem");return null}
}
function nameOf(p){
  if(p===".")return "STORAGE";
  const parent=p.includes("/")?p.slice(0,p.lastIndexOf("/")):".";
  return cache.get(parent)?.Items.find(x=>x.Path===p)?.Label??p.split("/").pop();
}
function crumbs(p){
  const parts=["."];
  if(p!==".")p.split("/").forEach((_,i,a)=>parts.push(a.slice(0,i+1).join("/")));
  return parts;
}
async function openFolder(p,refresh=false,highlight=""){
  clearError();
  const id=++generation;
  if(refresh) cache.clear();
  for(const part of crumbs(p)){
    if(part!==p&&part!==".")expanded.add(part);
    if(cache.has(part))continue;
    const value=await api("/api/list?"+new URLSearchParams({p:part,lang}));
    if(id!==generation)return;
    if(!value){
      if(me&&p!=="."){await openFolder(".",true);report(404)}
      return;
    }
    cache.set(part,value);
  }
  current=p;selected.clear();filters.forEach(input=>input.value="");
  const bar=$("crumbs");bar.replaceChildren();
  for(const path of crumbs(p)){
    if(path!==".")bar.append(tag("span","›"));
    bar.append(button(nameOf(path),()=>openFolder(path)));
  }
  $("overview").textContent=cache.get(p).Overview;
  $("overviewTab").disabled=!cache.get(p).Overview;
  view(false);renderTree();renderTable();
  if(highlight){
    const row=Array.from($("rows").rows).find(row=>row.dataset.path===highlight);
    if(!row){report(404);return}
    row.classList.add("linked");
    row.querySelector("a").focus({preventScroll:true});
    row.scrollIntoView({block:"center"});
  }
}
function renderTree(){
  function draw(parent,p){
    for(const entry of cache.get(p)?.Items??[]){
      if(!entry.Dir)continue;
      const key=entry.Path;
      const node=tag("div");node.className="node"+(key===current?" selected":"");
      const toggle=async()=>{
        if(expanded.has(key)){expanded.delete(key);renderTree();return}
        const id=generation;
        const data=cache.get(key)??await api("/api/list?"+new URLSearchParams({p:key,lang}));
        if(!data||generation!==id)return;
        expanded.add(key);cache.set(key,data);renderTree();
      };
      const label=button(entry.Label,()=>{if(current!==key)openFolder(key)});
      label.ondblclick=toggle;
      const arrow=button(expanded.has(key)?"▾":"▸",toggle);arrow.setAttribute("aria-expanded",expanded.has(key));
      node.append(arrow,label);parent.append(node);
      if(expanded.has(key)){const branch=tag("div");branch.className="branch";draw(branch,key);parent.append(branch)}
    }
  }
  $("tree").replaceChildren();draw($("tree"),".");
}
function view(overview){
  $("overview").hidden=!overview;$("files").hidden=overview;
  $("overviewTab").classList.toggle("active",overview);$("filesTab").classList.toggle("active",!overview);
}
function updateCount(){
  const checks=Array.from($("rows").querySelectorAll("input"));
  $("all").disabled=checks.length===0;
  $("all").checked=checks.length>0&&checks.every(x=>x.checked);
  $("all").indeterminate=!$("all").checked&&checks.some(x=>x.checked);
  $("count").textContent=t.selected+" "+selected.size;
  $("download").disabled=!selected.size;
}
function renderTable(){
  const rows=$("rows");rows.replaceChildren();
  const items=cache.get(current).Items.slice().sort((a,b)=>Number(b.Dir)-Number(a.Dir)||a.Label.localeCompare(b.Label,lang,{numeric:true}));
  for(const x of items){
    const type=x.Dir?t.folder:x.Name.includes(".")?x.Name.split(".").pop():"";
    const size=x.Dir?"":Intl.NumberFormat(lang,{maximumFractionDigits:2}).format(x.Size>=1048576?x.Size/1048576:x.Size>=1024?x.Size/1024:x.Size)+(x.Size>=1048576?" MiB":x.Size>=1024?" KiB":" B");
    const date=x.Dir?"":new Date(1000*x.Changed).toLocaleString(lang);
    if([x.Label,type,size,date].some((v,i)=>!v.toLowerCase().includes(filters[i].value.toLowerCase())))continue;
    const row=tag("tr"),check=tag("td"),name=tag("td"),preview=tag("td");
    row.dataset.path=x.Path;
    if(x.Level===2){
      const box=tag("input");box.type="checkbox";box.setAttribute("aria-label",x.Label);
      box.checked=selected.has(x.Path);box.onchange=()=>{box.checked?selected.add(x.Path):selected.delete(x.Path);updateCount()};
      check.append(box);
    }
    if(x.Dir)name.append(button("▸ "+x.Label,()=>openFolder(x.Path)));
    else{
      const a=tag("a",x.Label);a.href="/file?p="+encodeURIComponent(x.Path);a.download=x.Name;name.append(a);
      if(x.Thumb){const img=tag("img");img.loading="lazy";img.alt=x.Name;img.src="/thumb?p="+encodeURIComponent(x.Path);preview.append(img)}
    }
    row.append(check,name,preview,tag("td",type),tag("td",size),tag("td",date));rows.append(row);
  }
  $("empty").hidden=!!rows.children.length;updateCount();
}
$("all").onchange=()=>{
  const wanted=$("all").checked;
  for(const box of $("rows").querySelectorAll("input"))if(box.checked!==wanted)box.click();
};
$("files").onformdata=e=>{for(const p of selected)e.formData.append("p",p)};
filters.forEach(input=>input.oninput=renderTable);
$("filesTab").onclick=()=>view(false);$("overviewTab").onclick=()=>view(true);
$("refresh").onclick=()=>openFolder(current,true);$("home").onclick=()=>openFolder(".",true);
async function openLink(){
  const token=new URLSearchParams(location.hash.slice(1)).get("item");
  if(!token)return openFolder(".",true);
  const id=++generation;
  const target=await api("/api/resolve",token);
  if(id!==generation||!me)return;
  if(!target){
    const message=$("error").textContent;
    await openFolder(".",true);
    if(me){$("error").textContent=message;$("error").hidden=false}
    return;
  }
  const folder=target.Dir?target.Path:target.Path.slice(0,target.Path.lastIndexOf("/"));
  await openFolder(folder,true,target.Dir?"":target.Path);
}
window.addEventListener("hashchange",()=>{if(me)openLink()});
async function enter(){
  const u=await api("/api/me");if(!u)return;
  me=u;$("me").textContent=u.Name;
  $("browser").hidden=$("logout").hidden=false;$("admin").hidden=!u.Admin;$("login").hidden=true;
  await openLink();
}
$("login").onsubmit=async e=>{
  e.preventDefault();clearError();
  const result=await api("/api/login",{Name:$("loginName").value.trim(),Password:$("loginPass").value});
  $("loginPass").value="";if(result)await enter();
};
$("logout").onclick=async()=>{if(await api("/api/logout",{}))reset()};
const user=()=>admin.Users.find(u=>u.ID===$("users").value);
function selectAccount(){
  const a=user();$("newName").hidden=!!a;
  $("username").required=!a;$("password").value="";
  $("save").textContent=a?t.change:t.create;
  $("actions").hidden=$("rights").hidden=!a||a.Admin;
  $("disable").textContent=a?.Disabled?t.enable:t.disable;
  $("path").textContent=crumbs(current).map(nameOf).join(" / ");
  $("grant").disabled=current===".";
  $("level").value=String(a?.Grants?.[current]??2);
  $("grants").replaceChildren();
  for(const [path,v] of Object.entries(a?.Grants??{})){
    const row=tag("div");row.className="line";
    const parts=path.split("/");parts[0]=admin.Sources[parts[0]]??parts[0];
    row.append(tag("span",parts.join("/")+" · "+[t.deny,t.see,t.read][v]),
      button(t.remove,()=>mutate({Op:"grant",ID:a.ID,Folder:path,Level:-1})));
    $("grants").append(row);
  }
}
function selectSource(){
  $("sourceLine").hidden=!!$("sources").value;$("source").required=!$("sources").value;
}
async function loadAdmin(){
  const data=await api("/api/admin");if(!data)return;
  admin=data;
  const old=$("users").value,source=$("sources").value;
  $("users").replaceChildren(new Option(t.create,""));
  for(const a of data.Users.sort((a,b)=>a.Name.localeCompare(b.Name)))$("users").add(new Option(a.Name+(a.Disabled?" · "+t.disabled:""),a.ID,false,a.ID===old));
  $("sources").replaceChildren(new Option(t.newSource,""));
  for(const [id,name] of Object.entries(data.Sources))$("sources").add(new Option(name,id,false,id===source));
  $("devices").replaceChildren();
  for(const d of data.Devices){
    const row=tag("div");row.className="line";
    row.append(tag("span",[data.Sources[d.Source],d.Identity,d.Label].join(" · ")),button(t.revoke,()=>{if(confirm(t.confirm))mutate({Op:"revoke",ID:d.ID})}));
    $("devices").append(row);
  }
  selectAccount();selectSource();
}
async function mutate(action){
  clearError();$("secretLine").hidden=true;$("secret").value="";
  const result=await api("/api/admin",action);
  if(!result)return;
  if(result.Secret){$("secretLine").hidden=false;$("secret").value=result.Secret;$("manage").scrollTop=0}
  if(action.Op==="password"&&user()?.Admin){
    if(!result.Secret)reset();
    return;
  }
  await loadAdmin();
}
$("admin").onclick=async()=>{clearError();await loadAdmin();if(admin)$("manage").showModal()};
$("close").onclick=()=>$("manage").close();
$("manage").onclose=()=>{
  $("secret").value=$("password").value="";$("secretLine").hidden=true;
  if(me?.Admin)openFolder(current,true);
};
$("users").onchange=selectAccount;$("sources").onchange=selectSource;
$("generate").onchange=()=>{$("password").disabled=$("generate").checked;$("password").required=!$("generate").checked};
$("generate").onchange();
$("account").onsubmit=e=>{
  e.preventDefault();
  mutate({Op:user()?"password":"create",Name:$("username").value,ID:$("users").value,Password:$("password").value,Generate:$("generate").checked});
  $("password").value="";
};
$("remove").onclick=()=>{if(confirm(t.confirm))mutate({Op:"delete",ID:user().ID})};
$("disable").onclick=()=>mutate({Op:user().Disabled?"enable":"disable",ID:user().ID});
$("grant").onclick=()=>mutate({Op:"grant",ID:user().ID,Folder:current,Level:Number($("level").value)});
$("pair").onsubmit=e=>{e.preventDefault();mutate({Op:"pair",Name:$("source").value,Source:$("sources").value,Identity:$("identity").value})};
async function init(){
  const labels=await (await fetch("/labels.json")).json();
  $("lang").value=new URLSearchParams(location.search).get("lang")||navigator.language.slice(0,2);
  if(!$("lang").value)$("lang").value="en";
  $("lang").onchange=()=>{
    lang=$("lang").value;document.documentElement.lang=lang;
    t=Object.fromEntries(Object.entries(labels).map(([k,v])=>[k,v[$("lang").selectedIndex]]));
    for(const el of document.querySelectorAll("[data-t]"))el.textContent=t[el.dataset.t];
    for(const input of filters)input.placeholder=t.filter;
    if(me)openFolder(current,true);
  };
  $("lang").onchange();await enter();
}
init();
