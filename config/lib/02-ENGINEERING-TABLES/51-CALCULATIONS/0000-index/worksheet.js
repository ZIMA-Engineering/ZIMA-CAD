'use strict';
const t = translations[document.documentElement.lang];
const $ = id => document.getElementById(id);
const fmt = new Intl.NumberFormat(document.documentElement.lang, {maximumSignificantDigits: 9, useGrouping:false});
const number = v => fmt.format(v);
const article = document.querySelector('article[data-case]');
const type = article.dataset.case;
const keys = variables(type);
const outputs = Object.keys(cases[type]);
let unknown = outputs[0];
const v = {}, u = {};
for (const k of keys) {
    v[k] = quantities[k][1];
    u[k] = quantities[k][2];
}
const symbol = k => ({Rm:'Rₘ',Fm:'Fₘ',d0:'d₀',z1:'z₁',z2:'z₂'}[k] || k);
function label(k) {
    const item = (type==='keyway'||type==='key') && k==='d' ? 'shaftDiameter' :
        type==='key' && k==='τ' ? 'averageShear' : quantities[k][0];
    return symbol(k)+' · '+t[item];
}
article.innerHTML=`
<section><h2>${t.inputs}</h2>
<fieldset id="unknown"><legend>${t.unknown}</legend></fieldset>
<div class="fields" id="fields"></div><p id="hint"></p></section>
<section id="scheme"><h2>${t.scheme}</h2><svg id="diagram" viewBox="0 0 680 216" role="img"></svg></section>
<section><h2>${t.method}</h2><div class="formula" id="formula"></div><p id="units"></p><p id="actual"></p></section>
<div class="answer"><h2>${t.result}</h2><output id="answer" aria-live="polite"></output></div>
<section id="details" hidden></section>`;
$('diagram').setAttribute('aria-label',t.scheme);
$('hint').textContent=t[type+'Hint'];
function choices(group,name,items,selected,caption,change) {
    for(const key of items) {
        const option=document.createElement('label');
        const input=document.createElement('input');
        input.type='radio';input.name=name;input.value=key;input.checked=key===selected;
        input.onchange=()=>change(key);
        option.append(input,caption(key));group.append(option);
    }
}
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
    if(type==='keyway'||type==='key') {
        // Transverse section and the straight load-bearing length of a round-ended key.
        const side='<path class="fill" d="M118 70a69 69 0 1 0 64 0v34h-64Z"/>'+
            '<path d="M118 70V42h64v28M118 70a69 69 0 0 1 64 0" class="aux"/>'+
            '<rect x="118" y="46" width="64" height="58" class="dim"/>'+
            line(118,17,118,39)+line(182,17,182,39)+line(118,24,182,24)+text(150,17,'b')+
            line(94,46,94,104)+line(87,46,114,46)+line(87,104,114,104)+text(82,80,'h')+
            line(150,62,249,62,'aux')+line(220,42,220,104)+line(186,42,228,42)+line(186,104,228,104)+
            text(244,49,'t₂')+text(244,93,'t₁')+text(150,157,'Ø '+number(v.d));
        if(type==='keyway')return side+text(467,72,'b × h = '+number(v.b)+' × '+number(v.h)+' mm')+
            text(467,115,'d − t₁ = '+number(v.d-v.t1)+' mm')+text(467,158,'d + t₂ = '+number(v.d+v.t2)+' mm');
        return side+'<rect x="340" y="80" width="260" height="66" rx="33" class="fill"/>'+
            line(373,50,373,157,'aux')+line(567,50,567,157,'aux')+line(373,54,567,54)+
            text(470,42,'L = '+number(v.L)+' mm')+text(470,182,'b = '+number(v.b)+' mm');
    }
    const bar = '<path class="fill" d="M202 68H476a16 36 0 0 1 0 72H202a16 36 0 0 1 0-72Z"/>'+
        '<ellipse cx="476" cy="104" rx="16" ry="36"/>'+line(140,104,550,104,'aux');
    const diameter = line(424,68,424,140)+line(418,74,430,62)+line(418,146,430,134)+text(421,50,'Ø '+number(v.d??v.d0)+' mm');
    const twist = '<path class="dim" d="M230 91a26 63 0 1 1 25 75l9 -2m-9 2 7 8"/>'+text(205,32,'M');
    if(type==='rod'||type==='strength')return bar+diameter+
        '<path class="dim" d="M187 104H75l14 -7m-14 7 14 7M490 104H605l-14 -7m14 7-14 7"/>'+
        text(120,85,type==='rod'?'F':'Fₘ')+text(560,85,type==='rod'?'F':'Fₘ')+text(340,180,type==='rod'?'σ':'Rₘ');
    if(type==='shaft')return bar+diameter+twist+
        '<path class="dim" d="M516 67a40 44 0 0 1 0 74l7 -10m-7 10 12 1"/>'+text(561,108,'τ');
    return bar+twist+
        '<path class="dim" d="M424 89a24 61 0 1 1 25 75l9 -2m-9 2 7 8M300 104H395l-12 -6m12 6-12 6"/>'+
        text(415,32,'n')+text(346,91,'P');
}
function update() {
    const k=unknown;
    const {values,error,key}=solve(type,k,v);
    const fields = keys.filter(x=>x!==k);
    $('formula').textContent=type==='keyway' ? 'DIN 6885-1' : symbol(k)+' = '+cases[type][k][0];
    $('units').textContent=fields.map(x=>symbol(x)+' ['+(quantities[x][2]||'1')+']').join('   ·   ')+
        (type==='key'?'   ·   b [mm]':'')+'   →   '+(type==='keyway'?'b × h [mm]':symbol(k)+' ['+(quantities[k][2]||'1')+']');
    for(const x of fields)$('v'+x).setAttribute('aria-invalid',String(x===key));
    $('details').hidden=!!error||!['gears','keyway','key'].includes(type);
    $('diagram').innerHTML=error?'':diagram(type,values);
    $('scheme').hidden=!!error;
    $('answer').className=error?'warn':'';
    $('answer').toggleAttribute('data-result',!error);
    $('actual').textContent='';
    if(error) {
        $('answer').textContent=error==='keyRange' ? t.keyRange+' '+keySizes[0][0]+' < d ≤ '+keySizes.at(-1)[1]+' mm' :
            symbol(key)+' · '+t[error];
        return;
    }
    v[k]=values[k];
    $('actual').textContent=fields.map(x=>symbol(x)+' = '+number(v[x])+' '+quantities[x][2]).join('   ·   ');
    $('answer').textContent=symbol(k)+' = '+number(v[k]/units[quantities[k][2]][u[k]])+(u[k]?' '+u[k]:'');
    if(type==='keyway'||type==='key') {
        if(type==='keyway') {
            $('answer').textContent='b × h = '+number(values.b)+' × '+number(values.h)+' mm';
            $('actual').textContent=number(values.over)+' < d ≤ '+number(values.through)+' mm';
        } else $('actual').textContent+='   ·   b = '+number(values.b)+' mm';
        const dims=[['b',t.keyWidth,values.b],['h',t.keyHeight,values.h],
            ['t₁',t.shaftDepth,values.t1],['t₂',t.hubDepth,values.t2]];
        $('details').innerHTML='<table><thead><tr><th>DIN 6885-1</th><th>mm</th></tr></thead><tbody>'+
            dims.map(([sym,name,n])=>'<tr><th scope="row">'+sym+' · '+name+'</th><td>'+number(n)+'</td></tr>').join('')+
            '</tbody></table>';
    }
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
    $('fields').replaceChildren();
    for(const key of keys) {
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
            const group=document.createElement('div');
            group.className='units';group.setAttribute('role','radiogroup');
            group.setAttribute('aria-label',label(key)+' ['+unit+']');
            choices(group,'unit-'+key,Object.keys(scales),u[key],x=>x,value=>{
                u[key]=value;set();update();
            });
            input.after(group);
        }
    }
    update();
}
$('unknown').hidden=outputs.length===1;
if(outputs.length>1)choices($('unknown'),'unknown',outputs,unknown,label,key=>{
    unknown=key;render();
});
render();
