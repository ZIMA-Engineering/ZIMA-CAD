# Native cache expansion by validated reference slots

Status: accepted after six complete-loading measurements, exact operation-count
comparison, native contracts and large-scene selection/presentation checks.

## Trace and change

The existing native cache reader first validates the complete reachable DAG,
counts canonical block uses and checks expanded subtree depth. It then walks
the whole literal tree again to find reference objects. Large imported packets
contain many literal geometry arrays; those second visits do not change them.

The candidate records each reference destination and its validated pool index
during the first traversal, after visiting its referenced descendants. Expansion
then visits only those destinations in that same descendant-first order. It
keeps the existing last-use move, earlier-use copy and shared-string behavior.
Validation completes before any recorded replacement starts. Reserved-key,
index-type/order, cycle and expanded-depth rejection rules remain unchanged.

The destination pointers are operation-local. JSON nodes are neither inserted
nor erased in their parent containers during expansion. Every slot inside a
pooled block precedes that block's first consumer; its remaining uses copy the
already expanded value and its final use moves it. Thus no unprocessed pointer
into a block remains when ownership of that block can move. A pooled value that
is itself a reference follows the same ordering. No pointers leave the reader.

No native schema, writer, persisted bytes, required assets, geometric equations,
reference identity or UI strings change. Existing files are read only in isolated
tests. Both platforms share this C++ path; Linux remains unverified. Localization
review requires no catalog changes. This is separate from the rejected worker
thread for JSON destruction; no background retirement is reintroduced.

## Verification

Before changing the reader, the expanded independent decoder tests passed on
the existing implementation (`build/cache-reference-baseline-tests.log`).
Checks now compare exact expanded JSON through read-only, owned and shared-string
loading. They include signed zero, Unicode, large strings, repeated root/nested
consumers, pooled values that are themselves references, literal geometry arrays,
compressed round trips, malformed references, cycles and depth boundaries.
Read-only input must remain byte-identical; changing one expanded consumer must
not mutate another. Actual native Body packets separately retain BRep bytes,
exact surfaces, long topology identities, source boundaries and immutable strings.

The candidate passes cache, Assembly and native document suites 3/3 in 13.69 s
(`build/cache-reference-candidate-tests.log`). An additional 64 deterministic
DAG cases exercise interleaved ownership transfers against the independent
recursive oracle in all three modes. Those cases and Family/dependency checks
pass 3/3 in 6.96 s (`build/cache-reference-expanded-tests.log`). The first expanded
test build found a duplicate local test-variable name; it was renamed before
these successful runs. The production reader had no corresponding failure.

## Complete-loading measurement

Baseline executable
`6246038E3C433600ED18648B380F720398861D7FFC73D5DDB7CB195CF0844B88` is saved as
`zima-cad-cpp-cache-reference-baseline.exe`. Candidate executable SHA-256 is
`D04D3696AC4AECD351BB581D8293859DA9C7D949EB588C81087AD79C218D1C9E`.
Six serial fresh-process loads used the representative ZE0064 fixture and
identical native-I/O diagnostics, without concurrent builds or test runs.

| Run | Complete first frame (ms) | Reader inspect (ms) | Reader expansion (ms) | All native Part loads (ms) |
| --- | ---: | ---: | ---: | ---: |
| Baseline 0 | 52,202.1 | 639.454 | 6,732.991 | 30,650.189 |
| Candidate 0 | 50,874.4 | 642.583 | 6,364.878 | 29,596.146 |
| Baseline 1 | 53,023.8 | 703.363 | 6,996.817 | 31,659.762 |
| Candidate 1 | 51,343.3 | 623.293 | 6,307.641 | 29,882.714 |
| Baseline 2 | 53,107.4 | 671.851 | 7,216.734 | 31,582.140 |
| Candidate 2 | 51,507.7 | 676.553 | 6,451.697 | 30,028.100 |

All three pairs improve. Median first frame changes from 53,023.8 to 51,343.3 ms
(3.17%, 1,680.5 ms). Median reader expansion changes from 6,996.817 to
6,364.878 ms (9.03%); combined inspection/expansion changes from 7,700.180 to
7,007.461 ms (9.00%). Other load phases vary, so the complete-load difference
must not be attributed entirely to the measured reader phase. This result is
local Windows evidence, not a universal loading-time promise.

Median sampled peak working set decreases by 13,123,584 bytes; median private
bytes increases by 10,194,944 bytes. One-second sampling does not establish exact
allocation peaks. All 234 ordered reader operation-count records agree exactly
in every run, including copied/moved blocks, compound/string copies and shared
string references. All geometry counts agree. Raw logs and memory samples are
`build/cache-reference-<a0,b0,a1,b1,a2,b2>-loading.*`; machine-readable results are
`build/cache-reference-comparison.json`.

The subsequent large-scene navigation check passes with the same 64 ordered
hover candidates and identity digest
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Five of seven golden frames are byte-identical; each of the two remaining
shaded frames differs in four channels by one level, within the pre-existing
tolerance. Orbit, pan and zoom perform no uploads, reference rebuilds or kernel
calculations and preserve the documents and base scene. See
`build/cache-reference-exact-navigation.{out,err}.log` and
`build/cache-reference-navigation-run.log`.

The user's development executable remains unchanged during verification.
