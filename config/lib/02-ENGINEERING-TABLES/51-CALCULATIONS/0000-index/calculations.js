// Each case owns a set of known magnitudes and one selected unknown.
// Internal units: mm, N, MPa, N·m, kW, rev/min. No intermediate rounding.
'use strict';
const pi = Math.PI;
const keySizes = typeof module === 'undefined' ? parallelKeys : require('./parallel-keys.js');
const quantities = {
    m: ['module', 2, 'mm'], z1: ['teeth1', 20, ''], z2: ['teeth2', 40, ''],
    a: ['spacing', 60, 'mm'], M: ['torque', 100, 'N·m'], P: ['power', 15, 'kW'],
    n: ['speed', 1500, 'min⁻¹'], d: ['diameter', 25, 'mm'], τ: ['shear', 50, 'MPa'],
    σ: ['stress', 100, 'MPa'], F: ['force', 10000, 'N'],
    Rm: ['strength', 400, 'MPa'], Fm: ['peak', 40000, 'N'], d0: ['initial', 10, 'mm'],
    b: ['keyWidth', 8, 'mm'], L: ['length', 40, 'mm']
};
const units = {
    mm: {mm: 1, cm: 10, m: 1000}, 'N·m': {'N·m': 1, 'N·mm': .001, 'kN·m': 1000},
    kW: {kW: 1, W: .001}, N: {N: 1, kN: 1000}, MPa: {MPa: 1, Pa: .000001},
    'min⁻¹': {'min⁻¹': 1, 's⁻¹': 60}, '': {'': 1}
};
const cases = {
    gears: {
        a: ['m (z₁ + z₂) / 2', v => v.m * (v.z1 + v.z2) / 2],
        m: ['2 a / (z₁ + z₂)', v => 2 * v.a / (v.z1 + v.z2)],
        z1: ['2 a / m − z₂', v => 2 * v.a / v.m - v.z2],
        z2: ['2 a / m − z₁', v => 2 * v.a / v.m - v.z1]
    },
    drive: {
        M: ['60 000 P / (2 π n)', v => 60000 * v.P / (2 * pi * v.n)],
        P: ['2 π n M / 60 000', v => 2 * pi * v.n * v.M / 60000],
        n: ['60 000 P / (2 π M)', v => 60000 * v.P / (2 * pi * v.M)]
    },
    shaft: {
        τ: ['16 · 1000 M / (π d³)', v => 16000 * v.M / (pi * v.d ** 3)],
        d: ['∛(16 · 1000 M / (π τ))', v => Math.cbrt(16000 * v.M / (pi * v.τ))],
        M: ['π d³ τ / 16 000', v => pi * v.d ** 3 * v.τ / 16000]
    },
    keyway: {b: ['DIN 6885-1', v => v.b]},
    key: {
        τ: ['2 · 1000 M / (d b L)', v => 2000 * v.M / (v.d * v.b * v.L)],
        M: ['τ d b L / 2000', v => v.τ * v.d * v.b * v.L / 2000],
        L: ['2 · 1000 M / (d b τ)', v => 2000 * v.M / (v.d * v.b * v.τ)]
    },
    strength: {
        Rm: ['4 Fₘ / (π d₀²)', v => 4 * v.Fm / (pi * v.d0 ** 2)],
        Fm: ['π d₀² Rₘ / 4', v => pi * v.d0 ** 2 * v.Rm / 4],
        d0: ['√(4 Fₘ / (π Rₘ))', v => Math.sqrt(4 * v.Fm / (pi * v.Rm))]
    },
    rod: {
        σ: ['4 F / (π d²)', v => 4 * v.F / (pi * v.d ** 2)],
        F: ['π d² σ / 4', v => pi * v.d ** 2 * v.σ / 4],
        d: ['√(4 F / (π σ))', v => Math.sqrt(4 * v.F / (pi * v.σ))]
    }
};
// Diameter picks a discrete key size. There is no unique inverse diameter.
function variables(type) {
    const keys = Object.keys(cases[type]);
    if (type === 'keyway' || type === 'key') keys.unshift('d');
    return keys;
}
function solve(type, unknown, inputs) {
    const equations = cases[type], v = {};
    for (const key of variables(type)) {
        if (key === unknown) continue;
        const x = inputs[key];
        if (!Number.isFinite(x) || x <= 0) return {error: 'positive', key};
        v[key] = x;
    }
    if (type === 'keyway' || type === 'key') {
        const row = keySizes.find(([lo, hi]) => v.d > lo && v.d <= hi);
        if (!row) return {error: 'keyRange', key: 'd'};
        [v.over, v.through, v.b, v.h, v.t1, v.t2] = row;
    }
    v[unknown] = equations[unknown][1](v);
    if (type === 'gears') {
        for (const key of ['z1', 'z2']) {
            const z = v[key], rounded = Math.round(z);
            if (rounded < 3 || !Number.isSafeInteger(rounded) ||
                Math.abs(z - rounded) > (key === unknown ? 1e-9 : 0)) return {error: 'integer', key};
            v[key] = rounded;
        }
        v.i = v.z2 / v.z1;
        v.p = pi * v.m;
        for (const k of [1, 2]) {
            const z = v['z' + k];
            v['d' + k] = v.m * z;
            v['da' + k] = v.m * (z + 2);
            v['df' + k] = v.m * (z - 2.5);
            v['db' + k] = v.m * z * Math.cos(pi / 9);
        }
    }
    if (!Object.values(v).every(x => Number.isFinite(x) && x > 0)) return {error: 'range', key: unknown};
    return {values: v};
}
if (typeof module !== 'undefined') module.exports = {quantities, cases, solve, units};
