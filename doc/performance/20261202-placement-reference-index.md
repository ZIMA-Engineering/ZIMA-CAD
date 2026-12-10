# Compact placement-reference index

## Scope and approval

The user explicitly approved optimizing only the internal shared placement
reference index on 2026-12-02. Placement solving, orientation, offsets, side
identity, reference entry and persisted data retain their existing contracts.
The later approval to change native identity storage does not itself justify a
format change. No ID or native-format change is included here.

The disposable index now stores contiguous source runs as hash, kind and two
storage indices. It does not duplicate identity strings or allocate a map node
and index vector for each identity. Hashes only narrow the search: lookup always
compares all three complete identity strings. Selected entities retain original
source order. Missing analytic mesh storage retains the established fallback.

Runs retain indices rather than string views into source arrays. Some existing
consumers append to those arrays during an index lifetime; reallocation must not
invalidate the indexed snapshot. Replacing or reordering indexed identities
requires rebuilding, as before. Route-cache keys still own their strings.

## Representative paired measurements

Windows Release, RTX PRO 5000 Blackwell, driver 596.58, isolated copy of
`ZE-CAD-01/ZE0064-0000-0000.asmz`, 861 x 742 logical viewport, DPR 1.5.
The source contains 1,696,564 reference entries. The displayed mesh has
1,228,282 triangles. Baseline is the previous ordered-map implementation frozen
in `cpp/tests/placement_index_reference.hpp`, compared in the same process.
Three paired constructions alternate execution order; query checks and
serialization are outside the measured construction interval.

| Sample | Ordered map (ms) | Compact index (ms) |
|---|---:|---:|
| 1 | 471.371 | 184.431 |
| 2 | 435.684 | 180.341 |
| 3 | 462.651 | 199.702 |
| Median | 462.651 | 184.431 |

The measured median reduction is 278.220 ms, or 60.1% (2.51x). All 132 sampled
queries, including a missing reference, produced exactly matching availability
and serialized selected geometry in all three pairs. A separate construction
took 198.685 ms; empty selection 0.0054 ms; destruction 0.6438 ms.

A simple unordered-map replacement was rejected: its median construction was
936.084 ms versus 414.229 ms for the ordered map in that run. It is not retained.
Logs: `build/placement-index-assembly-benchmark.out.log` and `.err.log`.

The complete compact-index lifecycle also passed:

| Operation | Open (ms) | Cancel (ms) |
|---|---:|---:|
| Point | 1268.35 | 196.958 |
| Feature | 1511.23 | 205.828 |
| Point Feature | 1477.09 | 232.049 |
| Pattern | 1250.21 | 198.850 |

Source opening/reuse took 883.767/695.008 ms. Returning to the Assembly still
took 11427/11047.4 ms. These observations do not establish an isolated complete
operation speedup, and most command opens and Assembly returns still miss the
one-second target. Command opening/Cancel retained the model, camera and the
zero-body-calculation/publication checks. Actual source appearance changes,
Undo and source invalidation also passed. Logs:
`build/placement-index-compact-assembly.out.log` and `.err.log`.

## Identity-text attribution

Counts below measure string content bytes, not total heap usage:

| Field | Mean length | Max length | Repeated bytes | Unique strings | Unique bytes |
|---|---:|---:|---:|---:|---:|
| Occurrence path | 131.593 | 175 | 223,255,130 | 924 | 112,455 |
| Owner | 32.1121 | 39 | 54,480,308 | 872 | 32,524 |
| Semantic key | 18.8317 | 108 | 31,949,157 | 215,392 | 4,689,941 |

This identifies repeated occurrence text as an investigation target. It is not
evidence that a different string representation already improves end-to-end
latency. Current persisted identifiers remain unchanged and exact.

## Verification

The frozen reference implementation is supplemented by independent checks:
512 identities with ambiguous delimiter combinations and repeated occurrences,
nonconsecutive fragments, all four geometry kinds, reversed/duplicate/missing
queries, exact source order, signed zero, coordinates, analytic-only fallback,
source replacement/reordering and append-induced vector reallocation. Existing
curve/surface equations, side choices, tangents, offsets and midpoint equations
remain independently checked. The three native suites passed in 4.44 s:
`build/placement-index-compact-native-gates.log`.

Six adjacent GUI/native gates passed in
`build/placement-index-compact-gui-gates.log`: surface placement, preview Origin,
Origin dragging, Assembly curves, their native fixture and derived-copy save.
The separate exact-midpoint GUI check passed for solid and Sketch sources,
actual mouse cycling/clicking, Mirror placement, unchanged OK, Cancel,
Undo/Redo and native reopening: `build/placement-index-exact-midpoint-gui.log`.

The older midpoint-profile GUI check initially failed because it read saved
geometry while testing a private unconfirmed Sketch draft. Inspection now tests
the live draft and separately asserts that Save does not publish an unconfirmed
draft, and that Properties OK and native reopening preserve the exact edited
geometry. The unchanged 1e-7 equations, repeated width/height edits, locked/free
drags and Undo/Redo passed at 0, +14 and -14 degrees in 93.33 s:
`build/midpoint-live-draft-gui.log`. This was a test-lifecycle correction, with
no change to the product solver, tolerances or dimension editing.

No user-visible text changed. Linux and packaged-runtime verification remain
outstanding; these Windows results are not cross-platform performance promises.
