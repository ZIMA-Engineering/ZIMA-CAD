# Reference occurrence-path storage study

Status: integration and verification in progress; not release-complete.

## Reason for the change

The compact placement-index investigation found 223,255,130 repeated occurrence
path bytes in 1,696,564 reference entries of the isolated large Assembly fixture.
Only 924 distinct paths account for 112,455 content bytes. See
[the index measurements](20261202-placement-reference-index.md).

The user approved changing native identity storage if necessary. This candidate
instead retains the exact current text and JSON strings and shares immutable
runtime path values. UUID generation, IDs, path encoding, native format versions
and extensions do not change. It must not merge repeated occurrences by source
document, normalize path text or use a hash as persistent identity.

## Isolated paired experiment

The existing Windows large-Assembly navigation harness gathered every original
reference path in traversal order. Three runs alternated construction/copy order
between ordinary strings and shared immutable strings with an operation-local
pool. Every entry was compared byte for byte both before and after the original
containers and temporary pool were destroyed. This is path-storage cost only,
not an end-to-end product result.

| Sample | String construction | Shared construction | String copy | Shared copy | String retirement | Shared retirement |
|---|---:|---:|---:|---:|---:|---:|
| 1 | 178.475 | 86.4489 | 282.616 | 19.1407 | 89.1738 | 10.7776 |
| 2 | 178.605 | 79.1511 | 173.388 | 17.3242 | 85.4162 | 11.5409 |
| 3 | 164.591 | 76.1954 | 174.991 | 20.6489 | 75.8326 | 11.2286 |

All times are milliseconds. Median copy cost fell from 174.991 to 19.1407 ms
(9.14x). Construction fell from 178.475 to 79.1511 ms (2.25x). The same
861 x 742, DPR 1.5 viewport displayed 1,228,282 triangles; initial opening took
137743 ms in this run. No cold-opening speedup is claimed. Evidence:
`build/identifier-storage-study.out.log` and `.err.log`.

## Candidate implementation and required verification

`ReferencePath` holds immutable shared text and preserves content-based
equality, lexical ordering and hashing. Empty paths require no allocation.
Replacing or clearing one handle does not mutate other references, snapshots
or asynchronous readers. `ReferencePathPrefix` pools full prefixed values only
during one occurrence publication, with consecutive-source reuse. Values own
their lifetime after the pool and source document are destroyed. There is no
global pool or required external cache.

Only the path members of Face, Edge, Vertex and Axis reference records use this
representation. Assembly publication consumes the existing prefix operation
with the same complete text and ordering. Fingerprint code must still consume
the same byte sequence. Serialization must remain an ordinary JSON string.

The initial focused test passed in 0.06 s: empty/long/nested/trailing-separator,
embedded-NUL and UTF-8 paths, exact JSON strings, lexical ordering, distinct
identities, prefix reuse, independent assignment, pool lifetime and four
concurrent immutable readers. These checks do not replace integration gates.

Before acceptance, rebuild all affected consumers, verify native packet and
fingerprint contracts, placement references and source invalidation, nested and
repeated Assembly occurrences, View/Tree picking, persistence and Undo/Redo.
Measure complete large-Assembly commands and source-tab returns again. Retain
the candidate only if those measurements and equivalence checks support it.
No new user-visible text is introduced. Linux remains unverified.

## Integration gates

The rebuilt Windows application, drawing harness and affected native consumers
compiled successfully (`build/reference-path-integration-build-5.log`). All 22
focused native tests passed in 106.71 s
(`build/reference-path-native-gates.log`). Coverage includes the fingerprint
goldens, exact native packet strings, copy independence, repeated/nested
occurrences, source refresh, placement and curve references, appearance,
projection/wrapping, drawing handedness and associative measurement contracts.

The initial ten GUI gates passed eight scenarios: Feature, Assembly refresh,
refresh scope, selection filtering, external faces, associative drawing
clearance, detail placement and projection. Two test assumptions needed
investigation; they are not counted as passed in that run
(`build/reference-path-gui-gates.log`).

