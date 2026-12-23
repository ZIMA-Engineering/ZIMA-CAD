'use strict';
const t = translations[document.documentElement.lang];
const $ = id => document.getElementById(id);
const fmt = new Intl.NumberFormat(document.documentElement.lang, {maximumSignificantDigits: 9, useGrouping:false});
const number = v => fmt.format(v);
const symbol = k => k.replace('1','₁').replace('2','₂');
const label = k => symbol(k) + ' · ' + t[quantities[k][0]];
function options(values, selected) {
    return Object.entries(values).map(([k,v]) =>
        '<option value="'+k+'"'+(k===selected?' selected':'')+'>'+v+'</option>').join('');
}
function choices(keys, name, selected) {
    return options(Object.fromEntries(keys.map(k => [k,name(k)])),selected);
}
function makeCase(type) {
    const keys = Object.keys(cases[type]);
    const v = {}, u = {};
    for (const k of keys) {
        v[k] = quantities[k][1];
        u[k] = quantities[k][2];
    }
    return {type, unknown:keys[0], v, u};
}
let selected = 0;
const sheet = [makeCase('gears')];
const line = (x,y,X,Y,cls='dim') => `<path class="${cls}" d="M${x} ${y}L${X} ${Y}"/>`;
const text = (x,y,label) => `<text x="${x}" y="${y}">${label}</text>`;
const circle = (x,y,r,cls) => `<circle class="${cls}" cx="${x}" cy="${y}" r="${r}"/>`;
function diagram(type,v) {
    if(type==='gears') {
        // Pitch circles are to scale. This is a layout, not a tooth drawing.
        const scale = 69 / Math.max(v.z1,v.z2);
        const r = v.z1*scale, R = v.z2*scale;
        const x = 340-R, X = 340+r;
        const wheel = (c,s,k) => circle(c,80,s,'fill')+circle(c,80,s*.17,'dim')+
            line(c-s-10,80,c+s+10,80,'aux')+line(c,3,c,187,'aux')+
            line(c-6,184,c+6,172)+text(c,204,'z'+k+' = '+number(v['z'+(k==='₁'?1:2)]));
        return wheel(x,r,'₁')+wheel(X,R,'₂')+line(x,178,X,178)+
            text((x+X)/2,168,'a')+text(100,77,'d₁ = '+number(v.d1)+' mm')+
            text(580,77,'d₂ = '+number(v.d2)+' mm');
    }
    const bar = '<path class="fill" d="M202 68H476a16 36 0 0 1 0 72H202a16 36 0 0 1 0-72Z"/>'+
        '<ellipse cx="476" cy="104" rx="16" ry="36"/>'+line(140,104,550,104,'aux');
    const diameter = line(424,68,424,140)+line(418,74,430,62)+line(418,146,430,134)+text(421,50,'Ø '+number(v.d)+' mm');
    const twist = '<path class="dim" d="M230 91a26 63 0 1 1 25 75l9 -2m-9 2 7 8"/>'+text(205,32,'M');
    if(type==='rod')return bar+diameter+
        '<path class="dim" d="M187 104H75l14 -7m-14 7 14 7M490 104H605l-14 -7m14 7-14 7"/>'+
        text(120,85,'F')+text(560,85,'F')+text(340,180,'σ');
    if(type==='shaft')return bar+diameter+twist+
        '<path class="dim" d="M516 67a40 44 0 0 1 0 74l7 -10m-7 10 12 1"/>'+text(561,108,'τ');
    return bar+twist+
        '<path class="dim" d="M424 89a24 61 0 1 1 25 75l9 -2m-9 2 7 8M300 104H395l-12 -6m12 6-12 6"/>'+
        text(415,32,'n')+text(346,91,'P');
}
function update() {
    const {type,unknown:k,v,u}=sheet[selected];
    const {values,error,key}=solve(type,k,v);
    const fields = Object.keys(cases[type]).filter(x=>x!==k);
    $('formula').textContent=symbol(k)+' = '+cases[type][k][0];
    $('units').textContent=fields.map(x=>symbol(x)+' ['+(quantities[x][2]||'1')+']').join('   ·   ')+'   →   '+symbol(k)+' ['+(quantities[k][2]||'1')+']';
    for(const x of fields)$('v'+x).setAttribute('aria-invalid',String(x===key));
    $('details').hidden=!!error||type!=='gears';
    $('diagram').innerHTML=error?'':diagram(type,values);
    $('scheme').hidden=!!error;
    $('answer').className=error?'warn':'';
    $('answer').toggleAttribute('data-result',!error);
    $('actual').textContent='';
    if(error) {
        $('answer').textContent=symbol(key)+' · '+t[error];
        return;
    }
    v[k]=values[k];
    $('actual').textContent=fields.map(x=>symbol(x)+' = '+number(v[x])+' '+quantities[x][2]).join('   ·   ');
    $('answer').textContent=symbol(k)+' = '+number(v[k]/units[quantities[k][2]][u[k]])+' '+u[k];
    if(type==='gears') {
        let html='<table><thead><tr><th>mm</th><th>z₁ = '+number(values.z1)+'</th><th>z₂ = '+number(values.z2)+'</th></tr></thead><tbody>';
        for(const [x,name] of [['d','pitch'],['da','tip'],['df','root'],['db','base']]) {
            html+='<tr><td>'+t[name]+' · '+x+'</td><td>'+number(values[x+'1'])+'</td><td>'+number(values[x+'2'])+'</td></tr>';
        }
        html+='</tbody></table><p>'+t.ratio+'   i = z₂ / z₁ = '+number(values.i)+'   ·   '+t.step+'   p = π m = '+number(values.p)+' mm</p>';
        if(Math.min(values.z1,values.z2)<18)html+='<p class="warn">'+t.undercut+'</p>';
        $('details').innerHTML=html;
    }
}
function render() {
    const {type,unknown,v,u}=sheet[selected];
    $('tabs').replaceChildren(...sheet.map((item,i)=>{
        const b=document.createElement('button');
        b.textContent=(i+1)+' · '+t[item.type];
        if(i===selected)b.setAttribute('aria-current','true');
        b.onclick=()=>{selected=i;render();};
        return b;
    }));
    $('remove').disabled=sheet.length===1;
    $('type').innerHTML=choices(Object.keys(cases),k=>t[k],type);
    $('unknown').innerHTML=choices(Object.keys(cases[type]),label,unknown);
    $('hint').textContent=t[type+'Hint'];
    $('fields').replaceChildren();
    for(const key of Object.keys(cases[type])) {
        if(key===unknown)continue;
        const unit=quantities[key][2], scales=units[unit];
        const box=document.createElement('div');
        box.innerHTML=`<label for="v${key}">${label(key)}</label><div class="variable"><input id="v${key}" inputmode="decimal" autocomplete="off"></div>`;
        $('fields').append(box);
        const input=$('v'+key);
        const set=()=>{input.value=Number.isFinite(v[key])?number(v[key]/scales[u[key]]):'';};
        set();
        input.oninput=()=>{
            const s=input.value.trim().replace(',','.');
            v[key]=/^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?$/.test(s)?Number(s)*scales[u[key]]:NaN;
            update();
        };
        if(unit) {
            const select=document.createElement('select');
            select.setAttribute('aria-label',label(key)+' ['+unit+']');
            select.innerHTML=choices(Object.keys(scales),x=>x,u[key]);
            select.onchange=()=>{u[key]=select.value;set();update();};
            input.after(select);
        }
    }
    update();
}
for(const el of document.querySelectorAll('[data-text]'))el.textContent=t[el.dataset.text];
$('type').setAttribute('aria-label',t.object);
$('diagram').setAttribute('aria-label',t.scheme);
$('type').onchange=e=>{sheet[selected]=makeCase(e.target.value);render();};
$('unknown').onchange=e=>{sheet[selected].unknown=e.target.value;render();};
$('add').onclick=()=>{sheet.push(makeCase('gears'));selected=sheet.length-1;render();$('type').focus();};
$('remove').onclick=()=>{if(sheet.length>1){sheet.splice(selected,1);selected=Math.min(selected,sheet.length-1);render();}};
render();
