# Silhouette ordering by exact face rank

Status: accepted after exact-output checks, six alternating complete-operation
measurements and final large-Assembly navigation. Windows verified; Linux pending.

## Trace and change

Fresh `MeshView::upload_mesh()` adjacency already interns exact face keys in a
lexicographically ordered set. Candidate ordering nevertheless compares those
potentially long strings during each sort comparison. Assign each interned face
its rank in that existing set once and store the rank beside each eligible
record's pointer. Sorting by this integer and the unchanged coordinate pair is
equivalent to the current face-text/coordinate order. Reuse the same rank for the
retained connectivity's face-key index.

This changes only transient sorting data. Preserve coordinate rounding, vertex
classes, triangle incidence, the exclusion of non-manifold/topological edges,
normal calculations, retained-connectivity guards and all published identities.
It introduces no native-format or user-visible-text change. Do not combine the
separate, unintegrated coordinate-hash experiment with this change.

## Private evidence

`build/silhouette-rank-cpu-checks.log` compares the original and ranked complete
adjacency preparation in six alternating trials on the same loaded representative
Assembly. All 1,025,141 output records have identical ordered coordinate/normal
bytes, source triangle identities, side and coordinate addresses. No kernel
material calculation occurs. Timings exclude the post-timing verification output
copy and container destruction; these are not user-command timings.

| Trial | Original | Ranked |
| --- | ---: | ---: |
| 0 | 2,475.77 ms | 2,150.23 ms |
| 1 | 2,384.73 ms | 2,099.35 ms |
| 2 | 2,522.22 ms | 2,121.29 ms |
| 3 | 2,423.01 ms | 2,080.31 ms |
| 4 | 2,397.63 ms | 2,037.50 ms |
| 5 | 2,404.16 ms | 2,094.97 ms |

## Measurement boundary

Compare existing GPU upload/framebuffer records before and after integration,
and run silhouette connectivity/normal bounds, viewer, appearance and command GUI
checks. Alternate fresh complete Assembly loading runs against accepted
Pattern SHA-256 `DEB009EE5E6334E90E440C810B34102F1CC777D20F6B16152EFCD8517B504354`.
Report complete first-presentation time, adjacency phase, work counts and memory
separately. Verify final ordinary navigation/selection identities and images.
Keep the change only with a measured useful complete-operation benefit and
equivalent behavior. Linux verification remains a separate release requirement.

## Candidate verification

The change is confined to the fresh adjacency ordering block in `mesh_view.cpp`.
It also removes the later redundant text-to-face-index map by carrying the same
exact rank into connectivity publication. The coordinate-hash prototype is not
included. The candidate builds and `compare-silhouette-rank-contract.py` verifies
242 identical ordered GPU/shading/framebuffer records against the pre-change
executable. This includes non-manifold and invalid triangles, long/interleaved
face identities, changed topology, source changes, forced fresh rebuilds and
retained connectivity, display modes, opacity and camera changes.

Four focused native contracts pass: silhouette normal bounds (0.28 s), appearance
(29.40 s), translations (22.43 s) and viewer (1.34 s). Actual GUI suites
`ASSEMBLY_COMMAND_SCENE` (`tab-9887e4dc`) and `DERIVED_COPY` (`tab-31c4e568`)
pass, including retained Point/Pattern sessions and source invalidation.

## Complete loading measurements

`build/silhouette-rank-comparison.json` records A0/B0/A1/B1/A2/B2, with fresh
processes and unchanged private native fixtures. The measured boundary includes
opening the complete Assembly and presenting its first frame, not just parsing.

| Trial | Original first frame | Ranked first frame | Original adjacency | Ranked adjacency |
| --- | ---: | ---: | ---: | ---: |
| 0 | 64,290.4 ms | 61,965.6 ms | 4,121.344 ms | 3,877.244 ms |
| 1 | 71,798.4 ms | 63,075.7 ms | 6,010.023 ms | 3,831.417 ms |
| 2 | 64,838.0 ms | 62,290.1 ms | 4,360.693 ms | 3,664.909 ms |

The first-frame median decreases from 64,838.0 to 62,290.1 ms (3.93%); the
adjacency median decreases from 4,360.693 to 3,831.417 ms (12.14%). All three
pairs improve, but the second original run has a clear timing spike. Do not
attribute the entire first-frame difference to this local sorting change. The
isolated six-pair check supports the mechanism: its median decreases from
2,413.585 to 2,097.16 ms (13.11%).

All six runs present 1,289,386 vertices, 1,228,282 triangles, 198,737 display
edges, 207,094 reference edges, 131,111 points and 2,774 axes at 861 by 742 logical
pixels, DPR 1.5. Peak working set stays approximately 14.24–14.30 GB and sampled
private bytes 14.79–14.90 GB. Memory sampling runs every second; it is not an
allocation-peak measurement. The initial runner mistakenly rejected the valid
small startup-scene adjacency phase. After correcting that assertion, it reused
the completed, hash-verified A0 and ran B0/A1/B1/A2/B2 serially.

## Final navigation and retained binary

`build/silhouette-rank-final-navigation.out.log` passes 24 hover samples with
64 identical candidate identities, SHA-256
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Six of seven framebuffer comparisons are byte exact; the remaining image has
three channels differing by one level, within the established rendering tolerance.
Twelve orbit frames in each of three display modes, three pans, three zooms and
actual mouse orbit preserve the documents and kernel calculation count. These
navigation actions perform zero scene uploads; pan/zoom rebuild no references.
This separate run uses an 845 by 742 viewport, so its frame times are not compared
with the loading A/B series.

The accepted private executable is
`build/cpp-windows-release/zima-cad-cpp-silhouette-rank-accepted.exe`, SHA-256
`43310DFA84F1B1869CBB560A7989E45B9C345B27564AA714F490E4620028EE4F`.
The user's normal development executable is unchanged. No native format, saved
identity, geometry tolerance or UI text changed; translation contracts pass.
