// Publish small localized entry pages for the File Manager. Run with --check in tests.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const root = path.join(__dirname, '../config/lib/02-ENGINEERING-TABLES/51-CALCULATIONS');
const shared = path.join(root, '0000-index');
const read = file => fs.readFileSync(file, 'utf8').replace(/\r\n/g, '\n');
const dict = vm.runInNewContext(read(path.join(shared,'languages.js')) + '; translations');
const languages = ['cs','en','de','fr','ru','pl','it'];
const catalogue = require('../resources/data/mech/keyways.json').catalogues.find(c=>c.id==='din6885-1-maedler');
const groups = [
    ['groupsDrive','02-DRIVES','bd623644-66cd-4a2d-b41d-e35fc15845b1',[
        ['drive','01-ROTARY-DRIVE','cc2a63bd-2fe2-498d-aea7-295d9436b055','P · M · n'],
        ['gears','02-SPUR-GEARS','ba6d4b28-a57a-44bd-9b26-2f8aeea1536f','m · z₁ · z₂ · a']
    ]],
    ['groupsKeys','03-KEYS-KEYWAYS','abeb9b89-9d6c-44c9-92cf-ea2741ea21f0',[
        ['keyway','01-PARALLEL-KEY','658707e5-d0b4-411b-9bdf-4526f782c0f1','b · h · t₁ · t₂'],
        ['key','02-KEY-SHEAR','04016010-d0de-4665-89d7-3026b99130d8','M · L · τ']
    ]],
    ['groupsStress','04-STRENGTH','ff2f0266-c963-417f-b4f3-e82805f932f3',[
        ['rod','01-AXIAL-TENSION','ea556f4e-9cc2-4c80-a9e1-10c5b2b48602','F · d · σ'],
        ['shaft','02-SHAFT-TORSION','387bc1c9-e423-4991-b80c-81d0a932d5e0','M · d · τ'],
        ['strength','03-TENSILE-STRENGTH','b8235f00-42ef-45dc-87bb-3518c9fc2f10','Fₘ · d₀ · Rₘ']
    ]]
];
function emit(folder,name,content) {
    const file=path.join(root,folder,'0000-index',name);
    if(process.argv.includes('--check')) {
        if(read(file)!==content)throw new Error('Outdated calculation file: '+file);
    } else {
        fs.mkdirSync(path.dirname(file),{recursive:true});
        fs.writeFileSync(file,content);
    }
}
function metadata(folder,id,key) {
    const labels=languages.map(lang=>'Label\\'+lang+'='+JSON.stringify(dict[lang][key]));
    emit(folder,'metadata.ini',['[Directory]','Version=3','Kind=directory','Id='+id,
        'PreventRemoval=true',...labels,'Parameters=@Invalid()',''].join('\n'));
}
const rows=catalogue.rows.map(r=>[r.diameter_over,r.diameter_through,r.width,r.height,r.shaft_depth,r.hub_depth]);
emit('','parallel-keys.js','// Generated from resources/data/mech/keyways.json, '+catalogue.id+
    '. Columns: over, through, b, h, t1, t2 (mm).\nconst parallelKeys = [\n'+
    rows.map(r=>'    '+JSON.stringify(r)).join(',\n')+'\n];\n'+
    "if (typeof module !== 'undefined') module.exports = parallelKeys;\n");
const esc = s => s.replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;');
function page(lang,title,body,scripts=[]) {
    const prefix=scripts.length?'../../../0000-index/':'';
    return `<!doctype html>
<html lang="${lang}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'self'; connect-src 'none'; object-src 'none'; base-uri 'none'">
<title>${esc(title)} · ZIMA-CAD</title>
<link rel="stylesheet" href="${prefix}worksheet.css">
${scripts.map(name=>'<script defer src="'+prefix+name+'.js"></script>\n').join('')}</head>
<body>
<main>
${body}
</main>
</body>
</html>
`;
}
for(const [group,dir,id,pages] of groups) {
    metadata(dir,id,group);
    for(const [key,leaf,guid] of pages)metadata(dir+'/'+leaf,guid,key);
}
const sprockets=read(path.join(root,'01-SPROCKETS/0000-index/metadata.ini'));
for(const lang of languages) {
    const t=dict[lang], name='index_'+lang+'.html';
    const sections=[];
    for(const [group,dir,,pages] of groups) {
        const links=[];
        for(const [key,leaf,,tags] of pages) {
            const folder=dir+'/'+leaf;
            links.push(`<a data-case="${key}" href="../${folder}/0000-index/${name}">${esc(t[key])}<small>${tags}</small></a>`);
            const header=`<a class="back" href="../../../0000-index/${name}">← ${esc(t.title)}</a>
<h1>${esc(t[key])}</h1>
<article data-case="${key}"></article>`;
            emit(folder,name,page(lang,t[key],header,['languages','parallel-keys','calculations','worksheet']));
        }
        if(group==='groupsDrive') {
            const label=sprockets.split('\n').find(s=>s.startsWith('Label\\'+lang+'=')).split('=')[1];
            links.push(`<a href="../01-SPROCKETS/0000-index/${name}">${esc(label)}<small>p · z · n</small></a>`);
        }
        sections.push('<section><h2>'+esc(t[group])+'</h2>\n'+links.join('\n')+'\n</section>');
    }
    emit('',name,page(lang,t.title,'<h1>'+esc(t.title)+'</h1>\n<nav>'+sections.join('\n')+'</nav>'));
}
