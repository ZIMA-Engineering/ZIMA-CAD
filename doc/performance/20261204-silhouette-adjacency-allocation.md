# Silhouette adjacency allocation experiments

Status: no candidate retained. The capacity reservation change was removed after
complete loading did not confirm an improvement. The custom dense index and
arena alternatives remain private experiments. The accepted cache JSON reader
remains unchanged.

## Trace and invariants

Fresh `MeshView::upload_mesh()` builds a temporary hash table for exact pairs of
interned face identities and rounded vertex-class addresses. Its records retain
the first two incident triangles, side, endpoint vectors and normal vectors.
Three or more incidents permanently exclude a record. The existing face-rank
and coordinate sort determines publication order. The table is destroyed after
publication; it is not a persisted reference or a mathematical surface.

The first experiment replaces individually allocated hash nodes with contiguous
entries and an open-addressed index of `size_t` entry numbers. Entry addresses
are used only after insertion has finished. Equality, coordinate classification,
normal calculations, non-manifold handling, topology exclusion, exact face
identities and final ordering are unchanged. This introduces approximately sixty
lines of custom container code, so compare simpler standard-library allocation
alternatives before choosing an implementation.

## Private dense-index evidence

`build/silhouette-dense-cpu-checks.log` covers growth, duplicate keys, explicit
reindexing and forced hash collisions against `std::unordered_map`. Six trials
on the representative native Assembly produce the same 1,025,141 ordered
records: full face identity, all twelve float component bit patterns, source
triangles, side and coordinate addresses. No material calculation occurs.

| Trial | Standard hash table | Dense index |
| --- | ---: | ---: |
| 0 | 2,367.18 ms | 1,873.49 ms |
| 1 | 2,368.64 ms | 1,840.68 ms |
| 2 | 2,131.10 ms | 1,691.88 ms |
| 3 | 2,120.31 ms | 1,762.55 ms |
| 4 | 2,157.44 ms | 1,696.28 ms |
| 5 | 2,145.80 ms | 1,691.61 ms |

These timings exclude verification copies and container destruction. The private
candidate also passes the existing 242 ordered GPU, shading and framebuffer
records exactly, including non-manifold and invalid triangles, changing source
geometry, interleaved identities, connectivity reuse, camera and display modes.

## Complete loading comparison

`build/silhouette-dense-comparison.json` records six fresh alternating processes
and unchanged native fixtures. The measured boundary includes the first complete
model frame at 861 by 742, DPR 1.5. All runs report 1,289,386 vertices, 1,228,282
triangles, 198,737 display edges, 207,094 reference edges, 131,111 points and 2,774
axes. Both binaries retain the accepted JSON parser.

- Baseline SHA-256:
  `410CE8309527CD9C623EA8FCB7D0BA8222D4917E82D15B6839AE10291BCCA057`.
- Private dense candidate SHA-256:
  `D380413347B66581EC5A5938A1217D6B3B66902002A3715C576459CB0AAD57C5`.

| Run | First model frame | Adjacency |
| --- | ---: | ---: |
| A0 | 35,585.8 ms | 2,852.028 ms |
| B0 | 35,139.5 ms | 2,205.775 ms |
| B1 | 44,920.9 ms | 2,284.579 ms |
| A1 | 35,582.6 ms | 2,817.851 ms |
| A2 | 35,560.5 ms | 2,825.313 ms |
| B2 | 35,100.4 ms | 2,151.761 ms |

Median first frame improves 35,582.6 to 35,139.5 ms (1.25%); adjacency improves
2,825.313 to 2,205.775 ms (21.93%). B1 also slows in unchanged Part loading and
packet decoding; it is retained, not discarded. Median peak working set changes
13,293,682,688 to 13,236,699,136 bytes and sampled peak private allocation changes
13,848,539,136 to 13,830,230,016 bytes. These small total-memory differences do not
establish a general memory reduction.

## Simpler alternatives and selected candidate

`build/silhouette-allocation-cpu-checks.log` compares four implementations on the
same loaded fixture, alternating forward and reverse order. Every implementation
produces exactly the same ordered records and performs no material calculation.

| Trial | Original | Reserve twice the triangle count | Standard monotonic arena | Custom dense index |
| --- | ---: | ---: | ---: | ---: |
| 0 | 2,209.52 ms | 1,704.69 ms | 1,932.43 ms | 1,735.45 ms |
| 1 | 2,106.93 ms | 1,718.44 ms | 1,937.35 ms | 1,721.07 ms |
| 2 | 2,115.13 ms | 1,697.83 ms | 2,120.83 ms | 1,777.01 ms |
| 3 | 2,111.56 ms | 1,821.43 ms | 1,985.51 ms | 1,832.93 ms |

The smallest change is sufficient: the table commonly contains more unique
side records than triangles and exceeds its initial reservation while filling.
Reserve twice the triangle count instead. Guard multiplication with the table's
`max_size()`; fall back to the original reservation for counts beyond half that
limit. Capacity never restricts supported input or changes equality/ordering.
Neither the custom table nor the arena is integrated.

Require a useful complete-operation improvement before accepting this candidate.
No native schema or UI text changes are introduced.

The reservation candidate builds in the shared Windows implementation.
`build/silhouette-allocation-gpu-comparison.log` confirms all 242 ordered records
are identical to the accepted baseline for both prototypes. The four focused
native checks (silhouette normal bounds, appearance, translations and viewer)
pass in 51.46 seconds; see `build/silhouette-reserve-native-checks.log`.
Localization review finds no changed UI text or translation keys, and all five
catalogs are covered by the translation check.

## Reservation measurements and rejection

`build/silhouette-reserve-comparison.json` records a second set of six fresh
processes, with the same baseline, fixture, viewport and counts. Reservation
candidate SHA-256 is
`F5CCF585FB158D79BCC00694E88C6D468D7B3325E20400EF29230358FD30D848`.

| Run | First model frame | Adjacency |
| --- | ---: | ---: |
| A0 | 36,171.3 ms | 2,834.809 ms |
| B0 | 37,228.5 ms | 2,497.049 ms |
| B1 | 35,329.2 ms | 2,398.010 ms |
| A1 | 35,954.5 ms | 2,909.258 ms |
| A2 | 42,547.6 ms | 3,362.756 ms |
| B2 | 36,998.3 ms | 2,405.834 ms |

Median adjacency improves 2,909.258 to 2,405.834 ms (17.30%), but median complete
opening changes 36,171.3 to 36,998.3 ms (2.29% slower). Earlier unchanged phases
also vary; this is not proof that reserving capacity causes the whole slowdown.
It nevertheless fails to establish a useful complete-operation improvement in
this comparison. All runs, including A2, remain in the record. Median peak
working set changes 13,291,712,512 to 13,305,860,096 bytes; median sampled private
allocation changes 13,837,541,376 to 13,843,116,032 bytes.

Restore the original one-triangle-count reservation. Do not retain the custom
dense index either: its small 1.25% whole-operation median improvement, one much
slower run and additional container maintenance do not justify adding it here.
No GPU, geometry, reference, persistence or localization changes from these
experiments remain in production. Candidate-specific final GUI/navigation and
Linux checks were not run after rejection; previously accepted baseline evidence
still applies. Do not report the isolated 17-22% adjacency gain as a shipped
Assembly loading speedup.
