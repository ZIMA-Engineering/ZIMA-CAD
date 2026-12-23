// Run with node tools/test-engineering-worksheet.cjs. No browser or network required.
'use strict';
const assert = require('node:assert/strict');
const path = require('node:path');
const fs = require('node:fs');
const vm = require('node:vm');
const dir = path.join(__dirname, '../config/lib/02-ENGINEERING-TABLES/51-CALCULATIONS/02-WORKSHEET/0000-index');
const {cases, solve, units} = require(path.join(dir, 'calculations.js'));
const samples = {
    gears: {z1: 20, z2: 40, m: 2, a: 60},
    drive: {n: 1500, M: 100, P: 5 * Math.PI},
    shaft: {d: 20, M: 100, τ: 200 / Math.PI},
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
const dictionary = vm.runInNewContext(fs.readFileSync(path.join(dir,'languages.js'),'utf8')+'; translations');
for (const lang of ['cs','en','de','fr','ru','pl','it']) {
    assert.deepEqual(Object.keys(dictionary[lang]),Object.keys(dictionary.en));
    const page=fs.readFileSync(path.join(dir,'index_'+lang+'.html'),'utf8');
    assert.ok(page.includes('lang="'+lang+'"')&&page.includes(dictionary[lang].title));
    for (const [,key] of page.matchAll(/data-text="(.*?)"/g)) assert.ok(dictionary[lang][key]);
}
console.log(inverses+' forward/inverse cases, unit conversions, invalid inputs and seven languages passed');
