"use strict";
(()=>{
  const dialog=$("syncDialog"), block=8*1024*1024, pageSize=100;
  let destination,files,entries,filtered,page,job,needsRefresh,uploading;
  function busy(value){
    for(const id of ["pickLocal","chooseSync","syncPages","comparison"])$(id).inert=value;
    $("syncProgress").hidden=!value;
    $("upload").disabled=value;
  }
  function progress(label,n,total,path=""){
    $("syncProgress").max=total||1;
    $("syncProgress").value=n;
    $("syncStatus").textContent=label+" "+n+" / "+total+"  "+path;
  }
  function error(code){
    $("syncError").textContent=t[code]||t.problem;
    $("syncError").hidden=false;
    $("syncError").scrollIntoView({block:"nearest"});
  }
  async function post(route,body,signal){
    const res=await fetch("/api/sync/"+route,{method:"POST",body,signal,redirect:"error",
      headers:{"X-Storage-Sync":"1","Content-Type":typeof body==="string"?"application/json":"application/octet-stream"}});
    if(!res.ok){
      if(res.status===401){reset();report(401)}
      throw res.status===409?"serverChanged":res.status===403?404:res.status;
    }
    return await res.json();
  }
  async function fingerprint(file,signal){
    const hashes=new Uint8Array(Math.max(1,Math.ceil(file.size/block))*32);
    for(let i=0;i<hashes.length;i+=32){
      signal.throwIfAborted();
      const start=i/32*block;
      const data=await file.slice(start,start+block).arrayBuffer();
      hashes.set(new Uint8Array(await crypto.subtle.digest("SHA-256",data)),i);
    }
    const result=hashes.length===32?hashes:new Uint8Array(await crypto.subtle.digest("SHA-256",hashes));
    return Array.from(result,n=>n.toString(16).padStart(2,"0")).join("");
  }
  // Exclude private and internal names before even sending the comparison.
  // The server independently applies its own policy to every target.
  function eligible(path){
    return path.split("/").every(p=>p&&!/^[.]|[. ]$|[\\:\x00-\x1f]|\.(tmp|part)$/i.test(p)&&
      !/^(0000-index|ftp-server\.conf)$/i.test(p))&&
      !/(^|\/)(config\.ini|credentials\.(ini|json)|accounts\.json|id_rsa|id_ed25519|desktop\.ini|thumbs\.db)$|\.(key|pem|pfx|p12|env)$/i.test(path);
  }
  const bytes=n=>n.toLocaleString(lang)+" B";
  function selection(){
    let count=0,total=0,replace=0;
    for(const item of entries)if(item.selected){
      count++;total+=item.file.size;
      if(item.state==="different")replace++;
    }
    $("syncSelection").textContent=t.selected+" "+count+" · "+bytes(total)+" · "+t.replace+" "+replace;
    $("upload").disabled=!count;
  }
  function render(){
    const body=$("comparison");
    body.replaceChildren();
    for(const item of filtered.slice(page*pageSize,(page+1)*pageSize)){
      const row=tag("tr"),cell=tag("td");
      if(item.state==="newFile"||item.state==="different"){
        const box=tag("input");box.type="checkbox";box.checked=item.selected;
        box.setAttribute("aria-label",item.path);
        box.onchange=()=>{item.selected=box.checked;selection()};
        cell.append(box);
      }
      const info=(size,stamp)=>{
        const el=tag("td",bytes(size));
        el.append(tag("small",new Date(stamp).toLocaleString(lang)));
        return el;
      };
      row.className=item.state;
      row.append(cell,tag("td",item.path),tag("td",t[item.state]),info(item.file.size,item.file.lastModified),
        item.remote?.Current?info(item.remote.Size,item.remote.Changed*1000):tag("td","—"));
      body.append(row);
    }
    $("syncPages").hidden=filtered.length<=pageSize;
    $("pageNumber").textContent=(page+1)+" / "+Math.ceil(filtered.length/pageSize);
    $("previousPage").disabled=page===0;
    $("nextPage").disabled=(page+1)*pageSize>=filtered.length;
    body.closest(".sync-table").scrollTop=0;
  }
  $("previousPage").onclick=()=>{page--;render()};
  $("nextPage").onclick=()=>{page++;render()};
  $("syncFilter").oninput=()=>{
    const query=$("syncFilter").value.toLocaleLowerCase(lang);
    filtered=entries.filter(item=>item.path.toLocaleLowerCase(lang).includes(query));
    page=0;render();
  };
  function choose(test){
    for(const item of entries)item.selected=test(item.state);
    $("syncFilter").value="";$("syncFilter").oninput();selection();
  }
  $("newOnly").onclick=()=>choose(state=>state==="newFile");
  $("allChanges").onclick=()=>choose(state=>state==="newFile"||state==="different");
  $("selectNone").onclick=()=>choose(()=>false);

  async function compare(){
    job?.abort();job=new AbortController();
    const {signal}=job;
    busy(true);
    $("syncCancel").textContent=t.cancel;
    $("review").hidden=$("syncError").hidden=true;
    $("syncSelection").textContent="";
    entries=[];
    const counts={newFile:0,different:0,identical:0,skipped:0};
    const seen=new Set();
    try{
      for(let i=0;i<files.length;i+=128){
        progress(t.comparing,i,files.length);
        const batch=[];
        for(const file of files.slice(i,i+128)){
          let path=file.webkitRelativePath||file.name;
          if(file.webkitRelativePath&&!$("includeRoot").checked)path=path.slice(path.indexOf("/")+1);
          const item={file,path,key:destination+"/"+path,state:"skipped"};
          entries.push(item);
          if(!eligible(path)||seen.has(path)){counts.skipped++;continue}
          seen.add(path);batch.push(item);
        }
        if(!batch.length)continue;
        const remote=await post("plan",JSON.stringify(batch.map(it=>it.key)),signal);
        for(const [idx,item] of batch.entries()){
          signal.throwIfAborted();
          item.remote=remote[idx];
          if(item.remote.Allowed){
            item.sum=await fingerprint(item.file,signal);
            item.state=!item.remote.Current?"newFile":
              item.remote.Size===item.file.size&&item.remote.Compare===item.sum?"identical":"different";
          }
          counts[item.state]++;
        }
      }
      signal.throwIfAborted();
      $("syncStatus").textContent=Object.entries(counts).map(([name,n])=>t[name]+" "+n).join("  ·  ");
      $("review").hidden=false;
      busy(false);$("newOnly").onclick();
    }catch(e){
      if(signal.aborted)return;
      busy(false);$("upload").disabled=true;$("syncStatus").textContent="";error(e);
    }
  }
  for(const kind of ["Folder","Files"]){
    const input=$("local"+kind);
    $("pick"+kind).onclick=()=>{input.value="";input.click()};
    input.onchange=()=>{
      if(!input.files.length)return;
      files=Array.from(input.files);
      const root=files[0].webkitRelativePath?.split("/")[0];
      $("rootOption").hidden=!root;
      $("rootName").textContent=root||"";
      $("includeRoot").checked=!!root&&root!==nameOf(destination)&&root!==destination.split("/").pop();
      compare();
    };
  }
  $("includeRoot").onchange=compare;
  $("upload").onclick=async()=>{
    const chosen=entries.filter(it=>it.selected),changes=chosen.filter(it=>it.state==="different").length;
    if(!chosen.length||changes&&!confirm(t.overwrite.replace("{count}",changes)+"\n"+$("syncTarget").textContent))return;
    const {signal}=job;
    uploading=true;busy(true);$("syncError").hidden=true;
    let done=0;
    try{
      for(const item of chosen){
        const {file,key,sum,remote}=item;
        progress(t.uploading,done,chosen.length,item.path);
        needsRefresh=true;
        for(let offset=0;offset<file.size||offset===0;offset+=block){
          signal.throwIfAborted();
          if(file.size>block)progress(t.uploading,done,chosen.length,item.path+"  "+Math.floor(100*offset/file.size)+"%");
          const q=new URLSearchParams({p:key,sum,previous:remote.Current,size:file.size,offset});
          const ok=await post("upload?"+q,file.slice(offset,offset+block),signal);
          if(ok!==true)throw "problem";
        }
        item.selected=false;item.state="uploaded";item.remote=null;done++;
      }
      signal.throwIfAborted();
      $("syncStatus").textContent=t.uploaded+" "+done+" / "+chosen.length;
      busy(false);selection();render();
    }catch(e){
      if(signal.aborted)return;
      $("syncStatus").textContent=t.uploaded+" "+done+" / "+chosen.length+" · "+chosen[done].path;
      busy(false);error(e);render();selection();
      $("chooseSync").inert=$("comparison").inert=$("upload").disabled=true;
    }finally{
      if(!signal.aborted){uploading=false;$("syncCancel").textContent=t.close}
    }
  };
  $("synchronize").onclick=()=>{
    destination=current;needsRefresh=uploading=false;
    $("syncCancel").textContent=t.cancel;
    $("syncTarget").textContent=crumbs(current).map(nameOf).join("  ›  ");
    $("syncClose").setAttribute("aria-label",t.close);
    $("syncFilter").placeholder=t.filter;$("syncFilter").setAttribute("aria-label",t.filter);
    $("previousPage").setAttribute("aria-label",t.previousPage);
    $("nextPage").setAttribute("aria-label",t.nextPage);
    $("syncStatus").textContent=$("syncSelection").textContent="";
    $("rootOption").hidden=$("review").hidden=$("syncError").hidden=true;
    busy(false);$("upload").disabled=true;dialog.showModal();
  };
  function closeSync(){
    if(uploading&&!confirm(t.stopUpload))return;
    job?.abort();dialog.close();
  }
  $("syncClose").onclick=$("syncCancel").onclick=closeSync;
  dialog.oncancel=e=>{e.preventDefault();closeSync()};
  dialog.onclose=()=>{
    job?.abort();files=entries=filtered=[];
    $("localFolder").value=$("localFiles").value="";
    $("comparison").replaceChildren();
    if(needsRefresh&&me)openFolder(current,true);
  };
})();
