"use strict";
const $=id=>document.getElementById(id);
const tag=(name,text)=>{const el=document.createElement(name);if(text!=null)el.textContent=text;return el};
const button=(text,action)=>{
  const el=tag("button",text);el.type="button";el.onclick=action;return el;
};
let t,lang,me,current=".",generation=0,admin;
const expanded=new Set(),cache=new Map(),selected=new Set();
const filters=Array.from($("filters").querySelectorAll("input"));
// Keep popups inside the document. WebEngine can misplace a native
// select popup on screens with different scale factors.
function headerMenu(id){
  const field=$(id),wrap=tag("div"),toggle=button("",()=>menu.hidden?open():close()),menu=tag("div");
  field.after(wrap);wrap.className="header-menu";wrap.append(toggle,menu);
  toggle.id=id+"Button";menu.id=id+"Menu";menu.hidden=true;menu.setAttribute("role","menu");
  toggle.setAttribute("aria-haspopup","menu");toggle.setAttribute("aria-controls",menu.id);
  toggle.setAttribute("aria-expanded","false");
  function close(){
    menu.hidden=true;toggle.setAttribute("aria-expanded","false");
  }
  function open(){
    menu.hidden=false;toggle.setAttribute("aria-expanded","true");
    menu.children[field.selectedIndex].focus();
  }
  for(const option of field.options){
    const item=button("",()=>{
      close();toggle.focus();
      if(field.value!==option.value){field.value=option.value;field.dispatchEvent(new Event("change"))}
    });
    item.tabIndex=-1;item.dataset.value=option.value;item.setAttribute("role","menuitemradio");menu.append(item);
  }
  wrap.onkeydown=e=>{
    if(e.key==="Escape"){close();toggle.focus();return}
    if(!["ArrowUp","ArrowDown","Home","End"].includes(e.key))return;
    e.preventDefault();
    if(menu.hidden){open();return}
    const n=menu.children.length,i=Array.from(menu.children).indexOf(document.activeElement);
    menu.children[e.key==="Home"?0:e.key==="End"?n-1:(i+(e.key==="ArrowUp"?-1:1)+n)%n].focus();
  };
  wrap.onfocusout=e=>{if(!wrap.contains(e.relatedTarget))close()};
  document.addEventListener("pointerdown",e=>{if(!wrap.contains(e.target))close()});
  return label=>{
    toggle.textContent=field.selectedOptions[0].textContent;
    toggle.dataset.value=field.value;
    toggle.title=label;toggle.setAttribute("aria-label",label+" · "+toggle.textContent);
    menu.setAttribute("aria-label",label);
    for(const option of field.options){
      const item=menu.children[option.index];
      item.textContent=option.textContent;item.setAttribute("aria-checked",String(option.selected));
    }
  };
}
const themeMenu=headerMenu("theme"),languageMenu=headerMenu("lang");
const systemLight=matchMedia("(prefers-color-scheme: light)");
let loginTheme="system";
try{loginTheme=localStorage.getItem("storage.loginTheme")||"system"}catch{}
function applyTheme(mode){
  $("theme").value=mode==="dark"||mode==="light"?mode:"system";
  document.documentElement.dataset.theme=$("theme").value==="system"?(systemLight.matches?"light":"dark"):mode;
  if(t)themeMenu(t.theme);
}
applyTheme(loginTheme);
systemLight.addEventListener("change",()=>applyTheme($("theme").value));
$("theme").onchange=async()=>{
  const Theme=$("theme").value,account=me;
  applyTheme(Theme);
  if(!account){
    loginTheme=Theme;
    try{localStorage.setItem("storage.loginTheme",Theme)}catch{}
    return;
  }
  $("themeButton").disabled=true;
  const saved=await api("/api/theme",{Theme});
  $("themeButton").disabled=false;
  if(account!==me)return;
  if(saved)account.Theme=Theme;else applyTheme(account.Theme);
};
function clearError(){ $("issue").hidden=$("error").hidden=true }
function report(code){
  const box=$($("manage").open?"issue":"error");
  box.textContent=t[code]||t.problem;box.hidden=false;
}
function reset(){
  ++generation;
  applyTheme(loginTheme);
  me=null;admin=null;accountID=null;current=".";cache.clear();expanded.clear();selected.clear();
  $("manage").close();
  parameterColumns([]);
  $("syncDialog").close();
  $("synchronize").hidden=true;
  $("browser").hidden=$("admin").hidden=$("logout").hidden=true;
  $("login").hidden=false;$("me").textContent="";
  for(const key of ["tree","rows","overview","crumbs","sources","devices","users","accountName","grants","path"])$(key).replaceChildren();
  view(false);
  for(const input of document.querySelectorAll("input:not([type=radio])"))input.value="";
}
async function api(url,data){
  try{
    const r=await fetch(url,data?{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(data)}:{});
    if(!r.ok){
      // The browser may have already filled the form before the initial
      // session probe completes. Only reset credentials on a real sign-out.
      if(r.status===401&&url==="/api/me"&&!me)$("login").hidden=false;
      else if(r.status===401)reset();
      if(r.status===409&&data?.Op==="pair")report("duplicateSource");
      else if(r.status===409&&data?.Op==="removeSource")report("sourceInUse");
      else if(url!=="/api/me")report(r.status);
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
const orderName=x=>x.SortKey||(x.Path.includes("/")&&x.Name)||x.Label;
function sortItems(items){
  const names=new Intl.Collator(lang,{numeric:true});
  return items.sort((a,b)=>Number(b.Dir)-Number(a.Dir)||names.compare(orderName(a),orderName(b))||names.compare(a.Label,b.Label));
}
async function listFolder(p){
  const data=await api("/api/list?"+new URLSearchParams({p,lang}));
  if(data)sortItems(data.Items);
  return data;
}
async function openFolder(p,refresh=false,highlight=""){
  clearError();
  const id=++generation;
  if(refresh) cache.clear();
  for(const part of crumbs(p)){
    if(part!==p&&part!==".")expanded.add(part);
    if(cache.has(part))continue;
    const value=await listFolder(part);
    if(id!==generation)return;
    if(!value){
      if(me&&p!=="."){await openFolder(".",true);report(404)}
      return;
    }
    cache.set(part,value);
  }
  current=p;selected.clear();
  parameterColumns(cache.get(p).Columns||[]);
  filters.forEach(input=>input.value="");
  const bar=$("crumbs");bar.replaceChildren();
  for(const path of crumbs(p)){
    if(path!==".")bar.append(tag("span","›"));
    bar.append(button(nameOf(path),()=>openFolder(path)));
  }
  const listing=cache.get(p);
  $("synchronize").hidden=p==="."||!(listing.Writable||listing.Items.some(item=>!item.Dir&&item.Level===3));
  $("overview").replaceChildren();
  $("rows").replaceChildren();
  view(!highlight&&!$("overview").hidden);renderTree();
  const active=$("tree").querySelector(".selected");
  if(active){
    const pane=$("tree").parentElement,box=pane.getBoundingClientRect(),row=active.getBoundingClientRect();
    if(row.bottom>box.bottom)pane.scrollTop+=row.bottom-box.bottom;
    else if(row.top<box.top)pane.scrollTop+=row.top-box.top;
  }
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
        const data=cache.get(key)??await listFolder(key);
        if(!data||generation!==id)return;
        expanded.add(key);cache.set(key,data);renderTree();
      };
      const label=button(entry.Label,()=>{if(current!==key)openFolder(key)});
      if(entry.Logo){
        const icon=tag("img"),name=tag("span",entry.Label);
        icon.alt="";icon.hidden=true;
        label.title=entry.Label;label.className="brand";
        icon.onload=()=>{
          icon.hidden=false;
          if(entry.LogoOnly){icon.alt=entry.Label;name.hidden=true}
        };
        icon.className=entry.LogoOnly?"wordmark":"symbol";
        label.replaceChildren(icon,name);icon.src=entry.Logo;
      }
      label.ondblclick=toggle;
      const arrow=button(expanded.has(key)?"▾":"▸",toggle);
      arrow.setAttribute("aria-expanded",expanded.has(key));arrow.setAttribute("aria-label",entry.Label);
      const leaf=cache.has(key)&&!cache.get(key).Items.some(item=>item.Dir);
      if(leaf)arrow.className="leaf";
      node.append(arrow,label);parent.append(node);
      if(expanded.has(key)&&!leaf){const branch=tag("div");branch.className="branch";draw(branch,key);parent.append(branch)}
    }
  }
  $("tree").replaceChildren();draw($("tree"),".");
}
function fileLink(item,download=false){
  const link=tag("a");
  if(!download&&/\.pdf$/i.test(item.Name)){
    link.href="/pdf?p="+encodeURIComponent(item.Path);
    link.target="_blank";link.rel="noopener noreferrer";link.title=t.openPdf;
  }else{
    link.href="/file?p="+encodeURIComponent(item.Path);link.download=item.Name;
  }
  return link;
}
function pdfDownload(item){
  const link=fileLink(item,true);
  link.className="pdf-download";link.textContent=t.downloadFile;
  link.setAttribute("aria-label",t.downloadFile+" · "+item.Label);
  return link;
}
function thumbnail(item,alt){
  const img=tag("img");img.loading="lazy";img.alt=alt;img.src="/thumb?p="+encodeURIComponent(item.Path);
  return img;
}
function renderOverview(){
  const panel=$("overview"),listing=cache.get(current);
  panel.scrollTop=0;
  if(listing.OverviewPage){
    const frame=tag("iframe");
    frame.setAttribute("sandbox","");
    frame.title=t.overview+" — "+nameOf(current);
    frame.src="/overview?"+new URLSearchParams({p:current,lang});
    panel.append(frame);
    return;
  }
  const meta=listing.Settings;
  if(meta?.Logo){
    const logo=tag("img");logo.className="overview-logo";logo.src=meta.Logo;logo.alt="";
    panel.append(logo);
  }
  panel.append(tag("h2",meta?.Title||nameOf(current)));
  if(meta?.Preview){
    const img=tag("img");img.className="project-preview";img.alt="";img.src=meta.Preview;
    panel.append(img);
  }
  const details=[meta?.Number&&t.projectNumber+" "+meta.Number,meta?.Customer&&t.customer+" "+meta.Customer,meta?.Description].filter(Boolean);
  if(details.length)panel.append(tag("p",details.join("\n")));
  if(meta?.Content==="none")return;
  if(listing.Overview){
    panel.append(tag("p",listing.Overview));
    return;
  }
  const grid=tag("div");grid.className="tiles";
  for(const item of listing.Items){
    if(!item.Dir&&!(item.Level>=2))continue;
    if(meta&&(item.Dir?meta.Content==="images":meta.Content==="folders"||!/[.](png|jpe?g|webp|gif|svg|bmp|tiff?)$/i.test(item.Name)))continue;
    const tile=item.Dir?button(null,()=>openFolder(item.Path)):fileLink(item);
    const icon=tag("span");
    icon.setAttribute("aria-hidden","true");
    if(item.Dir&&item.Logo){
      const img=tag("img");img.src=item.Logo;img.alt="";icon.append(img);
    }else if(item.Dir)icon.className="folder-icon";
    else if(item.Thumb)icon.append(thumbnail(item,""));
    else{
      icon.className="file-icon";
      const ext=item.Name.match(/\.([a-z0-9]{1,6})(?:\.\d+)?$/i);
      if(ext)icon.append(tag("small",ext[1].toUpperCase()));
    }
    tile.append(icon,tag("span",item.Label));
    if(tile.target==="_blank"){
      const card=tag("div");card.className="pdf-tile";
      card.append(tile,pdfDownload(item));grid.append(card);
    }else grid.append(tile);
  }
  panel.append(grid.childElementCount?grid:tag("p",t.empty));
}
function view(overview){
  $("overview").hidden=!overview;$("files").hidden=overview;
  $("overviewTab").classList.toggle("active",overview);$("filesTab").classList.toggle("active",!overview);
  $("overviewTab").setAttribute("aria-pressed",overview);$("filesTab").setAttribute("aria-pressed",!overview);
  if(!cache.has(current))return;
  if(overview&&!$("overview").hasChildNodes())renderOverview();
  if(!overview&&!$("rows").hasChildNodes())renderTable();
}
function updateCount(){
  const checks=Array.from($("rows").querySelectorAll("input"));
  $("all").disabled=checks.length===0;
  $("all").checked=checks.length>0&&checks.every(x=>x.checked);
  $("all").indeterminate=!$("all").checked&&checks.some(x=>x.checked);
  $("count").textContent=t.selected+" "+selected.size;
  $("download").disabled=!selected.size;
}
let column=1,direction=1;
function parameterColumns(labels){
  const line=$("filters"),head=line.previousElementSibling;
  for(const tr of [head,line])for(const cell of tr.querySelectorAll(".parameter"))cell.remove();
  filters.length=4;
  $("files").classList.toggle("parameters",labels.length>0);
  line.closest("table").style.minWidth=labels.length?(56+8.5*labels.length)+"rem":"";
  for(const label of labels){
    const header=tag("th",label),cell=tag("th"),input=tag("input");
    header.className=cell.className="parameter";
    header.scope="col";header.title=label;input.type="search";input.placeholder=t.filter;
    input.setAttribute("aria-label",label);input.oninput=renderTable;
    head.append(header);cell.append(input);line.append(cell);filters.push(input);
  }
  column=1;direction=cache.get(current)?.Descending?-1:1;
  for(const th of head.cells){
    if(th.cellIndex===0||th.cellIndex===2)continue;
    const sortable=button(th.textContent,()=>{
      direction=column===th.cellIndex?-direction:1;
      column=th.cellIndex;renderTable();
    });
    th.replaceChildren(sortable);
  }
  $("files").querySelector(".scroll").scrollTo(0,0);
}
function renderTable(){
  if(!cache.has(current))return;
  const rows=$("rows");rows.replaceChildren();
  const {Items:items,HideFolders}=cache.get(current);
  const search=filters.map(input=>input.value.trim().toLowerCase());
  const headers=$("filters").previousElementSibling.cells;
  for(const th of headers)th.removeAttribute("aria-sort");
  headers[column].setAttribute("aria-sort",direction===1?"ascending":"descending");
  const names=new Intl.Collator(lang,{numeric:true,sensitivity:"accent"});
  const sortValue=x=>{
    if(column===1)return orderName(x);
    if(column===3)return x.Type||"";
    if(column===4)return x.Size;
    if(column===5)return x.Changed;
    return x.Values?.[column-6]||"";
  };
  const ordered=items.slice().sort((a,b)=>{
    if(a.Dir!==b.Dir)return a.Dir?-1:1;
    const l=sortValue(a),r=sortValue(b);
    return direction*(typeof l==="number"?l-r:names.compare(l,r));
  });
  const dates=new Intl.DateTimeFormat(lang,{year:"numeric",month:"numeric",day:"numeric",hour:"numeric",minute:"2-digit",second:"2-digit"});
  const sizes=new Intl.NumberFormat(lang,{maximumFractionDigits:2});
  for(const x of ordered){
    if(x.Dir&&HideFolders)continue;
    const type=x.Dir?t.folder:x.Type||(x.Name.includes(".")?x.Name.split(".").pop():"");
    const size=x.Dir?"":sizes.format(x.Size>=1048576?x.Size/1048576:x.Size>=1024?x.Size/1024:x.Size)+(x.Size>=1048576?" MiB":x.Size>=1024?" KiB":" B");
    const date=x.Dir?"":dates.format(1000*x.Changed);
    const values=[x.Label,type,size,date,...(x.Values||[])];
    if(search.some((q,i)=>q&&!(values[i]||"").toLowerCase().includes(q)))continue;
    const row=tag("tr"),check=tag("td"),name=tag("td"),preview=tag("td");
    row.dataset.path=x.Path;
    if(x.Level>=2){
      const box=tag("input");box.type="checkbox";box.setAttribute("aria-label",x.Label);
      box.checked=selected.has(x.Path);box.onchange=()=>{box.checked?selected.add(x.Path):selected.delete(x.Path);updateCount()};
      check.append(box);
    }
    if(x.Dir)name.append(button("▸ "+x.Label,()=>openFolder(x.Path)));
    else{
      const a=fileLink(x);a.textContent=x.Label;name.append(a);
      if(a.target==="_blank"){
        name.prepend(pdfDownload(x));
        if(x.Thumb){
          const imageLink=fileLink(x);imageLink.append(thumbnail(x,x.Name));preview.append(imageLink);
        }
      }else if(x.Thumb)preview.append(thumbnail(x,x.Name));
    }
    row.append(check,name,preview,tag("td",type),tag("td",size),tag("td",date));
    name.title=x.Label;
    for(let i=4;i<filters.length;i++){
      const cell=tag("td",values[i]||"");cell.title=cell.textContent;row.append(cell);
    }
    rows.append(row);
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
  me=u;applyTheme(u.Theme);$("me").textContent=u.Name;
  $("browser").hidden=$("logout").hidden=false;$("admin").hidden=!u.Admin;$("login").hidden=true;
  await openLink();
}
$("loginForm").onsubmit=async e=>{
  e.preventDefault();clearError();
  const result=await api("/api/login",{Name:$("loginName").value.trim(),Password:$("loginPass").value});
  $("loginPass").value="";if(result)await enter();
};
$("logout").onclick=async()=>{if(await api("/api/logout",{}))reset()};
// null shows the list alone. An empty ID starts a new, unsaved account.
let accountID=null,adminBusy=false,previousAccount=null;
const user=()=>admin?.Users.find(a=>a.ID===accountID);
function folderName(path){
  const parts=path.split("/");
  parts[0]=admin.Sources[parts[0]]??parts[0];
  return parts.join(" / ");
}
const ruleName=([path,level])=>folderName(path)+" · "+levelName(level,false);
// Name and permission edits belong to OK / Cancel. Keep them across account changes
// and refreshes caused by the separate password and pairing actions.
const drafts=new Map();
let logoDraft=null,logoVersion="",logoReader=null;
function showLogoDraft(){
  const custom=logoDraft===null?admin.CustomLogo:!!logoDraft;
  $("logoPreview").src=logoDraft||(custom?"/logo.png?v="+admin.LogoVersion:"/logo.svg");
  $("resetLogo").disabled=!custom;
  updatePending();
}
function updatePending(){
  const count=drafts.size+Number(logoDraft!==null);
  $("pending").textContent=count?" ("+count+")":"";
}
$("logoFile").onchange=()=>{
  clearError();
  const file=$("logoFile").files[0];
  if(!file)return;
  $("logoFile").value="";
  logoReader=logoDraft=null;$("adminOK").disabled=false;
  showLogoDraft();
  if(file.size===0||file.size>1048576||!["image/png","image/jpeg"].includes(file.type)){
    report(422);return;
  }
  const reader=logoReader=new FileReader();
  $("adminOK").disabled=true;
  reader.onloadend=()=>{
    if(reader!==logoReader)return;
    logoReader=null;$("adminOK").disabled=false;
    if(!reader.result){report(422);return}
    if(logoDraft===null)logoVersion=admin.LogoVersion;
    logoDraft=reader.result;showLogoDraft();
  };
  reader.readAsDataURL(file);
};
$("resetLogo").onclick=()=>{
  clearError();
  logoReader=null;$("adminOK").disabled=false;$("logoFile").value="";
  if(logoDraft===null)logoVersion=admin.LogoVersion;
  logoDraft=admin.CustomLogo?"":null;
  showLogoDraft();
};
const draftKey=(id,path)=>id+"/"+path;
function applyRule(a,change){
  const {Folder:path,Level:level,IsFile:file}=change;
  a.FileRules??={};
  if(level<0)delete a.Grants[path];else a.Grants[path]=level;
  if(file&&level>=0)a.FileRules[path]=true;else delete a.FileRules[path];
}
function stageRule(a,path,file,level){
  const key=draftKey(a.ID,path);
  const draft=drafts.get(key)??{initial:a.Grants[path]??-1,version:a.GrantVersion};
  draft.change={ID:a.ID,Folder:path,IsFile:file,Level:level,Version:draft.version};
  if(level===draft.initial)drafts.delete(key);else drafts.set(key,draft);
  applyRule(a,draft.change);
  renderAccounts();renderGrants(a);
}
function renderAccounts(){
  updatePending();
  const rows=$("users"),filter=$("userFilter").value.trim().toLocaleLowerCase(lang);
  rows.replaceChildren();
  for(const a of admin.Users){
    if(!a.Name.toLocaleLowerCase(lang).includes(filter))continue;
    const row=tag("tr"),name=tag("td"),state=tag("td",a.Disabled?t.disabled:t.active);
    const select=button(a.Name,()=>{
      selectAccount(a.ID);
      $("accountDetail").scrollIntoView({block:"nearest"});
    });
    select.setAttribute("aria-controls","accountDetail");
    name.append(select);
    const renamed=drafts.get(draftKey(a.ID,""))?.change;
    if(renamed)name.append(tag("small","→ "+renamed.Name));
    if(a.Admin)name.append(tag("small",t.administrator));
    state.className=a.Disabled?"disabled":"enabled";
    const grants=Object.entries(a.Grants??{}).filter(([,level])=>level>0);
    const scope=tag("td",a.Admin?t.allFolders:grants.length?ruleName(grants[0])+(grants.length>1?"  +"+(grants.length-1):""):t.noAccess);
    scope.className="scope";
    row.dataset.id=a.ID;
    row.onclick=e=>{if(!select.contains(e.target))select.click()};
    row.append(name,state,scope);rows.append(row);
  }
  $("noUsers").hidden=!!rows.children.length;
  markSelected();
}
function markSelected(){
  for(const row of $("users").rows){
    const selected=row.dataset.id===accountID;
    row.classList.toggle("selected",selected);
    row.querySelector("button").setAttribute("aria-pressed",String(selected));
  }
}
function clearSecret(){
  $("secretLine").hidden=true;$("secret").value="";$("copySecret").textContent=t.copy;
}
function showSecret(value,pairing){
  $(pairing?"codeOutput":"passwordOutput").append($("secretLine"));
  $("secret").value=value;$("secretLine").hidden=false;
  $("secretLine").scrollIntoView({block:"nearest"});
}
async function copyField(field,button){
  const value=field.value;
  if(!value)return;
  // Qt WebEngine can deny navigator.clipboard. Use the user's click while
  // activation is still live. The copy event also works for a masked field.
  let handled=false;
  const copy=e=>{
    if(!e.clipboardData)return;
    e.clipboardData.setData("text/plain",value);
    e.preventDefault();
    handled=true;
  };
  document.addEventListener("copy",copy);
  try{
    handled=document.execCommand("copy")&&handled;
  }catch{handled=false}
  finally{document.removeEventListener("copy",copy)}
  try{
    if(!handled)await navigator.clipboard.writeText(value);
    if(value===field.value)button.textContent=t.copied;
  }catch{
    if(value!==field.value)return;
    if(field.type==="password")revealPassword(true);
    field.focus();field.select();
    button.textContent=t.copyManually;
  }
}
$("copySecret").onclick=()=>copyField($("secret"),$("copySecret"));
$("copyPassword").onclick=()=>copyField($("password"),$("copyPassword"));
$("showPassword").onclick=()=>revealPassword($("password").type==="password");
function revealPassword(visible){
  $("password").type=visible?"text":"password";
  $("showPassword").textContent=visible?t.hidePassword:t.showPassword;
}
let manualPassword="";
function passwordMode(generated,value){
  revealPassword(false);
  $("password").value=value;
  $("password").readOnly=generated;
  $("password").required=!generated;
  $("showPassword").hidden=$("copyPassword").hidden=!generated;
  $("copyPassword").textContent=t.copy;
}
function resetPassword(){
  manualPassword="";
  $("generate").checked=false;
  passwordMode(false,"");
}
function generatePassword(){
  if(!$("generate").checked){
    passwordMode(false,manualPassword);
    manualPassword="";
    return;
  }
  // Match the server's 18 random bytes encoded as unpadded base64url.
  const bytes=new Uint8Array(18);
  try{crypto.getRandomValues(bytes)}
  catch{$("generate").checked=false;report("problem");return}
  manualPassword=$("password").value;
  passwordMode(true,btoa(String.fromCharCode(...bytes)).replaceAll("+","-").replaceAll("/","_"));
}
function selectAccount(id){
  clearError();clearSecret();++ruleRequest;
  accountID=id;
  const a=user(),creating=id==="";
  if(!a&&!creating)accountID=null;
  markSelected();
  $("account").reset();resetPassword();
  $("accountDetail").hidden=accountID===null;
  $("accountList").hidden=$("adminActions").hidden=$("pairTab").disabled=$("loginsTab").disabled=$("logoTab").disabled=creating;
  $("cancelCreate").hidden=!creating;
  $("accountName").textContent=a?.Name??(creating?t.create:"");
  const rename=drafts.get(draftKey(id,""))?.change;
  $("renameLine").hidden=!rename;
  $("renameInput").value=rename?.Name??a?.Name??"";
  $("newName").hidden=!creating;$("username").required=creating;
  $("credentials").open=creating;
  $("credentials").querySelector("summary").hidden=creating;
  $("save").textContent=creating?t.addAccount:t.change;
  $("actions").hidden=$("rights").hidden=!a||a.Admin;
  $("disable").textContent=a?.Disabled?t.enable:t.disable;
  $("grants").replaceChildren();
  $("level").disabled=false;
  if(!a||a.Admin)return;
  renderGrants(a);renderRuleTree();
}
function renderGrants(a){
  $("grants").replaceChildren();
  const rules=Object.entries(a.Grants??{}).sort(([x],[y])=>folderName(x).localeCompare(folderName(y),lang,{numeric:true}));
  $("noRules").hidden=!!rules.length;
  for(const [path,level] of rules){
    const file=!!a.FileRules?.[path],row=tag("tr"),name=tag("td"),actions=tag("td");
    const pathLabel=folderName(path);
    name.append(button(pathLabel,()=>browseRules(file?parentPath(path):path,file?path:"",{refresh:true})));
    const remove=button(t.remove,()=>{
      const inherited=inheritedLevel(a,path);
      const message=t.removeRule+"\n"+a.Name+" · "+pathLabel+"\n"+t.afterRemoval+" · "+levelName(inherited,file);
      if(confirm(message))stageRule(a,path,file,-1);
    });
    remove.setAttribute("aria-label",t.remove+" "+pathLabel);
    actions.append(remove);
    row.append(tag("td",file?t.file:t.folder),name,tag("td",levelName(level,file)),actions);
    row.classList.toggle("pending",drafts.has(draftKey(a.ID,path)));
    $("grants").append(row);
  }
  renderRuleEditor();
}
function parentPath(path){
  return path.includes("/")?path.slice(0,path.lastIndexOf("/")):".";
}
function inheritedLevel(a,path){
  for(let parent=parentPath(path);parent!==".";parent=parentPath(parent)){
    if(a.Grants?.[parent]!=null&&!a.FileRules?.[parent])return a.Grants[parent];
  }
  return 0;
}
function levelName(level,file){
  return level===3?t.write:level===2?t.read:!file&&level===1?t.see:t.noAccess;
}
// Browsing behind the dialog must never change a permission target.
const ruleCache=new Map(),ruleExpanded=new Set();
let ruleLocation=null,ruleRequest=0;
function renderRuleTree(focusPath="",focusArrow=false){
  const tree=$("ruleTree"),target=ruleLocation.file||ruleLocation.folder;
  const scroll=tree.scrollTop;
  let focus;
  function draw(parent,path){
    const items=ruleCache.get(path)??[];
    if(!items.length)parent.append(tag("p",t.empty));
    for(const item of items){
      const key=item.Path,open=ruleExpanded.has(key),node=tag("div");
      node.className="node"+(target===key?" selected":"");
      if(item.Dir){
        const arrow=button(open?"▾":"▸",()=>toggleBranch(key));
        arrow.setAttribute("aria-expanded",open);
        arrow.setAttribute("aria-label",item.Label);
        if(key===focusPath&&focusArrow)focus=arrow;
        node.append(arrow);
      }
      const label=button(item.Label,()=>item.Dir?browseRules(key):browseRules(path,key));
      label.setAttribute("aria-pressed",key===target);
      label.title=folderName(key);
      if(!item.Dir)label.className="file";
      if(key===focusPath&&!focusArrow)focus=label;
      node.append(label);parent.append(node);
      if(open){
        const branch=tag("div");branch.className="branch";
        draw(branch,key);parent.append(branch);
      }
    }
  }
  tree.replaceChildren();draw(tree,".");
  tree.scrollTop=scroll;
  if(focus){
    focus.focus({preventScroll:true});
    focus.scrollIntoView({block:"nearest"});
  }
}
function renderRuleEditor(){
  const {folder,file}=ruleLocation,a=user(),path=file||folder;
  $("grantEditor").hidden=path===".";
  if(path==="."){
    for(const option of $("level").querySelectorAll("input"))option.checked=false;
    return;
  }
  const explicit=!!a.FileRules?.[path]===!!file?a.Grants?.[path]:undefined;
  const effective=explicit??inheritedLevel(a,path);
  for(const option of $("level").querySelectorAll("input")){
    option.closest("label").hidden=option.disabled=!!file&&option.value==="1";
    option.checked=option.value===String(explicit);
    option.onchange=()=>stageRule(a,path,!!file,Number(option.value));
  }
  $("targetKind").textContent=file?t.file:t.wholeFolder;
  $("path").textContent=folderName(path);
  $("effective").textContent=(drafts.size?t.afterOK:t.currentAccess)+" · "+levelName(effective,!!file);
}
function toggleBranch(key){
  if(!ruleExpanded.has(key))return browseRules(key,"",{expandOnly:true});
  ++ruleRequest;
  ruleExpanded.delete(key);
  const target=ruleLocation.file||ruleLocation.folder;
  if(target.startsWith(key+"/")){
    ruleLocation={folder:".",file:""};
    renderRuleEditor();
  }
  $("level").disabled=false;
  renderRuleTree(key,true);
}
async function browseRules(folder,file="",{expandOnly=false,refresh=false}={}){
  const request=++ruleRequest;
  clearError();
  $("level").disabled=true;
  const paths=crumbs(folder),pending=new Map();
  try{
    for(const path of paths){
      if(!refresh&&ruleCache.has(path))continue;
      const data=await listFolder(path);
      if(request!==ruleRequest||!$("manage").open||!user()||!data)return;
      pending.set(path,data.Items);
    }
    const items=pending.get(folder)??ruleCache.get(folder);
    if(file&&!items.some(x=>!x.Dir&&x.Path===file)){report(404);return}
    for(const [path,entries] of pending)ruleCache.set(path,entries);
    for(const path of paths)ruleExpanded.add(path);
    if(!expandOnly){
      ruleLocation={folder,file};
      renderRuleEditor();
    }
    renderRuleTree(file||folder,expandOnly);
    if(!expandOnly)$("currentGrant").scrollIntoView({block:"nearest"});
  }finally{
    if(request===ruleRequest)$("level").disabled=false;
  }
}
function selectSource(){
  $("sourceLine").hidden=!!$("sources").value;$("source").required=!$("sources").value;
  $("createCode").textContent=$("sources").value?t.code:t.saveSource;
  $("removeSource").hidden=!$("sources").value;
}
let loginRequest=0,loginDelay,loginOffset=0,loginReport=null;
function clearLogins(){
  ++loginRequest;clearTimeout(loginDelay);
  loginReport=null;loginOffset=0;
  $("loginRows").replaceChildren();
  $("loginCount").textContent="";$("loginEmpty").hidden=true;
  $("loginToday").textContent=$("loginWeek").textContent="–";
  $("loginPrev").disabled=$("loginNext").disabled=true;
}
function renderLogins(){
  if(!loginReport)return;
  const {Today,Week,Rows,Total,More}=loginReport;
  $("loginToday").textContent=Today;$("loginWeek").textContent=Week;
  const formatter=new Intl.DateTimeFormat(lang,{dateStyle:"medium",timeStyle:"medium"});
  $("loginRows").replaceChildren(...Rows.map(row=>{
    const tr=tag("tr"),time=tag("time",formatter.format(new Date(row.At)));
    time.dateTime=row.At;
    const when=tag("td");when.append(time);
    const status=tag("td",row.Success?t.loginOK:t.loginFailed);
    status.className=row.Success?"accepted":"failed";
    tr.append(when,tag("td",row.Name||t.loginUnknown),status);
    return tr;
  }));
  $("loginEmpty").hidden=Rows.length>0;
  $("loginCount").textContent=Total?(loginOffset+1)+"–"+(loginOffset+Rows.length)+" / "+Total:"0";
  $("loginPrev").disabled=!loginOffset;$("loginNext").disabled=!More;
}
async function loadLogins(offset=0){
  clearLogins();
  const request=loginRequest,from=$("loginFrom").value,to=$("loginTo").value;
  if(from&&to&&from>to){report("loginDates");return}
  clearError();
  const midnight=(date,delta=0)=>new Date(date.getFullYear(),date.getMonth(),date.getDate()+delta);
  const date=value=>new Date(value+"T00:00:00");
  const now=new Date();
  const result=await api("/api/admin/logins",{Offset:offset,User:$("loginUser").value,
    From:from?date(from):null,Until:to?midnight(date(to),1):null,
    Today:midnight(now),Week:midnight(now,-6)});
  if(!result||request!==loginRequest||!me?.Admin||!$("manage").open||$("loginsPanel").hidden)return;
  loginOffset=offset;loginReport=result;renderLogins();
  $("loginTable").parentElement.scrollTop=0;
}
$("loginFilters").onsubmit=e=>{e.preventDefault();loadLogins()};
$("loginFilters").oninput=()=>{clearLogins();loginDelay=setTimeout(()=>loadLogins(),250)};
$("loginPrev").onclick=()=>loadLogins(Math.max(0,loginOffset-50));
$("loginNext").onclick=()=>loadLogins(loginOffset+loginReport.Rows.length);
function selectPanel(panel){
  clearError();clearSecret();
  for(const name of ["accounts","pair","logins","logo"]){
    const id=name+"Tab",active=name===panel;
    $(name+"Panel").hidden=!active;
    $(id).classList.toggle("active",active);$(id).setAttribute("aria-pressed",String(active));
  }
  if(panel==="logins")loadLogins();else clearLogins();
  if(panel==="logo")showLogoDraft();
  resetPassword();
}
async function loadAdmin(createdName,source=$("sources").value){
  const data=await api("/api/admin");if(!data||!me?.Admin)return false;
  admin=data;
  for(const [key,{change}] of drafts){
    const account=admin.Users.find(a=>a.ID===change.ID);
    if(!account)drafts.delete(key);
    else if(change.Name==null)applyRule(account,change);
  }
  admin.Users.sort((a,b)=>a.Name.localeCompare(b.Name,lang,{numeric:true}));
  if(createdName){
    $("userFilter").value="";
    accountID=admin.Users.find(a=>a.Name===createdName)?.ID??null;
  }
  // A new pairing can add a source while this dialog remains open.
  const sources=sortItems(Object.entries(data.Sources).map(([Path,Label])=>({Path,Label,Dir:true})));
  ruleCache.set(".",sources);
  const counts=new Map();
  for(const name of Object.values(data.Sources))counts.set(name,(counts.get(name)||0)+1);
  const label=id=>counts.get(data.Sources[id])>1?data.Sources[id]+" · "+id.slice(0,6):data.Sources[id];
  $("sources").replaceChildren(new Option(t.newSource,""));
  for(const {Path:id} of sources)$("sources").add(new Option(label(id),id,id===source,id===source));
  $("devices").replaceChildren();
  for(const d of data.Devices){
    const row=tag("div");row.className="line";
    row.append(tag("span",[label(d.Source),d.Identity,d.Label].join(" · ")),button(t.revoke,()=>{if(confirm(t.confirm))mutate({Op:"revoke",ID:d.ID})}));
    $("devices").append(row);
  }
  selectAccount(accountID);renderAccounts();selectSource();
  return true;
}
async function mutate(action,generatedPassword=false){
  if(adminBusy)return;
  clearError();clearSecret();++ruleRequest;
  adminBusy=true;
  const dialog=$("manage");
  dialog.inert=true;
  try{
    const selfChange=action.Op==="password"&&user()?.Name===me.Name;
    const result=await api("/api/admin",action);
    if(!result||!dialog.open)return;
    // Keep the existing one-time handoff, including a self change that revokes the session.
    const secret=generatedPassword?action.Password:result.Secret;
    if(action.Op==="password"||action.Op==="create")resetPassword();
    if(action.Op==="editUsers"){
      if(action.Logo!==undefined){
        $("headerLogo").src=action.Logo?"/logo.png?v="+Date.now():"/logo.svg";
        $("headerLogo").alt=action.Logo?"STORAGE":"ZIMA-Engineering";
        document.title=action.Logo?"STORAGE":"STORAGE · ZIMA-Engineering";
      }
      dialog.close();return;
    }
    // The server revokes the administrator session on a password change.
    if(selfChange){
      if(!secret){reset();return}
      $("credentials").open=false;
    }else{
      if(action.Op==="removeSource"){
        const id=action.Source;
        if(crumbs(current).includes(id))current=".";
        if(crumbs(ruleLocation.folder).includes(id))ruleLocation={folder:".",file:""};
        cache.delete(id);expanded.delete(id);ruleCache.delete(id);ruleExpanded.delete(id);
        $("source").value="";$("identity").value="";
      }
      await loadAdmin(action.Op==="create"?action.Name.trim():null,result.Source);
    }
    if(!dialog.open)return;
    if(secret)showSecret(secret,action.Op==="pair");
    else if(action.Op==="create")$("users").querySelector(".selected")?.scrollIntoView({block:"nearest"});
  }finally{
    dialog.inert=false;adminBusy=false;
    if(!$("issue").hidden)$("issue").scrollIntoView({block:"nearest"});
  }
}
$("admin").onclick=async()=>{
  if(adminBusy)return;
  $("userFilter").value="";
  selectPanel("accounts");
  const items=cache.get(current)?.Items??[];
  const file=selected.size===1?items.find(x=>!x.Dir&&selected.has(x.Path))?.Path:"";
  ruleLocation={folder:current,file:file??""};
  ruleCache.clear();ruleExpanded.clear();
  for(const path of crumbs(current)){
    if(cache.has(path))ruleCache.set(path,cache.get(path).Items);
    ruleExpanded.add(path);
  }
  if(await loadAdmin()){
    $("manage").showModal();
    $("users").querySelector(".selected")?.scrollIntoView({block:"nearest"});
  }
};
$("adminOK").onclick=()=>{
  if(!drafts.size&&logoDraft===null){$("manage").close();return}
  const Changes=Array.from(drafts.values(),d=>d.change);
  for(const change of Changes){
    if(change.Name==null)continue;
    if(!change.Name||admin.Users.some(a=>a.ID!==change.ID&&a.Name.toLowerCase()===change.Name.toLowerCase())){
      selectPanel("accounts");$("userFilter").value="";renderAccounts();selectAccount(change.ID);
      report(change.Name?409:"loginName");$("renameInput").focus();return;
    }
  }
  const action={Op:"editUsers",Changes};
  if(logoDraft!==null){
    action.Logo=logoDraft.slice(logoDraft.indexOf(",")+1);
    action.LogoVersion=logoVersion;
  }
  mutate(action);
};
$("close").onclick=$("adminCancel").onclick=()=>$("manage").close();
$("manage").oncancel=e=>{
  if(adminBusy)e.preventDefault();
  else if(accountID===""){e.preventDefault();$("cancelCreate").click()}
};
$("manage").onclose=()=>{
  clearLogins();$("loginFilters").reset();
  ++ruleRequest;ruleLocation=null;
  drafts.clear();
  logoReader=logoDraft=null;$("logoFile").value="";$("adminOK").disabled=false;
  $("logoPreview").removeAttribute("src");
  if(accountID==="")accountID=null;
  ruleCache.clear();ruleExpanded.clear();$("ruleTree").replaceChildren();
  clearSecret();$("account").reset();resetPassword();$("pair").reset();
  if(me?.Admin)openFolder(current,true);
};
for(const name of ["accounts","pair","logins","logo"]){
  $(name+"Tab").onclick=()=>{if($(name+"Panel").hidden)selectPanel(name)};
}
$("userFilter").oninput=()=>{
  renderAccounts();
  if(accountID&&!$("users").querySelector(".selected"))selectAccount(null);
};
$("addUser").onclick=()=>{previousAccount=accountID;selectAccount("");$("username").focus()};
$("cancelCreate").onclick=()=>{selectAccount(previousAccount);$("addUser").focus()};
$("rename").onclick=()=>{$("renameLine").hidden=false;$("renameInput").select()};
$("renameInput").oninput=()=>{
  const a=user(),key=draftKey(a.ID,""),Name=$("renameInput").value.trim();
  const Version=drafts.get(key)?.change.Version??a.GrantVersion;
  if(Name===a.Name)drafts.delete(key);
  else drafts.set(key,{change:{ID:a.ID,Name,Version}});
  clearError();renderAccounts();
};
$("sources").onchange=()=>{clearError();clearSecret();selectSource()};
$("removeSource").onclick=()=>{
  const option=$("sources").selectedOptions[0];
  if(option?.value&&confirm(t.confirmRemoveSource.replace("{name}",()=>option.textContent))){
    mutate({Op:"removeSource",Source:option.value,Name:admin.Sources[option.value]});
  }
};
$("generate").onchange=generatePassword;
$("account").onsubmit=e=>{
  e.preventDefault();
  if(accountID===null)return;
  const Password=$("password").value;
  if(!Password)return;
  // Submit the exact preview through the ordinary password path. Generate on
  // the server would replace the value the administrator just copied.
  mutate({Op:user()?"password":"create",Name:$("username").value,ID:accountID,Password},$("generate").checked);
};
$("remove").onclick=()=>{if(confirm(t.deleteConfirm.replace("{name}",()=>user().Name)))mutate({Op:"delete",ID:user().ID})};
$("disable").onclick=()=>mutate({Op:user().Disabled?"enable":"disable",ID:user().ID});
$("pair").onsubmit=e=>{e.preventDefault();mutate({Op:"pair",Name:$("source").value,Source:$("sources").value,Identity:$("identity").value})};
async function init(){
  const labels=await (await fetch("/labels.json")).json();
  $("lang").value=new URLSearchParams(location.search).get("lang")||navigator.language.slice(0,2);
  if(!$("lang").value)$("lang").value="en";
  $("lang").onchange=()=>{
    lang=$("lang").value;document.documentElement.lang=lang;
    t=Object.fromEntries(Object.entries(labels).map(([k,v])=>[k,v[$("lang").selectedIndex]]));
    for(const el of document.querySelectorAll("[data-t]"))el.textContent=t[el.dataset.t];
    $("close").setAttribute("aria-label",t.close);
    $("close").title=t.close;
    themeMenu(t.theme);languageMenu(t.language);
    $("all").title=t.selectVisible;
    $("all").setAttribute("aria-label",t.selectVisible);
    selectSource();
    for(const input of filters)input.placeholder=t.filter;
    $("userFilter").placeholder=t.findUser;$("userFilter").setAttribute("aria-label",t.findUser);
    renderLogins();
    if(me)openFolder(current,true);
  };
  $("lang").onchange();await enter();
}
init();
