# Reference packet helper capacity

Status: combined capacity and owner-lookup change accepted after complete-command
measurement and exact geometry/selection verification. Capacity alone did not
demonstrate a complete-confirmation speedup.

## Trace and scope

The accepted build before this experiment is
`D04D3696AC4AECD351BB581D8293859DA9C7D949EB588C81087AD79C218D1C9E`, saved
as `zima-cad-cpp-sketch-publication-baseline.exe`. A fresh ZE0064 Sketch lifecycle
run confirms the four-segment feature in 5,866.8 ms, with one scene publication,
one reference build, no GPU upload and no OCCT calculation. The native rectangle,
repeated dragging/dimension changes, Undo/Redo, selection/inspection and tab
restoration checks pass. This remains above the interaction target.

Additional opt-in phase diagnostics show that reference-packet construction
spends 212.249 ms copying static edges, 65.708 ms appending scaled borders,
216.128 ms constructing solid triangles and 173.445 ms appending scaled faces.
That diagnostic run confirms the feature in 5,637.75 ms; this is a trace, not
an A/B speedup claim. The former arrays reserved space for solid triangles only.
The first appended helper face then grows the large arrays again. The edge
array also grew while copying the unchanged static references.

The candidate reserves the edge upper bound before copying and reserves exact
eligible helper-face capacity alongside the solid triangles. The construction,
filtering and scaling loops are unchanged. Static indices, helper tail offsets,
face/edge/occurrence identities, coordinates and candidate order remain defined
by the same loops. No new cache, native fields or placement behavior is introduced.
The helper count uses exactly the existing screen-constant-plane predicate and
the existing minimum four-point condition. A helper still contributes four
vertices, six indices and two face references.

No user-visible text changes; localization review requires no catalog changes.
Both platforms use the same C++ implementation. Linux is unverified. The user's
normal executable and source models are not modified by isolated verification.

## Verification plan

Run the viewer and complete appearance native suites, the existing 144 Sketch
presentation comparisons, exact synthetic render/selection checks, actual GUI
Assembly command/rollback and source-refresh checks. Then compare serial complete
Sketch lifecycles against the saved baseline, retaining every sample. Recheck
the representative scene's ordered picking identities and seven golden frames.
Logs use `build/reference-tail-*` and `build/sketch-publication-*`.

## Completed correctness checks

The candidate executable is
`D95E39DDC58EE3FE2A792DC3E27ED02325B03934845DA96A8D12CFFEC408941A`.
Viewer and appearance contracts pass 2/2 in 26.83 s; all 144 Sketch presentation
comparisons pass in 15.28 s. The synthetic benchmark retains all 242 ordered
connectivity, shading and framebuffer records exactly against its established
baseline. The first comparison script accidentally compared timing fields and
omitted warm-frame rows; the corrected script compares every labeled output
record with only timing fields removed. No golden or tolerance was modified.
See `build/reference-tail-exact-comparison2.txt` and the raw synthetic logs.

Actual GUI Assembly command/rollback checks pass on `tab-c296cde0`; source and
appearance refresh checks pass on `tab-644aa779`. Logs are
`build/reference-tail-gui-run.log` and the corresponding case files.

Large-scene navigation also passes: the same 64 ordered candidate identities and
distances, six byte-identical golden frames and six channels differing by one
level in the remaining shaded frame, within the established GPU tolerance.
Orbit, pan and zoom preserve documents/base/kernel count with no uploads or
reference builds. See `build/reference-tail-exact-navigation.*`.

## Capacity-only measurement

Six serial fresh processes ran without concurrent builds or tests. Each
completed the native rectangle, repeated dimension/drag, Undo/Redo, actual
selection/inspection and tab restoration checks. Final OK always publishes one
scene/reference packet and performs no upload or body calculation.

| Run | Final Sketch OK (ms) | Its complete reference preparation (ms) |
| --- | ---: | ---: |
| Baseline 0 | 5,866.80 | 1,380.101 |
| Capacity 0 | 6,367.18 | 1,987.211 |
| Baseline 1 | 6,175.12 | 1,515.737 |
| Capacity 1 | 5,555.46 | 1,012.518 |
| Baseline 2 | 5,656.68 | 1,298.920 |
| Capacity 2 | 5,886.28 | 1,047.240 |

Median complete confirmation changes from 5,866.80 to 5,886.28 ms: no demonstrated
improvement. Median reference preparation improves by 24.12%, and sampled peak
private bytes decrease by 293,011,456 bytes. Working-set peaks are nearly equal.
The first candidate run has a 1,133.053 ms owner-map/marker phase, versus
196.745 ms in the preceding diagnostic. Retain this outlier; its cause has not
been independently established. The helper-face append itself takes 1.676 ms.
All samples are in `build/reference-tail-comparison.json`; the separate
diagnostic run is excluded from this A/B table.

## Follow-up owner lookup

The same reference builder constructs a temporary container candidate, including
copied owner/occurrence strings, for every edge. Its group map also constructs
the same lookup key repeatedly. Consecutive edges usually have the same owner.
The follow-up retains those strings and the map node's vector address until
either exact owner or occurrence changes. Every edge still goes through the
unchanged eligibility predicate; semantic keys, geometry, ordering and per-edge
selection rules are not cached or skipped. `std::map` insertions preserve the
node address, and it never escapes this single build operation. Interleaved
owners reset the lookup normally. This is measured separately against the same
pre-experiment baseline, with the capacity change included.

## Combined result

Candidate `A97A0D66ADA5B52D327DFE655B8322B30D93E72A8CFF489C2BB00EC16326435A`
passes viewer and appearance contracts (2/2, 26.80 s), the 144 Sketch presentation
comparisons (15.20 s), and all 102 exact scene/render/selection records from the
Assembly benchmark. Actual GUI rollback and source refresh checks pass on
`tab-3473fe1f` and `tab-1461a0e4` (`build/reference-owner-gui-run.log`).

Four fresh serial Sketch lifecycles, without concurrent builds or tests:

| Run | Final Sketch OK (ms) | Its complete reference preparation (ms) |
| --- | ---: | ---: |
| Baseline 0 | 5,672.17 | 1,405.613 |
| Combined 0 | 5,276.10 | 1,001.779 |
| Baseline 1 | 5,724.88 | 1,402.891 |
| Combined 1 | 5,259.43 | 1,022.259 |

Median complete confirmation improves from 5,698.525 to 5,267.765 ms (7.56%,
430.76 ms), with both pairs improving. Reference preparation improves from
1,404.252 to 1,012.019 ms (27.93%). Each confirmation retains one publication,
one reference build, one source refresh, zero uploads and zero OCCT calculations.
All native rectangle equations, repeated dimensions/drags, Undo/Redo, actual
selection/inspection and tab restoration checks pass. Initial loading is noisy
and does not improve in this sample: median 51,803.25 versus 52,179.15 ms.
Sampled peak private bytes decrease by 385,683,456; working sets are nearly equal.
See `build/reference-owner-comparison.json` and all four underlying logs.

Large-scene navigation retains all 64 ordered candidate identities and distances
(digest `723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`).
Six of seven golden frames are byte-identical; six channels in one shaded frame
differ by one level, within the established GPU tolerance. Navigation has no
uploads, reference rebuilds or kernel changes and preserves document state.
See `build/reference-owner-exact-navigation.*`. No format or user-visible text
changes; the localization review therefore adds no keys. Linux is unverified.
