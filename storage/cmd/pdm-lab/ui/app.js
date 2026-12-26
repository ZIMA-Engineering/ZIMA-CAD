'use strict'
const $=id=>document.getElementById(id)
const desktop=/QtWebEngine/i.test(navigator.userAgent)
const languages=['cs','en','de','fr','ru','it','pl']
let lang=languages.indexOf(new URLSearchParams(location.search).get('lang')||navigator.language.split('-')[0])
if(lang<0)lang=0
let catalog,model,project,tab='files',folder='',author='',status='',search='',focus=null,selected=new Map(),seq=0,timer,busy=false
const tr=k=>catalog[k]?.[lang]||k
const esc=v=>String(v??'').replace(/[<>"'&]/g,k=>({'<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;','&':'&amp;'}[k]))
const paths={
 cube:'M12 2l9 5v10l-9 5-9-5V7z M3 7l9 5 9-5 M12 12v10 M7.5 4.5l9 5',
 folder:'M2 5h8l2 3h10v12H2z M2 10h20',
 files:'M4 3h11l5 5v13H4z M14 3v6h6 M8 13h8 M8 17h6',
 batches:'M3 7l9-5 9 5-9 5z M3 12l9 5 9-5 M3 17l9 5 9-5',
 pending:'M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0 M12 6v6l4 2',
 sync:'M12 3v13 M6 10l6 6 6-6 M4 17v4h16v-4',
 refresh:'M20 5v6h-6 M20 11a8 8 0 1 0-1 6',
 submit:'M12 16V3 M6 9l6-6 6 6 M4 16v5h16v-5',
 setup:'M4 6h6m4 0h6M4 17h10m4 0h2M10 3v6h4V3zM14 14v6h4v-6z',
 newProject:'M12 4v16 M4 12h16',approve:'M4 13l5 5L20 6',
 return:'M10 4l-7 7 7 7 M3 11h10q8 0 8 9',
 locked:'M5 10h14v11H5z M8 10V7a4 4 0 0 1 8 0v3 M12 14v3',
 inspect:'M2 12Q12 -3 22 12Q12 27 2 12 M15 12a3 3 0 1 1-6 0 3 3 0 0 1 6 0'
}
const icon=k=>'<svg viewBox="0 0 24 24" aria-hidden="true"><path d="'+(paths[k]||paths.files)+'"/></svg>'
const btn=(k,c='',disabled=false)=>'<button data-act="'+k+'" class="'+c+'" '+(disabled?'disabled':'')+'>'+(paths[k]?icon(k):'')+tr(k)+'</button>'
const opt=(k,v,sel)=>'<option value="'+esc(k)+'" '+(k===sel?'selected':'')+'>'+esc(v)+'</option>'
const person=id=>model.Team.find(x=>x.ID===id)
const who=id=>person(id)?.Name+' · '+id
const me=()=>person(model.User)
const lead=()=>me().Role==='lead'
const file=v=>v.Path.split('/')[1]
const ext=v=>file(v).split('.').pop()
const tile=v=>'<span class="tile '+esc(ext(v))+'" '+(v.PreviewHash?'data-preview="'+esc(v.Path)+'" data-n="'+v.N+'"':'')+'>'+icon(ext(v)==='prtz'?'cube':ext(v)==='asmz'?'batches':'files')+'</span>'
const previewCache=new Map()
const thumbnails=new IntersectionObserver(entries=>{
 for(const {isIntersecting,target} of entries){
  if(!isIntersecting||!target.isConnected)continue
  thumbnails.unobserve(target)
  const path=target.dataset.preview,n=+target.dataset.n
  const hash=project.Files[path]?.find(v=>v.N===n)?.PreviewHash
  if(!hash)continue
  if(!previewCache.has(hash)){
   if(previewCache.size>=64)previewCache.delete(previewCache.keys().next().value)
   previewCache.set(hash,rpc({Op:'thumbnail',Project:project.ID,Refs:{[path]:n}}).then(r=>r.Data[path]).catch(()=>null))
  }
  previewCache.get(hash).then(data=>{
   if(!data||!target.isConnected)return
   const img=new Image()
   img.alt=''
   img.onload=()=>{target.replaceChildren(img);target.classList.add('rendered')}
   img.src='data:image/png;base64,'+data
  })
 }
},{rootMargin:'100px'})
const stamp=v=>new Date(v.Date).toLocaleString(languages[lang],{month:'short',day:'numeric',hour:'2-digit',minute:'2-digit'})
const badge=x=>x?'<span class="badge '+esc(x)+'">'+tr(x)+'</span>':'—'
const field=(key,content)=>'<label>'+tr(key)+content+'</label>'
const input=(key,val='',extra='')=>field(key,'<input name="'+key+'" value="'+esc(val)+'" '+extra+'>')
const alertText=e=>tr(e.Error||'offline')+(e.Detail?' · '+e.Detail:'')
function notify(msg,error=false){
 const el=$('modal').open?$('error'):$('notice')
 if(!el)return
 el.textContent=msg;el.className=error?'error':''
 clearTimeout(timer);timer=setTimeout(()=>{el.textContent='';el.className=''},error?9500:4300)
}
async function rpc(data,key=''){
 const headers={'Content-Type':'application/json'}
 if(key)headers['X-Zima-Lab']=key
 else if(model)headers['X-Pdm-Profile']=model.User
 const res=await fetch('/api',{method:'POST',headers,body:JSON.stringify(data)})
 if(!res.ok)throw {Error:'offline'}
 if(res.headers.get('Content-Type')==='application/zip')return res.blob()
 const x=await res.json()
 if(x.Error)throw x
 return x
}
function reset(){selected.clear();focus=null}
function clearFilters(){reset();search=author=status=folder='';tab='files';resetBoard()}
function login(){
 $('app').innerHTML='<form class="login"><div class="brand">'+icon('cube')+' ZIMA-CAD · PDM <span class="tag">'+tr('lab')+'</span></div>'+input('login','','type="password" maxlength="64" required autocomplete="off"')+btn('enter','primary')+'</form>'
 $('app').querySelector('form').onsubmit=async e=>{
  e.preventDefault()
  const key=e.target.elements.login.value.trim();e.target.reset()
  try{await rpc({Op:'profile',User:'eva'},key);await load()}catch(x){notify(alertText(x),true)}
 }
}
async function load(id=project?.ID||''){
 const ver=++seq
 try{
  let result=await rpc({Op:'state',Project:id})
  if(ver!==seq)return
  const tree=p=>p.Folders.some(f=>f.Mode==='tree')
  result.Projects.sort((a,b)=>Number(tree(b))-Number(tree(a))||a.ID.localeCompare(b.ID))
  if(result.Projects.length&&!result.Projects.some(p=>p.ID===id))return load(result.Projects[0].ID)
  if(model?.User!==result.User||project?.ID!==id)previewCache.clear()
  model=result;project=model.Projects.find(p=>p.ID===id)
  reset();render();document.title='PDM · '+(project?.ID||tr('setup'))
 }catch(e){if(e.Error==='login')login();else notify(alertText(e),true)}
}
function visible(v){
 return (!folder||v.Path.startsWith(folder+'/'))&&(!author||v.Author===(author==='mine'?model.User:author))&&
 (!status||v.Status===status)&&(!search||[v.Path,v.Title,v.Message].join(' ').toLowerCase().includes(search.toLowerCase()))
}
function rows(){
 if(!project)return []
 const data=[]
 for(const [path,list] of Object.entries(project.Files)){
  if(tab==='batches'){data.push(...list.filter(visible));continue}
  const picked=list.filter(visible).at(-1)
  if(picked)data.push(picked)
 }
 if(tab==='files'&&!status&&!author)for(const [path,info] of Object.entries(model.Files||{})){
  if(info.State==='new'&&!project.Files[path]){
   const local={Path:path,Status:'new',N:0,Title:'',Message:'',Author:model.User}
   if(visible(local))data.push(local)
  }
 }
 return data.sort((a,b)=>tab==='files'?a.Path.localeCompare(b.Path):(b.Date.localeCompare(a.Date)||b.Batch.localeCompare(a.Batch)||a.Path.localeCompare(b.Path)))
}
function render(){
 document.documentElement.lang=languages[lang]
 const nav=(id,key,on,count='')=>'<button class="'+(on?'on':'')+'" data-nav="'+id+'">'+icon(key)+tr(key)+'<small>'+count+'</small></button>'
 const groups=project?.Folders||[]
 const pending=Object.values(project?.Files||{}).flat().filter(v=>v.Status==='pending').length
 $('app').innerHTML='<header><div class="brand">'+icon('cube')+'ZIMA-CAD <span class="tag">PDM</span></div>'+
 '<select aria-label="'+tr('project')+'" id="project">'+model.Projects.map(p=>opt(p.ID,p.ID+' · '+p.Title,project.ID)).join('')+'</select><div class="grow"></div>'+
 '<span class="tag">'+tr('lab')+'</span><select id="profile" aria-label="'+tr('by')+'">'+model.Team.map(u=>opt(u.ID,who(u.ID)+' · '+tr(u.Role),model.User)).join('')+'</select>'+
 '<select id="language" aria-label="Language">'+languages.map((l,i)=>opt(i,l.toUpperCase(),lang)).join('')+'</select></header>'+
 '<div class="shell"><nav><div class="eyebrow">'+tr('project')+'</div>'+
 (project?boardNav(nav):'')+
 nav('files','files',tab==='files'&&!folder&&!status)+nav('batches','batches',tab==='batches'&&!status)+nav('pending','pending',status==='pending',pending)+
 '<div class="eyebrow">'+tr('folders')+'</div>'+groups.map((g,i)=>'<button data-folder="'+i+'" class="'+(folder===g.Name?'on':'')+'">'+icon('folder')+esc(g.Name)+'</button>').join('')+
 (lead()?'<div class="eyebrow">PDM</div>'+(project?btn('setup')+btn('archive'):'')+btn('newProject'):'')+
 '</nav><main><div class="bar"><h1 class="grow">'+esc(folder||tr(status||tab))+'</h1>'+btn('refresh')+(me().Role!=='reader'&&project?btn('submit','primary'):'')+'</div>'+
 '<div class="bar"><input id="search" type="search" placeholder="'+tr('search')+'" value="'+esc(search)+'">'+
 '<select id="author">'+opt('',tr('authors'),author)+opt('mine',tr('mine'),author)+model.Team.filter(a=>a.Role!=='reader').map(a=>opt(a.ID,who(a.ID),author)).join('')+'</select>'+
 '<select id="status">'+opt('',tr('all'),status)+['main','pending','returned'].map(k=>opt(k,tr(k),status)).join('')+'</select></div>'+
 '<div id="rows"></div><div class="actions" id="actions"></div></main><aside id="detail"></aside></div>'+
 '<footer class="row wrap"><span class="main">● '+esc(tr(me().Role))+'</span><span class="grow">'+tr('previewHint')+'</span>'+link(model.Root)+'</footer>'
 $('project').onchange=e=>{clearFilters();load(e.target.value)}
 $('profile').onchange=async e=>{try{await rpc({Op:'profile',User:e.target.value});clearFilters();await load()}catch(x){notify(alertText(x),true)}}
 $('language').onchange=e=>{lang=+e.target.value;render()}
 if(project&&boardTab(tab)){renderBoard();return}
 $('author').onchange=e=>{author=e.target.value;reset();draw()}
 $('status').onchange=e=>{status=e.target.value;reset();draw()}
 $('search').oninput=e=>{search=e.target.value;reset();draw()}
 draw()
}
function link(path){
 if(!path)return ''
 if(!desktop)return '<span class="path">'+icon('folder')+' '+esc(path)+'</span>'
 return '<a class="path" title="'+tr('browse')+'" href="/work?dir='+encodeURIComponent(path)+'">'+icon('folder')+' '+esc(path)+'</a>'
}
const same=(v,w)=>w&&v.Path===w.Path&&v.N===w.N
function draw(){
 const list=rows(),latest=new Map()
 for(const v of list)if(v.N&&v.Status!=='returned'&&v.N>(latest.get(v.Path)?.N||0))latest.set(v.Path,v)
 const eligible=[...latest.values()]
 if(!focus&&list.length)focus=list[0]
 if(!list.length){$('rows').innerHTML='<div class="empty">'+icon('files')+tr('empty')+'</div>';details();actions();return}
 let html='',batch=''
 for(const [i,v] of list.entries()){
  if(tab==='batches'&&batch!==v.Batch){
   if(batch)html+='</tbody></table></div>'
   batch=v.Batch;const all=Object.values(project.Files).flat().filter(x=>x.Batch===batch)
   html+='<div class="batch"><strong>'+esc(v.Message)+'</strong><small> · '+esc(who(v.Author))+' · '+stamp(v)+' · '+list.filter(x=>x.Batch===batch).length+' / '+all.length+'</small></div>'
  }
  if(!i||tab==='batches'&&list[i-1].Batch!==batch){
   html+='<div class="table"><table><thead><tr><th>'+(i?'':'<input id="selectAll" type="checkbox" aria-label="'+tr('all')+'">')+'</th><th>'+tr('name')+'</th><th>'+tr('server')+'</th><th class="optional">'+tr('by')+'</th><th>'+tr('copy')+'</th></tr></thead><tbody>'
  }
  const local=model.Files?.[v.Path]
  html+='<tr data-row="'+i+'" tabindex="0" class="'+(same(v,focus)?'active':'')+'"><td><input data-check="'+i+'" aria-label="'+esc(file(v))+'" type="checkbox" '+(same(v,selected.get(v.Path))?'checked':'')+(!v.N||v.Status==='returned'?' disabled':'')+'></td>'+
  '<td><div class="row">'+tile(v)+'<div><strong>'+esc(file(v))+'</strong><small class="title">'+esc(v.Title||v.Path.split('/')[0])+'</small></div></div></td>'+
  '<td>'+badge(v.Status)+'<small>'+(v.N?'r'+v.N:'—')+(project.Locks[v.Path]?' · '+icon('locked')+' '+esc(project.Locks[v.Path]):'')+'</small></td>'+
  '<td class="optional">'+esc(who(v.Author))+(v.Date?'<time>'+stamp(v)+'</time>':'')+'</td><td>'+badge(local?.State)+(local?.Base?'<small>r'+local.Base+'</small>':'')+'</td></tr>'
 }
 $('rows').innerHTML=html+'</tbody></table></div>'
 const all=$('selectAll')
 all.checked=!!eligible.length&&eligible.every(v=>same(v,selected.get(v.Path)))
 all.indeterminate=selected.size>0&&!all.checked
 all.onchange=()=>{selected.clear();if(all.checked)for(const v of eligible)selected.set(v.Path,v);draw()}
 for(const row of $('rows').querySelectorAll('tr[data-row]')){
  row.onclick=e=>{
   focus=list[row.dataset.row]
   if(e.target.matches('input')){if(e.target.checked)selected.set(focus.Path,focus);else selected.delete(focus.Path)}
   draw()
  }
  row.onkeydown=e=>{if(e.key==='Enter'){focus=list[row.dataset.row];details()}}
 }
 actions();details()
}
function actions(){
 const vals=[...selected.values()],can=vals.length&&vals.every(v=>v.Status==='main'&&project.Main[v.Path]===v.N)
 const review=vals.length&&vals.every(v=>v.Status==='pending')
 $('actions').innerHTML='<small>'+tr('selection')+' · '+vals.length+'</small>'+
 (lead()&&review?btn('approve','primary')+btn('return','danger'):'')+
 (model.Root?btn('sync','',!can)+btn('inspect','',!vals.length):btn('download','',!vals.length))+
  (me().Role!=='reader'&&can?btn(vals.every(v=>project.Locks[v.Path]===model.User)?'unlock':'reserve'):'')+
  (vals.length?btn('issue'):'')
}
function details(){
 const v=focus,box=$('detail')
 if(box.dataset.path!==v?.Path){box.scrollTop=0;box.dataset.path=v?.Path||''}
 thumbnails.disconnect()
 if(!v){box.innerHTML='';return}
 const versions=(project.Files[v.Path]||[]).filter(x=>!author||x.Author===(author==='mine'?model.User:author))
 const row=(k,value)=>'<div class="row"><small>'+tr(k)+'</small><strong>'+value+'</strong></div>'
 const section=(k,value)=>'<section><div class="eyebrow">'+tr(k)+'</div>'+value+'</section>'
 box.innerHTML='<div class="eyebrow">'+tr('detail')+'</div>'+tile(v)+'<h2>'+esc(file(v))+'</h2><small>'+esc(v.Title)+'</small>'+
 row('status',badge(v.Status))+row('revision',v.N?'r'+v.N+' · '+Math.ceil(v.Bytes/1024)+' kB':'—')+
 (v.Drawing?row('drawing','.'+esc(v.Drawing)):'')+row('by',esc(who(v.Author)))+
 (v.Date?'<small>'+stamp(v)+'</small>':'')+
 (v.Message?section('message','<p>'+esc(v.Message)+'</p><small>'+esc(v.Comment)+'</small>'):'')+
 (v.Reason?section('reason','<p class="danger">'+esc(v.Reason)+'</p>'):'')+
 (Object.keys(v.Deps||{}).length?section('deps',Object.entries(v.Deps).map(([k,n])=>'<p>'+esc(k)+' · r'+n+'</p>').join('')):'')+
 (v.N?'<div class="row wrap">'+btn('uses')+btn('issue')+'</div>'+fileThreads(v):'')+
 (versions.length?section('history',versions.slice().reverse().map(x=>'<button class="listbtn '+(x.N===v.N?'on':'')+'" data-rev="'+x.N+'"><span>r'+x.N+'</span><span>'+badge(x.Status)+'<small>'+esc(x.Author)+' · '+stamp(x)+'</small></span></button>').join('')+
 '<div class="row">'+(model.Root?btn('inspect'):'')+(model.Root&&project.Main[v.Path]===v.N?btn('sync'):'')+(!desktop?btn('download'):'')+'</div>'):'')
 document.querySelectorAll('[data-preview]:not(.rendered)').forEach(el=>thumbnails.observe(el))
}
function usages(v){
 // Follow the exact edges of approved and pending snapshots. A parent can pin an
 // older revision of a subassembly after its replacement was published.
 const parents=new Map(),edges=[],seen=new Set()
 for(const list of Object.values(project.Files))for(const parent of list){
  if(parent.Status==='returned')continue
  for(const [path,n] of Object.entries(parent.Deps||{})){
   if(!parents.has(path))parents.set(path,[])
   parents.get(path).push({parent,n})
  }
 }
 const queue=[{path:v.Path}]
 const linked=new Set()
 for(let i=0;i<queue.length;i++){
  const {path,rev}=queue[i]
  for(const {parent,n} of parents.get(path)||[]){
   if(rev!==undefined&&n!==rev)continue
   if(rev===undefined)linked.add(n)
   const key=parent.Path+'#'+parent.N+'#'+path
   if(seen.has(key))continue
   seen.add(key)
   edges.push('<div class="usage"><small>'+esc(path)+' · <b class="'+(rev===undefined&&n!==v.N?'pending':'')+'">r'+n+'</b></small><div class="row">'+icon(ext(parent)==='asmz'?'batches':'files')+
    '<strong>'+esc(parent.Path)+' · r'+parent.N+'</strong>'+badge(parent.Status)+'</div></div>')
   queue.push({path:parent.Path,rev:parent.N})
  }
 }
 const other=linked.size&&!linked.has(v.N)?'<div class="other-revisions">'+tr('otherRevisions')+' '+[...linked].sort((a,b)=>a-b).map(n=>'r'+n).join(', ')+'</div>':''
 modal('uses','<strong>'+esc(v.Path)+' · r'+v.N+'</strong>'+other+'<p>'+tr('usesHint')+'</p>'+
  (edges.join('')||'<p class="empty">'+tr('empty')+'</p>'),null,null)
}

function modal(title,body,ok,run){
 const dlg=$('modal')
 dlg.innerHTML='<form id="form"><h2>'+tr(title)+'</h2>'+body+'<p class="error" id="error"></p><div class="actions">'+
 '<button type="button" id="cancel">'+tr(ok?'cancel':'close')+'</button>'+(ok?'<button class="primary" type="submit">'+tr(ok)+'</button>':'')+'</div></form>'
 $('cancel').onclick=()=>dlg.close()
 $('form').onsubmit=async e=>{
  e.preventDefault();if(busy||!run)return
  busy=true;e.submitter.disabled=true
  try{
   const next=await run(new FormData(e.target))
   if(next===false)return
   dlg.close()
   await load(next||project?.ID);notify(tr('saved'))
  }catch(x){notify(alertText(x),true)}finally{busy=false;e.submitter.disabled=false}
 }
 dlg.showModal()
}
const changeId=()=>crypto.randomUUID()
const refs=vs=>Object.fromEntries(vs.map(v=>[v.Path,v.N]))
const expected=vs=>Object.fromEntries(vs.map(v=>[v.Path,project.Main[v.Path]||0]))
const versionList=vs=>vs.map(v=>'<p class="path">'+esc(v.Path)+' · r'+v.N+'</p>').join('')
function decision(k,vs){
 const id=changeId()
 modal(k,versionList(vs)+(k==='return'?input('reason','','required'):'') ,k,async data=>{
  await rpc({Project:project.ID,Op:k,ID:id,Message:data.get('reason')||'',Refs:refs(vs),Expected:expected(vs)})
 })
}
function fileDialog(){
 let pending=[],id=changeId()
 const available=Object.entries(model.Files||{}).filter(([path,v])=>v.CanSubmit&&(['new','changed'].includes(v.State)||
  (v.State==='current'&&Object.keys(project.Files[path]?.find(x=>x.N===v.Base)?.Deps||{}).length)))
 const renderItem=(name,i)=>'<fieldset><legend>'+esc(name)+'</legend>'+
  input('title',project.Files[name]?.at(-1)?.Title||'')+input('comment')+
  (name.endsWith('.drwz')?input('drawing','00','pattern="[0-9]{2}"'):'')+'</fieldset>'
 modal('checkin',field('folders','<select id="target">'+project.Folders.map(f=>opt(f.Name,f.Name,folder)).join('')+'</select>')+
 '<small id="rules"></small>'+field('choose','<input id="pick" type="file" multiple>')+
 (available.length?'<fieldset id="local"><legend>'+tr('copy')+'</legend>'+available.map(([k,v])=>
  '<label><input type="checkbox" value="'+esc(k)+'"><span>'+esc(k)+'</span>'+badge(v.State)+'</label>').join('')+'</fieldset>':'')+
 '<div id="items"></div>'+field('message','<textarea name="message" required maxlength="1600"></textarea>')+'<div id="needed" role="alert"></div>','submit',async data=>{
  $('needed').replaceChildren()
  if(!pending.length)throw {Error:'selection'}
  const items=[]
  for(const [i,it] of pending.entries()){
   const fs=$('items').children[i]
   const f={Path:it.name,Base:model.Files?.[it.name]?.Base??(model.Root?0:project.Main[it.name]||0),
    Title:fs.querySelector('[name=title]').value,Comment:fs.querySelector('[name=comment]').value,
    Drawing:fs.querySelector('[name=drawing]')?.value||'',Deps:{}}
   if(it.file){
    if(it.file.size>32*1024*1024)throw {Error:'size'}
    const bytes=new Uint8Array(await it.file.arrayBuffer())
    let b='';for(let j=0;j<bytes.length;j+=16000)b+=String.fromCharCode(...bytes.subarray(j,j+16000))
    f.Data=btoa(b)
    if(/\.(prtz|asmz|drwz)$/i.test(it.name)){
     const text=new TextDecoder().decode(bytes)
     for(const m of text.matchAll(/"([^"\r\n]*\.(?:prtz|asmz|drwz))"/gi)){
      const dep=$('target').value+'/'+m[1]
      if(dep!==it.name)f.Deps[dep]=model.Files?.[dep]?.Base??(model.Root?0:project.Main[dep]||0)
     }
    }
   }
   items.push(f)
  }
  try{
   await rpc({Project:project.ID,Op:pending[0].file?'checkin':'submit',ID:id,Items:items,Message:data.get('message')})
  }catch(e){
   if(e.Error!=='dirtyDependency'||!e.Required?.length||pending[0].file)throw e
   const options=[...document.querySelectorAll('#local input')]
   const fields=e.Required.map(path=>options.find(x=>x.value===path))
   const ready=fields.every(Boolean)
   $('needed').innerHTML='<p>'+tr(ready?'missingGroup':'checkScope')+'</p>'+
    e.Required.map(k=>'<strong>'+esc(k)+'</strong>').join('')+
    (ready?'<button type="button" id="include">'+icon('newProject')+tr('include')+'</button>':'')
   if(ready)$('include').onclick=()=>{
    for(const field of fields)field.checked=true
    update()
    $('local').scrollIntoView({block:'center'})
   }
   $('needed').scrollIntoView({block:'center'})
   return false
  }
  clearFilters();tab='batches'
 })
 function update(){
  $('needed').replaceChildren()
  $('error').textContent=''
  const drafts=new Map([...$('items').children].map(fs=>[fs.querySelector('legend').textContent,fs]))
  const target=$('target').value,f=project.Folders.find(f=>f.Name===target)
  const hint=f.Prefix+(f.Mode==='tree'?'-0000-0000':'0'.repeat(f.Width))
  $('rules').textContent=hint+' · '+f.Extensions.join(', ')+' · '+(f.Ranges||[]).map(r=>r.User+' '+r.From+'–'+r.To+(r.Closed?' ('+tr('closed')+')':'')).join(' / ')
  pending=[...$('pick').files].map(file=>({name:target+'/'+file.name,file}))
  if(!pending.length&&$('local'))pending=[...$('local').querySelectorAll('input:checked')].map(x=>({name:x.value}))
  $('items').replaceChildren()
  for(const [i,x] of pending.entries()){
   if(drafts.has(x.name))$('items').append(drafts.get(x.name))
   else $('items').insertAdjacentHTML('beforeend',renderItem(x.name,i))
  }
 }
 $('target').onchange=update
 $('pick').onchange=()=>{document.querySelectorAll('#local input').forEach(x=>x.checked=false);update()}
 if($('local'))$('local').onchange=()=>{$('pick').value='';update()}
 update()
}
function settings(create){
 const start=create?{ID:'',Title:'',Folders:[{Name:'02-CAD',Mode:'tree',Prefix:'ZE0026',Width:2,Extensions:['prtz','asmz','drwz'],Ranges:[]}]}:project
 const add=f=>{
  const id=$('folders').childElementCount
  $('folders').insertAdjacentHTML('beforeend','<fieldset><legend>'+tr('folders')+' '+(id+1)+'</legend>'+
   '<div class="row">'+input('folders',f.Name,'required')+field('template','<select name="mode">'+['tree','line','docs'].map(m=>opt(m,tr(m),f.Mode)).join('')+'</select>')+'</div>'+
   '<div class="row">'+input('prefix',f.Prefix,'required')+input('width',f.Width,'type="number" min="1" max="8" required')+input('extension',f.Extensions.join(','),'required')+'</div>'+
   '<div class="path"><small class="main" data-example></small></div><small>'+tr('range')+'</small>'+model.Team.filter(a=>a.Role==='author').map(a=>{
    const ranges=(f.Ranges||[]).filter(x=>x.User===a.ID)
    if(!ranges.length)ranges.push(null)
    return ranges.map(r=>{
    return '<div class="row" data-user="'+a.ID+'"><strong class="grow">'+esc(who(a.ID))+'</strong>'+input('from',r?.From??'','type="number" min="0"')+input('to',r?.To??'','type="number" min="0"')+field('closed','<input type="checkbox" name="closed" '+(r?.Closed?'checked':'')+'>')+'</div>'
    }).join('')
   }).join('')+'</fieldset>')
  const row=$('folders').lastElementChild
  const get=k=>row.querySelector('[name='+k+']')
  const hint=()=>{
   const tree=get('mode').value==='tree',width=get('width')
   width.disabled=tree
   if(tree)width.value='2'
   const types=get('extension').value.toLowerCase().split(/[, ]+/).filter(Boolean)
   const digits=Math.max(1,Math.min(8,Math.trunc(+width.value)))
   const number=String(get('from')?.value||1).padStart(digits,'0')
   const prefix=get('prefix').value
   const example=ext=>prefix+(tree?'-'+number+'02-03'+(ext==='asmz'?'00':'01'):number)+'.'+ext
   row.querySelector('[data-example]').textContent=types.slice(0,2).map(example).join(' · ')
  }
  row.oninput=hint
  hint()
 }
 const id=changeId()
 modal(create?'newProject':'setup',input('project',start.ID,create?'required':'readonly')+input('title',start.Title,'required')+
 '<div id="folders"></div><button id="addFolder" type="button">'+icon('newProject')+tr('newFolder')+'</button>','save',async data=>{
  const setup={ID:data.get('project'),Title:data.get('title'),Config:start.Config||'',Folders:[...$('folders').children].map(fs=>{
   const g=k=>fs.querySelector('[name='+k+']').value
   const f={Name:g('folders'),Mode:g('mode'),Prefix:g('prefix'),Width:+g('width'),Extensions:g('extension').toLowerCase().split(/[, ]+/).filter(Boolean),Ranges:[]}
   for(const el of fs.querySelectorAll('[data-user]')){
    const from=el.querySelector('[name=from]').value,to=el.querySelector('[name=to]').value
    if(from===''&&to==='')continue
    if(!from||!to)throw {Error:'range'}
    f.Ranges.push({User:el.dataset.user,From:+from,To:+to,Closed:el.querySelector('[name=closed]').checked})
   }
   return f
  })}
  if(create&&model.Projects.some(p=>p.ID.toLowerCase()===setup.ID.toLowerCase()))throw {Error:'conflict',Detail:setup.ID}
  await rpc({Project:setup.ID,Op:'setup',ID:id,Setup:setup})
  clearFilters();return setup.ID
 })
 start.Folders.forEach(add)
 $('addFolder').onclick=()=>add({Name:'',Mode:'line',Prefix:'K-',Width:6,Extensions:['prtz','asmz'],Ranges:[]})
}
async function run(k,vs){
 if(k==='issue')return compose('issue',vs)
 if(k==='refresh')return load()
 if(k==='submit')return fileDialog()
 if(k==='uses')return usages(vs[0])
 if(k==='setup'||k==='newProject')return settings(k==='newProject')
 if(k==='approve'||k==='return')return decision(k,vs)
 const r=await rpc({Project:project.ID,Op:k==='download'?'zip':k,ID:changeId(),Refs:refs(vs)})
 if(k==='inspect'){modal('inspect','<p class="path">'+link(r.Root)+'</p>',null,null);return}
 if(k==='archive'){modal('archive','<p>'+tr('preserve')+'</p>'+Object.entries(r.Preview).map(([v,n])=>'<p>'+esc(v)+' · '+Math.ceil(n/1024)+' kB</p>').join(''),null,null);return}
 if(k==='download'){
  const a=document.createElement('a');a.href=URL.createObjectURL(r);a.download=project.ID+'.zip';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),3000);return
 }
 await load();notify(tr('saved'))
}
$('app').addEventListener('click',async e=>{
 const b=e.target.closest('button');if(!b||busy)return
 const d=b.dataset
 if(d.nav||d.folder!==undefined){
  clearFilters()
  if(boardTab(d.nav))tab=d.nav
  if(d.folder!==undefined)folder=project.Folders[+d.folder].Name
  if(d.nav==='batches')tab='batches'
  if(d.nav==='pending'){status='pending';tab='batches'}
  render();return
 }
 if(d.rev){focus=project.Files[focus.Path].find(x=>x.N===+d.rev);details();return}
 if(!d.act||['enter','note','assign','group'].includes(d.act))return
 busy=true
 try{await run(d.act,b.closest('aside')?[focus]:[...selected.values()])}catch(x){notify(alertText(x),true)}finally{busy=false}
})
fetch('/languages.json').then(r=>r.json()).then(c=>{catalog=c;load()})
