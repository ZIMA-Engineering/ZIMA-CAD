# Assembly Feature Sketch lifecycle, 2026-12-05

## Report and reproduced path

The user reported 124 seconds after confirming a Sketch in ZE0064. Standalone
Sketch creation and the reference-only Feature Sketch used different preparation
paths. The latter reproduced a 107.520-second final OK in the current local
Release build before this fix. Source preparation alone consumed 85.816 seconds:
it unnecessarily prepared recursive Assembly regeneration, including mate solving.
A native regression with an intentionally unsolved mate independently failed
with `Creating a datum implicitly solved component placement`.

The private fixture is
`build/verification/assembly-performance/ZE-CAD-01/ZE0064-0000-0000.asmz`.
Its source is recorded in that directory's source manifest. Original user files
were not modified. The viewport was 2800 by 1500 logical pixels, DPR 1.5, with
1,228,282 material triangles. Windows Release used the NVIDIA RTX PRO 5000
Blackwell laptop GPU, driver 596.58. Comparisons use the same local build
configuration and authored fixture, not different STEP display tolerances.

Evidence is in `build/verification/sketch-hover-20261205`. The baseline contains
the previously pending application changes plus diagnostic tests; it is not a
pristine release-commit benchmark.

## Operation boundaries

- Creating or editing a reference-only Feature Sketch consumes current source
  geometry through the existing private reference-input preparation, as Point,
  Axis and Plane already do. It does not solve component mates. An unchanged OK
  remains a no-op. Material-operation history retains its existing preparation.
- For internal reference Features without external Sketch inputs, legacy plane
  supports, compound references or Up-to endpoints, prepare only the authored
  component supports through the existing exact occurrence selector and ordinary
  frame conversion. The shared placement solver is unchanged. Other inputs
  retain complete reference preparation.
- A newly authored private Feature Sketch can retain its validated Assembly
  material scene while returning from Sketcher. Its existing native wire, work
  plane, ownership and parameter channels supply the preview. Adopted or edited
  saved Sketches retain the existing full scene/rollback path.
- Reference-only Feature Sketch annotations can use the existing material-prefix
  and annotation-suffix publication. Runtime identity, native source snapshots,
  placement, visibility, history boundary and base-publication guards still apply.

No persisted fields, geometry tolerances or display tessellation settings changed.
No user-visible text changed; localization review therefore requires no new keys.

## Measurements

All timings include an actually painted and presented View frame. Camera entry
waits for the normal 850 ms animation to settle. The diagnostic initial-frame
watchdog was raised from 5 to 30 seconds; this does not change measured latency.
Initial loading remains a separately measured operation, approximately 34 seconds.

| Operation | Baseline | First fix | Selected supports and layer reuse | Entry support selection |
| --- | ---: | ---: | ---: | ---: |
| Enter owned Sketch, camera settled | 3.356 s | 3.190 s | 3.309 s | 1.378 s |
| Return drawn Sketch to Properties | 8.645 s | 1.685 s | 1.664 s | 1.703 s |
| Final referenced Sketch OK | 107.520 s | 12.010 s | 0.675 s | 0.668 s |
| Document Undo | 7.346 s | 7.567 s | 0.413 s | 0.402 s |
| Document Redo | 5.645 s | 5.336 s | 0.514 s | 0.510 s |

The second optimization passed the root GUI flow with no base publication or
GPU upload during these operations. Source preparation took 37 ms, selected
component support preparation 85 ms and owned-frame resolution 0.181 ms. A
further entry optimization passed in `feature-sketch-fast-v3.log`, including
native preview and committed wire/owner/occurrence comparisons after OK and
Redo. It selects only the authored supports for the unchanged resolver when
the entire private carrier has no external Sketch inputs or other consumers.
Do not generalize this root result to untested lifecycle variants.

## Verification scope

Baseline and first-fix GUI runs pick a real nested component face with mouse
events, verify its exact native plane and occurrence identity, enter Sketcher,
draw a rectangle, check its equations, return to Properties, confirm, and execute
Undo/Redo. Material vertex coordinates, triangle indices and face identities
remain equal. The first-fix run also compares the preview's native segment
coordinates, reference ownership and overlay flags. No body calculation occurs.

The native profile matrix covers Point, Axis, Plane and nonempty Feature Sketch,
open unsaved and closed changed sources, unchanged confirmation, local offsets,
all twelve original supports of a symmetric box extrusion at signed offsets,
missing-reference rejection, source immutability, current rollback inputs,
save/reopen, Undo/Redo, explicit mate regeneration and later source refresh.
The selected-support extension of this matrix passed. The annotation
cache test passed with both Point and nonempty Feature Sketch, including retained
readers and source/frame/visibility/history/runtime/publication invalidation.

Separate standalone Sketch GUI diagnostics in the same large viewport passed
root Assembly, active Part and active subassembly creation, rectangle dragging,
driving-length edits, private and document Undo/Redo, selection/inspection and
tab return. This is not exhaustive coverage of every Sketch constraint type.
The solver itself is unchanged. The five native Sketch suites covering commands,
dimension commands, reference commands, contour dragging and intersection
references passed (11.90 s combined wall time).

Both root and active-subassembly Feature Sketch GUI flows passed with the full
work-plane and exact-reference comparison oracles enabled. Oracle runs deliberately
perform redundant reference preparation and are correctness evidence, not latency
benchmarks. Active-Part Feature Sketch remains slow: final OK 17.916 s, with an
unnecessary material packet rebuild and complete Assembly publication. Its
no-body-evaluation assertion fails; do not report that branch as optimized.
Further Feature-path dimension/drag variants, external-reference checks and Linux
execution remain pending.

## Personal development delivery

At 23:12 local time on 2026-12-05 the user requested the current binary immediately
and confirmed the 124-second report concerned the main Assembly. The tested GUI,
current CLI and updater were copied into the existing local runtime used by
`zima-cad.bat`, with recoverable previous binaries and SHA-256 verification.
The installed GUI hash is
`3FBDD5329F0547D77B93DEE6E0297765614156844D4222A2077DDEA9F2981E8A`.
Installed GUI startup/placement and a separate real imported cut, Undo/Redo,
Save and native reopen passed. Settings and launcher hashes remained unchanged.
Evidence is in `build/verification/sketch-hover-20261205/local-delivery`.
This is a personal modified development build, still reporting version
`2026120501`, not a public release or completion of the remaining backlog.
