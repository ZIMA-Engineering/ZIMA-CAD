'use strict'
let topicID='',boardFilter='',personFilter='',groupFilter='',folderFilter=''
const resetBoard=()=>{topicID=boardFilter=personFilter=groupFilter=folderFilter=''}
const boardTab=k=>['work','threads','people','audit'].includes(k)
const topics=()=> (model.Board?.Topics||[]).filter(t=>t.Project===project.ID)
const groups=()=> Object.entries(model.Board?.Groups||{}).filter(([,g])=>g.Project===project.ID)
const issues=t=>topics().filter(x=>x.Target===t.ID&&x.Kind==='issue')
const unread=t=>t.Audience.includes(model.User)&&t.Log.length>(model.Board.Seen[t.ID]||0)
const waiting=t=>t.Owner===model.User&&(t.Status==='ready'||t.Status==='addressed')||issues(t).some(x=>x.Owner===model.User&&x.Status==='addressed')
const human=u=>esc(who(u))
const selectField=(k,options)=>field(k,'<select name="'+k+'">'+options+'</select>')
const personOptions=(arr,selected)=>arr.map(a=>opt(a.ID,who(a.ID),selected)).join('')
const roster=()=>model.Team.filter(a=>a.ID!==model.User)
const multiple=(arr,include=[])=>'<fieldset class="roster">'+arr.map(a=>'<label><input type="checkbox" name="people" value="'+esc(a.ID)+'" '+(include.includes(a.ID)?'checked':'')+'>'+human(a.ID)+'</label>').join('')+'</fieldset>'
const displayTime=at=>stamp({Date:at})
function boardNav(nav){
 const all=topics()
 const count=fn=>all.filter(fn).length||''
 return nav('work','work',tab==='work',count(t=>t.Kind==='assign'&&t.Status!=='accepted'))+
 nav('threads','threads',tab==='threads',count(t=>t.Kind!=='assign'&&unread(t)))+
 nav('people','people',tab==='people')+(lead()?nav('audit','audit',tab==='audit'):'')
}
function jump(t){
 resetBoard()
 topicID=t.ID; tab=t.Kind==='assign'?'work':'threads';boardFilter='all'
 render()
}
function threadLink(t){
 return '<button class="listbtn threadLink" data-topic="'+esc(t.ID)+'">'+(t.Status?badge(t.Status):'')+
 '<span>'+esc(t.Log[0].Text.slice(0,100))+'</span></button>'
}
function fileThreads(v){
 return topics().filter(t=>t.Kind==='issue'&&t.Log.some(e=>e.Refs?.[v.Path]===v.N)).map(threadLink).join('')
}
function change(action,data={},topic=null){
 const id=changeId()
 return async form=>{
  const q=typeof data==='function'?data(form):data
  await rpc({Project:project.ID,Op:'collaborate',ID:id,...q,Action:{Kind:action,Topic:topic?.ID||'',Revision:topic?.Log.length||0,...q.Action}})
  if(['issue','note','assign'].includes(action)){
   resetBoard();tab=action==='assign'?'work':'threads';topicID=id
  }
 }
}
const memo=required=>field('message','<textarea name="body" maxlength="1600" '+(required?'required':'')+'></textarea>')
function compose(kind,versions=[],job=null){
 const direct=kind==='issue'
 const authors=roster()
 const team=groups().filter(([,g])=>lead()||g.Lead===model.User||g.Members.includes(model.User))
 const target=job?'<strong>'+human(job.User)+'</strong><p>'+esc(job.Log[0].Text)+'</p>':direct?
  selectField('recipient',personOptions(authors,versions[0]?.Author)):
  selectField('group',opt('',tr('recipients'))+team.map(([id,g])=>opt(id,g.Name)).join(''))+multiple(authors)
 modal(kind,target+versionList(versions)+memo(true),'send',change(kind,d=>({
  User:direct?(job?.User||d.get('recipient')):'',Message:d.get('body'),Refs:refs(versions),
  Action:{Target:job?.ID,People:d.getAll('people'),Group:d.get('group')||''}
 })))
 const g=$('form').elements.group
 if(g)g.onchange=()=>{$('form').querySelector('.roster').disabled=!!g.value}
}
function assignment(){
 const permitted=groups().map(([,g])=>g).filter(g=>g.Lead===model.User)
 const folders=project.Folders.filter(f=>lead()||permitted.some(g=>g.Folder===f.Name))
 modal('assign',selectField('folders',folders.map(f=>opt(f.Name,f.Name)).join(''))+
 selectField('recipient','')+'<p class="muted" id="numbers"></p><div class="row">'+
 input('from',0,'type="number" min="0" required')+input('to',0,'type="number" min="0" required')+'</div>'+memo(true),'assign',
 change('assign',d=>({User:d.get('recipient'),Message:d.get('body'),Action:{Folder:d.get('folders'),From:+d.get('from'),To:+d.get('to')}})))
 const el=$('form').elements
 const ranges=()=>folders.find(f=>f.Name===el.folders.value).Ranges||[]
 el.recipient.onchange=()=>{
  const existing=ranges().find(r=>r.User===el.recipient.value&&!r.Closed)
  el.from.value=existing?.From??0; el.to.value=existing?.To??0
 }
 el.folders.onchange=()=>{
  el.recipient.innerHTML=personOptions(roster().filter(a=>a.Role==='author'&&(lead()||permitted.some(g=>g.Folder===el.folders.value&&g.Members.includes(a.ID)))))
  $('numbers').textContent=ranges().map(r=>who(r.User)+' '+r.From+'–'+r.To).join(' · ')
  el.recipient.onchange()
 }
 el.folders.onchange()
}
function teamDialog(id){
 const g=model.Board.Groups?.[id]||{}
 modal('group',input('name',g.Name,'required maxlength="100"')+
 selectField('lead',personOptions(model.Team.filter(a=>a.Role!=='reader'),g.Lead))+
 selectField('folders',project.Folders.map(f=>opt(f.Name,f.Name,g.Folder)).join(''))+multiple(model.Team,g.Members),
 'save',change('group',d=>({User:d.get('lead'),Action:{Group:id,Name:d.get('name'),Folder:d.get('folders'),People:d.getAll('people')}})))
}
function renderPeople(main,detail){
 main.innerHTML='<div class="bar"><h1 class="grow">'+tr('people')+'</h1>'+btn('refresh')+(lead()?btn('group','primary'):'')+'</div><div id="rows">'+
 '<div class="table"><table><thead><tr><th>'+tr('name')+'</th><th>'+tr('skills')+'</th></tr></thead><tbody>'+
 model.Team.map(a=>'<tr><td>'+human(a.ID)+'<small>'+tr(a.Role)+'</small></td><td>'+esc((model.Board.Skills?.[a.ID]||[]).join(', '))+
 (lead()?'<button class="listbtn" data-skills="'+a.ID+'">'+tr('edit')+'</button>':'')+'</td></tr>').join('')+'</tbody></table></div></div>'
 detail.innerHTML='<h2>'+tr('teams')+'</h2>'+groups().map(([id,g])=>'<section><h3>'+esc(g.Name)+'</h3><p>'+esc(g.Folder)+'</p><small>'+tr('lead')+' · '+human(g.Lead)+'</small><p>'+g.Members.map(human).join('<br>')+'</p>'+
 (lead()?'<button data-group="'+esc(id)+'">'+tr('edit')+'</button>':'')+'</section>').join('')
}
function renderAudit(main,detail){
 const list=(model.Events||[]).filter(e=>e.Project===project.ID).reverse()
 main.innerHTML='<div class="bar"><h1 class="grow">'+tr('audit')+'</h1>'+btn('refresh')+'</div>'+
 '<div class="bar"><input id="auditText" placeholder="'+tr('search')+'"><input id="auditDate" type="date"></div><div id="rows"></div>'
 detail.innerHTML='<h2>'+esc(project.Title)+'</h2><p>'+tr('auditHint')+'</p>'
 const filter=()=>{
  const needle=$('auditText').value.toLowerCase(),date=$('auditDate').value
  $('rows').innerHTML=list.filter(e=>(!date||e.At.startsWith(date))&&[who(e.Actor),tr(e.Op),e.ID,...Object.keys(e.Refs||{})].join(' ').toLowerCase().includes(needle))
   .map(e=>'<article><small>'+displayTime(e.At)+' · '+human(e.Actor)+'</small><h3>'+esc(tr(e.Op))+'</h3><div class="path">'+esc(Object.keys(e.Refs||{}).join(', '))+'</div></article>').join('')||tr('empty')
 }
 $('auditText').oninput=$('auditDate').onchange=filter;filter()
}
function showTopic(t,detail){
 const owner=t.Owner===model.User,assignee=t.User===model.User
 const work=t.Kind==='assign',issue=t.Kind==='issue'
 const participants=t.Audience.map(human).join(', ')
 const controls=[]
 if(unread(t))controls.push('seen')
 if(t.Audience.includes(model.User))controls.push('reply')
 if(work){
  if(!assignee)controls.push('issue')
  if(assignee&&t.Status!=='accepted'){
   if(t.Blocked)controls.push('resume')
   else controls.push(...(t.Status==='working'?[]:['working']),'blocked','ready')
  }
  if(owner&&t.Status==='ready'&&!t.Blocked)controls.push('revise','accepted')
 }
 if(issue){
  if(owner&&t.Status==='addressed')controls.push('resolved')
  if(owner&&t.Status!=='open')controls.push('reopen')
  if(assignee&&t.Status==='open')controls.push('addressed')
 }
 const parent=topics().find(x=>x.ID===t.Target)
 detail.innerHTML='<div class="eyebrow">'+tr(t.Kind)+'</div><p>'+participants+'</p>'+
 (t.Group?'<strong>'+esc(model.Board.Groups?.[t.Group]?.Name)+'</strong>':'')+(parent?threadLink(parent):'')+
 '<div class="bar threadActions">'+controls.map(k=>btn(k,k==='ready'||k==='addressed'||k==='resolved'?'primary':'')).join('')+'</div>'+
 t.Log.map((e,i)=>'<section><small>'+human(e.Actor)+' · '+displayTime(e.At)+'</small><h3>'+tr(e.Kind)+'</h3><p class="path">'+esc(e.Text)+'</p>'+
 (Object.keys(e.Refs||{}).length?Object.entries(e.Refs).map(([k,n])=>'<button class="listbtn" data-path="'+esc(k)+'" data-version="'+n+'">'+esc(k)+' · r'+n+'</button>').join('')+
 '<button data-snapshot="'+i+'">'+tr(model.Root?'inspect':'download')+'</button>':'')+'</section>').join('')+
 issues(t).map(threadLink).join('')
 detail.querySelectorAll('[data-path]').forEach(b=>b.onclick=()=>{
  const v=project.Files[b.dataset.path]?.find(v=>v.N===+b.dataset.version)
  if(!v){notify(tr('denied'),true);return}
  clearFilters();focus=v;render()
 })
 detail.querySelectorAll('[data-snapshot]').forEach(b=>b.onclick=async()=>{
  const vs=Object.entries(t.Log[+b.dataset.snapshot].Refs).map(([k,n])=>({Path:k,N:n}))
  try{await run(model.Root?'inspect':'download',vs)}catch(e){notify(alertText(e),true)}
 })
 detail.querySelectorAll('[data-act]').forEach(b=>b.onclick=e=>{
  e.stopPropagation()
  const k=b.dataset.act
  if(k==='issue'){
   const recent=t.Log.findLast(e=>e.Kind==='ready')?.Refs||{}
   return compose(k,Object.values(project.Files).flat().filter(v=>recent[v.Path]===v.N),t)
  }
  const attach=['ready','addressed'].includes(k)
  const versions=Object.values(project.Files).flat().filter(v=>{
   if(v.Author!==model.User||v.Status==='returned')return false
   if(!work)return !t.Log[0].Refs||!Object.keys(t.Log[0].Refs).length||t.Log[0].Refs[v.Path]<v.N
   const f=project.Folders.find(x=>x.Name===t.Folder)
   if(!f||!v.Path.startsWith(f.Name+'/'))return false
   const num=v.Path.split('/')[1].split('.')[0].slice(f.Prefix.length)
   const n=+(f.Mode==='tree'?num.slice(1,3):num)
   return t.From<=n&&n<=t.To
  })
  const list=attach?'<fieldset class="roster"><legend>'+tr('selection')+'</legend>'+versions.map((v,i)=>'<label><input type="checkbox" name="refs" value="'+i+'">'+esc(v.Path)+' · r'+v.N+' · '+stamp(v)+'</label>').join('')+'</fieldset>':''
  modal(k,'<strong>'+esc(t.Log[0].Text)+'</strong>'+list+(k==='seen'?'':memo(['blocked','revise','reply'].includes(k))),k,
  change(k,d=>{
   const vs=d.getAll('refs').map(i=>versions[+i])
   if(attach&&(!vs.length||vs.length!==Object.keys(refs(vs)).length))throw {Error:'selection'}
   return {Message:d.get('body')||'',Refs:refs(vs)}
  },t))
 })
}