The Derived Copy test looked for its preview Origin only in the base scene.
The existing optimized command publishes that Origin in its transient context
layer. The test now checks both actual presentation layers and retains its real
reference-entry, confirmation, persistence and Undo checks. It passed in
34.32 s (`build/reference-path-gui-diagnostics.log`). The Component Properties
fixture's earlier deletion framed the remaining component; Undo restored the
other component without refitting that camera. Its faces were outside the
viewport. Diagnostics confirmed exact original identities and acceptance by the
command filter. Explicitly fitting both restored components before the separate
mouse checks resolved that test setup issue. Real face offering/confirmation,
placement, origin dragging, persistence and Undo checks then passed in 19.46 s
(`build/reference-path-component-framing-gui.log`). No product picking or
placement behavior was changed for either GUI failure.

## Large-Assembly command measurements

The quiet, complete command/appearance lifecycle passed after integration
(`build/reference-path-commands.out.log` and `.err.log`). Same fixture, viewport,
GPU, geometry counts and command sequence as the preceding compact-index run:

| Complete action | Before shared paths (ms) | Shared paths (ms) |
|---|---:|---:|
| Open Point | 1268.350 | 817.445 |
| Open Feature | 1511.230 | 1135.210 |
| Open Point Feature shortcut | 1477.090 | 1153.180 |
| Open Pattern | 1250.210 | 878.905 |
| Cancel Point / Feature / Point Feature / Pattern | 196.958 / 205.828 / 232.049 / 198.850 | 186.506 / 193.634 / 195.078 / 193.291 |
| Open component source, first / existing tab | 883.767 / 695.008 | 790.550 / 663.544 |
| Return to Assembly, two visits | 11427.000 / 11047.400 | 9592.920 / 9634.440 |
| Return after source color change | 10902.800 | 9443.930 |
| Source color Undo | 469.621 | 426.682 |

These are single serial end-to-end runs, not hardware-independent guarantees.
Point opening improved by 35.6% and Pattern by 29.7%. Those two openings and all
four unchanged cancellations were below one second in this run. Both Feature
openings and the Assembly return remain above the target. Initial opening and
first frame took 96344.7 ms; no cold-I/O speedup is inferred from one run.

Opening/cancelling the four commands published no base scene, uploaded no GPU
geometry and rebuilt no adjacency or surface material batches. The lifecycle
checks passed for unchanged document state, geometry calculation counts, source
tabs, color preview, Cancel, changed/unchanged OK and Undo. The same 1,696,564
reference entries still contain the same 924 distinct occurrence paths.

The isolated 9.14x copy ratio must not be reported as a whole-command speedup.

## Large-Assembly presentation equivalence

The complete quiet navigation check passed in
`build/document-tab-anchor-exact-navigation.out.log` and `.err.log` after
explicitly restoring the historical viewport and camera viewport anchor:
845 x 742 logical pixels, DPR 1.5, horizontal anchor 32.5 logical pixels.
The ordinary camera pose alone does not include that resize-preserving anchor.
Earlier runs at width 861, or width 845 with anchor 0, 33 or 33.5, failed the
unchanged baseline comparison. An independent translation measurement between
the saved images found 48.75 physical pixels, which identified the missing
32.5-logical-pixel anchor. No original baseline file or tolerance was changed.

All 24 hover queries produced the identical 64 ordered candidates, including
geometry indices, complete identities and 17-digit distance strings. SHA-256:
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Four edge/wire orbit images and the zoom image were byte-exact. The two shaded
images differed in one and seven color channels by at most one 8-bit level,
within the pre-existing GPU rounding gate. Navigation performed zero geometry
calculations, base uploads or reference-index rebuilds and preserved documents.

Observed mean presented orbit times were 39.03 ms with edges, 22.41 ms shaded
and 39.62 ms wireframe. Pan/zoom means were 22.19/20.68 ms, and hover query,
handler and presented means were 16.76/11.19/44.64 ms. These are one Windows
run, not an isolated attribution of every timing difference to shared paths.
