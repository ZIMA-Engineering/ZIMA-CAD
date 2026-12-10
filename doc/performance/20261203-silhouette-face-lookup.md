# Silhouette face lookup experiment

## Scope and hypothesis

Status: accepted as a small, verified preparation optimization. It does not
resolve the remaining initial-loading latency.

The accepted-code large ZE0064 Assembly run spends 3833.131 ms preparing
silhouette adjacency during initial scene upload. This is CPU preparation of
display connectivity, not native modeling or geometric reference evaluation.
The complete first-frame latency is 52591.8 ms in that run; the isolated interval
must not be presented as the whole loading cost.

The existing preparation interns exact face-name strings in an operation-local
`std::set`. The candidate uses pointers to those immutable set nodes as lookup
keys for incident triangle sides. Equality of those addresses is equivalent to
equality of their interned strings within this one operation. This avoids repeated
hashing/comparison of long names. The set precedes and outlives the lookup map.
Output sorting still compares original text and rounded coordinates; retained
connectivity owns copied strings and numeric indices, never these pointers.

No coordinate rounding, normal arithmetic, nonmanifold exclusion, topological
edge exclusion, reference identity, source generation, native format or camera
behavior changes. The shared placement solver is untouched. Both platforms use
the same C++ code. No user-visible strings change; localization review therefore
requires no catalog additions. Windows verification below passed; Linux has
not been run.

## Verification plan and baseline

The preceding application is
`45BBD2CFF3C8AA5BBEDB1FA569C70C0A5258B7CE83BC14B92392F657199FFE1F`, saved
as `zima-cad-cpp-silhouette-hash-baseline.exe`. Repeated complete Assembly loading
will be measured serially against the candidate, including peak memory.

The existing connectivity verifier now additionally covers long Unicode face
names in interleaved A/B/A/B triangle runs, followed by changed face identities.
It prints complete GPU-packet digests for comparison across executables and
continues comparing cached versus forced-fresh GPU data, frames and camera state.
The full existing synthetic viewer matrix adds cylinders/spheres, nonmanifold
and invalid triangles, five display modes, selection, transparency, rotations,
pan, zoom, perspective, deformation, clearing and restoration.

Before changing the production lookup, the baseline verifier exposed an obsolete
expectation: returning to a previous rounded-coordinate class was required to
rebuild even though the established two-scene cache correctly restored that exact
prior connectivity. The merge and native-to-faceted return cases now explicitly
require a cached restoration, no rebuild, and the same independent forced-fresh
GPU/frame oracle. All other fresh-build expectations remain. The corrected full
baseline passes in `build/silhouette-key-baseline-synthetic2.log`; the initial
failure is retained in `build/silhouette-key-baseline-synthetic.log`.

## Lookup-only candidate

Candidate `35F860DF9A7ABED72BD9505A02C517BCBCADC90E37E3F3477405A13F6E19F12D`
passes all 242 ordered GPU/shading/frame digest records against the corrected
baseline (22 connectivity, 20 shading and 200 frame records). The large Assembly
navigation run also passes all 64 ordered candidate identities and seven golden
images within the existing GPU rounding bound, with zero navigation uploads,
reference rebuilds or kernel calls (`build/silhouette-key-exact-navigation.*`).

Six fresh processes run serially in A0/B0/A1/B1/A2/B2 order, using warm file cache,
identical diagnostics and no concurrent builds or tests. Full scene counts match.

| Run | Complete first frame (ms) | Adjacency preparation (ms) |
| --- | ---: | ---: |
| A0 | 55,958.1 | 3,816.736 |
| B0 | 53,813.2 | 3,583.793 |
| A1 | 52,981.7 | 3,791.497 |
| B1 | 53,709.4 | 3,801.316 |
| A2 | 54,197.5 | 3,807.006 |
| B2 | 54,803.2 | 3,491.412 |

Median adjacency preparation changes from 3807.006 to 3583.793 ms (5.86% lower).
Median complete loading changes from 54197.5 to 53813.2 ms (0.71% lower), but two
paired complete loads are slower; no repeatable total-loading speedup is claimed.
Median peak working set changes from 14,280,630,272 to 14,250,233,856 bytes.
Evidence: `build/silhouette-key-comparison.json` and the six corresponding logs.

The final candidate also bypasses text comparison while sorting two entries that
already have the same interned face address. Different addresses still compare
their original text, and same-face entries retain coordinate ordering. That final
variant was checked and measured separately below.

Final executable
`698957591548D66C1E93446D241883478106040C442AE8902C739ACE193E16E3`
passes the same 242 baseline digest records exactly. The complete appearance
contract passes in 25.57 s and the separate 144-case Sketch presentation/roundtrip/
framebuffer/picking matrix passes in 15.24 s. Evidence is
`build/silhouette-key-final-{synthetic,appearance,sketch-layer}.log` and
`build/silhouette-key-final-comparison.txt`.

## Accepted lookup and ordering candidate

The final serial A/B measurements use the same procedure and baseline as above.
All six processes exit successfully with identical complete scene counts.

| Run | Complete first frame (ms) | Adjacency preparation (ms) |
| --- | ---: | ---: |
| A0 | 54,501.5 | 3,835.485 |
| B0 | 53,644.3 | 3,700.758 |
| A1 | 54,151.7 | 3,779.724 |
| B1 | 54,114.6 | 3,514.175 |
| A2 | 55,728.4 | 3,814.660 |
| B2 | 54,413.7 | 3,500.255 |

Median adjacency preparation changes from 3814.660 to 3514.175 ms (7.88% lower),
with a reduction in all three pairs. Median complete first frame changes from
54501.5 to 54114.6 ms (0.71% lower). Native Part reading itself varies between
runs; the overall difference is too small to treat as a substantial loading
improvement. Median peak working set decreases by 25,886,720 bytes. The local
lookup change is retained for its repeatable preparation reduction, exact output
and bounded local lifetime, without adding a persistent cache or background job.

Final large-Assembly navigation passes 64 ordered hit identities/distances with
SHA-256 `723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Six of seven golden frames are byte-identical; seven color channels in the
remaining shaded frame differ by one level, within the pre-existing GPU bound.
Orbit, pan and zoom perform no uploads, reference rebuilds or kernel calls and
preserve the documents. The documented camera anchor remains 32.5 pixels.

Evidence: `build/silhouette-final-comparison.json`, all six
`build/silhouette-final-{a0,b0,a1,b1,a2,b2}-loading.*` records and
`build/silhouette-final-exact-navigation.*`. The normal development executable
has not been replaced by this measurement candidate.