function renderBoard(){
 const main=document.querySelector('main'),detail=$('detail')
 if(tab==='people')return renderPeople(main,detail)
 if(tab==='audit'&&lead())return renderAudit(main,detail)
 const work=tab==='work'
 const canAssign=lead()||groups().some(([,g])=>g.Lead===model.User)
 const filters=work?['assigned','working','blocked','ready','revise','accepted']:['note','open','addressed','resolved']
 const visibleTopics=topics().filter(t=>work===(t.Kind==='assign'))
 const options=(xs,v)=>xs.map(k=>opt(k,tr(k),v)).join('')
 main.innerHTML='<div class="bar"><h1 class="grow">'+tr(tab)+'</h1>'+btn('refresh')+
 (work?(canAssign?btn('assign','primary'):''):btn('note')+btn('issue','primary'))+'</div>'+
 '<div class="bar"><select id="boardFilter">'+options(['activeWork','all','waiting','unread',...filters],boardFilter)+'</select>'+
 '<select id="personFilter">'+opt('',tr('allPeople'))+personOptions(model.Team,personFilter)+'</select>'+
 '<select id="groupFilter">'+opt('',tr('teams'))+groups().map(([id,g])=>opt(id,g.Name,groupFilter)).join('')+'</select>'+
 (work?'<select id="folderFilter">'+opt('',tr('folders'))+project.Folders.map(f=>opt(f.Name,f.Name,folderFilter)).join('')+'</select>':'')+'</div><div id="rows"></div>'
 const team=model.Board.Groups?.[groupFilter]
 const match=t=>{
  if(personFilter&&!(work?t.User===personFilter:t.Audience.includes(personFilter)))return false
  if(team&&(work?team.Folder!==t.Folder||!team.Members.includes(t.User):t.Group!==groupFilter))return false
  if(work&&folderFilter&&t.Folder!==folderFilter)return false
  switch(boardFilter){
  case 'all':return true
  case 'unread':return unread(t)
  case 'waiting':return waiting(t)
  case 'blocked':return !!t.Blocked
  case 'note':return t.Kind==='note'
  case '':case 'activeWork':return !['resolved','accepted'].includes(t.Status)
  default:return t.Status===boardFilter
  }
 }
 const list=visibleTopics.filter(match).sort((a,b)=>b.Log.at(-1).At.localeCompare(a.Log.at(-1).At))
 const pick=list.find(x=>x.ID===topicID)||list[0]
 $('rows').innerHTML=list.map(t=>{
  const last=t.Log.at(-1),notes=issues(t)
  const next=work&&t.Status!=='accepted'?(t.Status==='ready'&&!t.Blocked?t.Owner:t.User):''
  return '<button class="taskCard '+(pick===t?'picked':'')+'" data-card="'+esc(t.ID)+'">'+
  '<div class="row wrap">'+(unread(t)?'<span class="newDot" title="'+tr('unread')+'"></span>':'')+badge(t.Status||t.Kind)+(t.Blocked?badge('blocked'):'')+
  '<small>'+displayTime(last.At)+'</small></div><h3>'+esc(t.Log[0].Text)+'</h3>'+
  (work?'<small>'+esc(t.Folder)+' · '+t.From+'–'+t.To+'</small>':'')+
  '<p>'+human(t.Owner)+' → '+t.Audience.slice(1).map(human).join(', ')+'</p>'+
  (t.Blocked?'<p class="danger">'+esc(t.Blocked)+'</p>':'')+
  (last.Text&&last!==t.Log[0]&&last.Text!==t.Blocked?'<small>'+esc(last.Text)+'</small>':'')+
  (work?'<div class="row wrap">'+(next?'<small>'+tr('nextActor')+' · '+human(next)+'</small>':'')+
  ['open','addressed'].map(k=>notes.some(n=>n.Status===k)?'<span class="badge '+k+'">'+tr(k)+' '+notes.filter(n=>n.Status===k).length+'</span>':'').join('')+'</div>':'')+'</button>'
 }).join('')||'<p class="empty">'+tr('empty')+'</p>'
 detail.innerHTML=''
 if(pick)showTopic(pick,detail)
 for(const el of main.querySelectorAll('select'))el.onchange=()=>{
  boardFilter=$('boardFilter').value;personFilter=$('personFilter').value;groupFilter=$('groupFilter').value;folderFilter=$('folderFilter')?.value||''
  topicID='';renderBoard()
 }
 main.querySelectorAll('[data-card]').forEach(b=>b.onclick=()=>{
  topicID=b.dataset.card
  main.querySelectorAll('[data-card]').forEach(x=>x.classList.toggle('picked',x===b))
  showTopic(list.find(t=>t.ID===topicID),detail);detail.scrollTop=0
 })
}
document.addEventListener('click',e=>{
 const d=e.target.closest('button')?.dataset
 if(!d||busy||!model)return
 if(d.topic){const t=topics().find(t=>t.ID===d.topic);if(t)jump(t);return}
 if(d.skills)return modal('skills','<strong>'+human(d.skills)+'</strong>'+input('skills',(model.Board.Skills?.[d.skills]||[]).join(', ')),
 'save',change('skills',f=>({User:d.skills,Action:{Skills:f.get('skills').split(',').map(s=>s.trim()).filter(Boolean)}})))
 if(d.group)return teamDialog(d.group)
 if(d.act==='group')return teamDialog('')
 if(d.act==='assign')return assignment()
 if(d.act==='note')return compose('note')
},true)
