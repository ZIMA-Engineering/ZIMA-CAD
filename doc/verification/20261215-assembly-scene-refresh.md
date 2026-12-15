# Explicit Assembly regeneration through the displayed frame, 2026-12-15

## Scope and safeguards

Explicit Regenerate still visits the current dependencies and solves the affected
mate branches. After that work, a root containing only ordinary Part occurrences
can keep the previous 3D publication. The check requires a current root and
viewer stamp, identical occurrence hierarchy and placements, the same immutable
calculated sources, source paths, mate definitions and dimension layouts. Missing
or invalid components, derived copies, nested assemblies, additional authored
geometry, transient editing and inspection states use the normal publication
path. The callback rechecks the source generation and publication after source
refresh. The Tree and current appearance still update. Tab navigation, document
formats, reference equations and Undo semantics have no changes.

For changed geometry, the viewer can overlap midpoint and envelope preparation,
the two picking indices when preserving the camera, and copying static reference
edges with building the owner maps. The additional viewer threshold is 131,072
display triangles on machines with at least three hardware threads. The edge
copy task needs at least 8,192 source edges. It preserves original order and
finishes before scaled helpers are appended. The option
`ZIMA_SERIAL_VIEWER_PREPARATION=1` disables the parallel paths. Plane dimension
witness lookup encodes the occurrence path once per query.

## Windows Release measurements

A local GUI probe compared commit `07cc133a8` with this change. It opened the
same private 53-Part subassembly used in the [mate tests](20261215-assembly-mate-chains.md).
It added 19 coincident plane mates in memory. Overlap identified candidates.
Native analytic planes established contact within 1e-7 mm and parallel or
opposite normals within 1e-10 of unit absolute dot product. The two measured
edits were in different branches. No source model was saved or distributed.

The view contained 338,266 display triangles and 37,518 reference edges.
The viewport was 1481 x 947 logical pixels at scale 1.5 on an NVIDIA RTX PRO
5000 Blackwell laptop GPU. Timings start at the Regenerate action after each
edit or history step. They include event processing, frame presentation and
GPU completion. The initial publication, independent solve, frame capture
and reference validation are outside the timed interval. Both runs enabled
the same profiling options. Values are medians in milliseconds on one machine.

| Input | Samples per build | Before | After |
| --- | ---: | ---: | ---: |
| No change | 3 | 605 | 87 |
| Move a branch root 1 mm along Z | 3 | 719 | 598 |
| Change a leaf mate offset by 0.25 mm | 3 | 739 | 561 |
| Regenerate after undoing either edit | 6 | 715 | 601 |

The unchanged case went from one base mesh publication to zero. Neither build
uploaded another GPU mesh for the unchanged case. Each edit and reversal
published and uploaded once. Regeneration did not calculate a solid or add a
revision. Each occurrence snapshot matched a full native solve from the same
input. These measurements do not describe the entire 472-occurrence assembly.

Separate checks after each of six states compared prepared exact references
with full native preparation. Compared with the previous build, 3 to 12 of
the 2222 x 1421 framebuffer pixels differed per image, by at most 1 of 255
per channel. With serial viewer preparation the corresponding range against
the parallel build was 5 to 9 pixels, also by at most 1. The checks did not
require identical framebuffer bytes.

## Regression checks

The independent and repeated component drag UI tests now run Regenerate twice
after history replay. On the second call they check the camera, occurrence
snapshots, revision, calculation count, base publication, reference builds,
GPU uploads and exact reference packets. The source-change drag case covers
a changed closed Part. The refresh scope UI test checks two unsaved Parts
and explicit regeneration after tab switches.

Run the following groups from a configured build with the test runtime on PATH.

```sh
ctest -R '^zima_cpp_component_drag_(independent|repeated|source_change)_ui_contract$' --output-on-failure
ctest -R '^zima_cpp_(assembly_(chain|contract|annotation_cache|reference_summary)_tests|viewer_contract_tests|refresh_scope_ui_contract|assembly_(visibility|presentation|refresh|history_cursor)_ui_contract|translations_contract)$' --output-on-failure
```

All changes use the common C++ implementation. No user-visible strings changed.
Linux was not built or timed during this verification.
