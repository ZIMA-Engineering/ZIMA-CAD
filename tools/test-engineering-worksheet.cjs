// Run with node tools/test-engineering-worksheet.cjs. No browser or network required.
'use strict';
const assert = require('node:assert/strict');
const path = require('node:path');
const fs = require('node:fs');
const vm = require('node:vm');
const dir = path.join(__dirname, '../config/lib/02-ENGINEERING-TABLES/51-CALCULATIONS/0000-index');
const {cases, solve, units} = require(path.join(dir, 'calculations.js'));
const samples = {
    gears: {z1: 20, z2: 40, m: 2, a: 60},
    drive: {n: 1500, M: 100, P: 5 * Math.PI},
    shaft: {d: 20, M: 100, τ: 200 / Math.PI},
    keyway: {d:25, b:8},
    key: {d:25, L:40, M:100, τ:25},
    strength: {Fm:10000, d0:10, Rm:400/Math.PI},
    rod: {F: 10000, d: 20, σ: 100 / Math.PI}
};
const near = (x,y) => assert.ok(Math.abs(x-y) < 1e-10, x+' vs '+y);
let inverses = 0;
for (const [type,inputs] of Object.entries(samples)) {
    for (const key of Object.keys(cases[type])) {
        const known = {...inputs};
        delete known[key];
        const answer = solve(type,key,known);
        near(answer.values[key],inputs[key]);
        ++inverses;
        for (const bad of [NaN, Infinity, -1, 0, undefined]) {
            assert.equal(solve(type,key,{...known,[Object.keys(known)[0]]:bad}).error,'positive');
        }
    }
}
const pair = solve('gears','a',samples.gears).values;
near(pair.d1,40);near(pair.d2,80);near(pair.da1,44);near(pair.df2,75);
near(pair.db1,37.58770483143634);near(pair.i,2);near(pair.p,2*Math.PI);
assert.equal(solve('gears','z2',{m:2,a:60.5,z1:20}).error,'integer');
assert.equal(solve('gears','a',{m:2,z1:19.1,z2:20}).error,'integer');
assert.equal(solve('shaft','M',{d:1e240,τ:4}).error,'range');
near(units['N·m']['N·mm']*1000,1);near(units['min⁻¹']['s⁻¹'],60);
near(units.mm.m,1000);near(units.MPa.Pa*1e6,1);
for(const [lo,hi,b,h,t1,t2] of require(path.join(dir,'parallel-keys.js'))) {
    for(const d of [lo+.001, (lo+hi)/2, hi]) {
        const {values} = solve('keyway','b',{d});
        assert.deepEqual([values.b,values.h,values.t1,values.t2],[b,h,t1,t2]);
        near(solve('key','τ',{d,L:50,M:80}).values.τ,160000/(d*b*50));
    }
}
for(const d of [5,6,65.001,100]) {
    assert.equal(solve('keyway','b',{d}).error,'keyRange');
    assert.equal(solve('key','τ',{d,L:40,M:20}).error,'keyRange');
}
assert.equal(solve('key','L',{d:25,τ:20,M:100}).values.L,50);
assert.equal(solve('keyway','b',{d:30}).values.b,8);
assert.equal(solve('keyway','b',{d:30.001}).values.b,10);
assert.equal(solve('keyway','b',{d:25}).values.t2,3.3);
const dictionary = vm.runInNewContext(fs.readFileSync(path.join(dir,'languages.js'),'utf8')+'; translations');
for (const lang of ['cs','en','de','fr','ru','pl','it']) {
    assert.deepEqual(Object.keys(dictionary[lang]),Object.keys(dictionary.en));
    const page=fs.readFileSync(path.join(dir,'index_'+lang+'.html'),'utf8');
    const attr = 'lang="'+lang+'"';
    assert.ok(page.includes(attr)&&page.includes(dictionary[lang].title));
    const links=[...page.matchAll(/<a data-case="(\w+)" href="([^"]+)"/g)];
    assert.deepEqual(links.map(m=>m[1]).sort(),Object.keys(cases).sort());
    for(const [,key,href] of links) {
        const file=path.resolve(dir,href), html=fs.readFileSync(file,'utf8');
        assert.ok(html.includes(attr)&&html.includes(dictionary[lang][key])&&html.includes('data-case="'+key+'"'));
        for(const [,resource] of html.matchAll(/(?:src|href)="([^"]+)"/g))
            assert.ok(fs.statSync(path.resolve(path.dirname(file),resource)).isFile());
        assert.ok(dictionary[lang][key+'Hint']);
    }
}
require('node:child_process').execFileSync(process.execPath,[path.join(__dirname,'generate-engineering-worksheets.cjs'),'--check']);
console.log(inverses+' forward/inverse cases, keyway boundaries, units, invalid inputs and seven languages passed');
