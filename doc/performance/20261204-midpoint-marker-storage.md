# Exact midpoint marker preparation

Status: rejected for production. The isolated experiment and native/GUI
regressions passed, but complete command measurements did not establish a
repeatable benefit. The original marker publication was restored. The private
experiment matrix remains under `build/`; only the independent GUI draft-test
correction is retained in the test sources.

## Cause and scope

`append_edge_midpoints()` grouped every edge using three owned strings, including
a newly encoded midpoint identity for edges which cannot yield a finite exact
line midpoint. It then removed markers already present in the input and published
the remaining exact markers in derived-identity order. Large imported packets
pay this allocation cost during scene presentation.

The candidate retains the same grouping and duplicate/ambiguity rules but borrows
the immutable source edge identities within the call. Only eligible segment
midpoints acquire owned derived identities. Existing markers are matched using
canonical, length-checked key slices, without string copies. Noncanonical lengths
and unrelated markers retain their previous behavior. The final marker list is
explicitly sorted by the original derived identity, whose order differs from the
source key order. All temporary views end before the owning edges can change.

The exact finite-line test, authored spline poles, arithmetic, tolerances,
duplicate contact test and first matching segment's metadata remain unchanged.
Display samples do not become mathematical inputs. This changes neither the
shared placement solver nor persisted identity, document format or any UI text.
The implementation is shared C++ for Windows and Linux.

## Isolated experiment

`build/midpoint-storage-map.log` records 850 exact-output matrix cases followed by
six alternating old/new runs using the private `ZE0064-0000-0000.asmz` Assembly.
Each pair processes 207,094 original edges and produces exactly the same ordered
238,820 points, including bit-exact coordinates, identities and all marker fields,
with zero Body calculations.

| Pair | Before, ms | Candidate, ms |
| --- | ---: | ---: |
| 1 | 375.940 | 224.994 |
| 2 | 337.611 | 215.647 |
| 3 | 334.213 | 216.613 |
| 4 | 326.257 | 217.154 |
| 5 | 328.321 | 213.136 |
| 6 | 357.716 | 247.884 |

Median 335.912 to 216.8835 ms, 119.0285 ms / 35.43% in this helper only.
The candidate's production spelling stores optional validity before moving the
point into its entry; its mathematical/output contract is identical to this
experiment and is checked against the same frozen reference.

Two alternatives, hashed source groups and sorted edge pointers, were tested
privately but not retained. Their respective logs are
`midpoint-storage-hash.log` and `midpoint-storage-sorted.log`; both were slower
than the borrowed-key ordered map in their isolated trials. No alternative
implementation or run-time switch was added to production.

## Regression matrix and remaining verification

`midpoint_storage_study.hpp` compares against the frozen preceding publication
implementation. It covers finite and invalid line representations, weights,
knots, degenerate/NaN poles, annotations, surface markers, invalid identities,
same/reversed/conflicting/invalid duplicates, occurrence isolation, both input
orders, existing exact/different/malformed/noncanonical markers, successive
publication, different key lengths, Unicode and embedded zero bytes. It compares
the entire ordered point result, not only the number of markers.

The existing integration matrix includes midpoint placement from native
Sketch and solid supports, source edits/loss/repair, Point/Extrusion/Mirror,
Body-local frames, native save/reopen and Undo/Redo. Sketch regression includes
successive dimensions and dragging in constrained/free, driving/reference,
locked/unlocked states, orientations and selection orders, plus independent
external supports and GUI selection/confirmation.

`midpoint-storage-native-checks.log` passes six Windows tests in 51.53 s:
appearance (25.71 s), five-language coverage and actual translated UI controls
(19.31 s), viewer (1.12 s), external Sketch midpoints (0.19 s), midpoint profile
dimension/manipulation (3.24 s), and exact midpoint placement/history (1.61 s).
The recorded matrix includes 36 external support/dimension states, 128 rectangle
orientation/selection/anchor cases, 180 projected/symmetric dimension cases,
32 diagonal dimension cases and 20 angular drag cases, in addition to the 850
exact-publication cases. These finite matrices do not claim exhaustive coverage
of every Sketch operation.

Actual Windows GUI verification passes:

- `MIDPOINT_PLACEMENT`, `tab-badf0629`: real View cycling/selection of native
  Sketch and solid-edge midpoints, exact position/identity, OK, save and Undo/Redo.
- `MIDPOINT`, `tab-f4e70d2c`: repeated width edits, constrained/free mouse drags,
  Undo/Redo and native reopening at 0, 14 and -14 degrees.
- `EXTERNAL_MIDPOINT_UI`, `tab-2730298e`: Part/Assembly external support creation,
  exact midpoint cross selection, native point/contact identity, independent
  removal, Undo/Redo, native reopening and unchanged read-only source Sketch.
- `ASSEMBLY_COMMAND_SCENE`, `tab-e59b70d4`.
- `ASSEMBLY_HISTORY_CURSOR`, `tab-c8258806`.

The first external-midpoint GUI run failed on both the candidate and frozen
baseline (`tab-5fad6ac2` and `tab-e9e19f83`). Its assertion queried committed
document metadata while Properties owned a private Sketch draft. The test now
checks the actual active draft and additionally verifies the exact coordinates
and contact identity. It still checks committed native content after OK and
reopening. Production Sketch behavior was not altered to make this test pass.
The corrected and remaining GUI results are in
`midpoint-storage-draft-gui-checks.log`; the first two are in
`midpoint-storage-gui-checks.log`.

The frozen application baseline is `zima-cad-cpp-midpoint-storage-baseline.exe`,
SHA-256 `671A6C90716DA9619FFBE965B380010EB61ED4E14CE915F629950D009BF71E5A`.
It includes the accepted shading storage change and nested repair-guide checks.
The tested candidate SHA-256 is
`6ECAF021AA4B23D3269735A536D723A81CF3D444888D5D4B1DC71AE7A82763E9`.

## Complete operation decision

Four fresh processes alternated A0/B0/A1/B1, each performing four actual Point
Feature Properties openings, two Cancels and two unchanged OKs on the large
Assembly. `build/midpoint-storage-comparison.json` records all samples and hashes.

| Operation | Baseline median (ms) | Candidate median (ms) |
| --- | ---: | ---: |
| Open | 8340.095 | 8900.635 |
| Cancel | 242.7055 | 258.571 |
| Unchanged OK | 244.209 | 259.212 |

Opening pair medians were 7609.725 → 8508.855 and 9038.180 → 8983.350 ms.
Both implementations slowed between the first and later runs; these samples do
not establish that the candidate itself caused the aggregate slowdown. They also
do not establish a useful complete-operation speedup. Following the user's
requirement to retain measured useful optimizations, the candidate is not kept.
No additional timing repetitions are justified for this small local change.

Every opening retained one required scene publication and one GPU upload; every
close restored one scene without an upload. Document content, material geometry,
reference identities, camera and the zero body-calculation count matched. The
fixture was not saved. A0/B0 peak working sets were 18.079/18.085 GB and sampled
private bytes 19.045/19.076 GB; no memory reduction is claimed.

Navigation also passed: 64 hover candidates retained identity digest
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Five of seven controlled frames were byte-exact; the other two differed in one
and nine channels by at most one level, within the established GPU tolerance.
Twelve orbit frames in each of three modes, three pans, three zooms and an actual
mouse orbit preserved documents and kernel counts without GPU reuploads or
reference rebuilding. These correctness results do not reverse the performance
decision. Packaged and Linux checks were not run for the rejected candidate.
The normal development executable and user documents were not replaced.
