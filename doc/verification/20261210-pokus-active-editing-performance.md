# POKUS active editing and unchanged subassembly return

## Scope and implementation

Windows verification on 2026-12-10, based on `7d7c73d12` plus this change.
The tested source export excludes the unrelated transmission and native-format
work in the main working directory. No native document format or UI text changes.

- Closing the displayed source tab keeps the parent's parked scene instead of
  replacing its retention stamp with the tab that is about to be destroyed.
  Camera persistence, background-tab closing and dirty-document decisions remain
  on the existing paths.
- Ordinary Extrusion/Revolution reference entry batches its preview until both
  reference assignment and automatic work-plane selection finish. The user
  explicitly approved this limited change. Selected supports still use the
  shared exact placement resolver. New private internal profiles reuse the
  existing small reference carrier; unsupported/editing cases keep the full input.
- An independent ordinary Sketch commits through the metadata transaction only
  after checking other history, Sketches, constructions, Body ownership and
  outgoing dependencies. It retains immutable calculated boundaries, native
  caches and existing material diagnostics. Dependent/material changes retain
  the calculation path. Inline ordinary Sketch dimensions use this same command.
- Terminal ordinary Sketch editing over supported imported Part material reuses
  the validated Assembly annotation layer. The private Sketch uses the existing
  draft layer for drawing, dragging and Undo/Redo. Existing root/subassembly
  Sketches use that layer too. Source identity/generation, occurrence path,
  publication and rollback boundary guard reuse; unsupported inputs fall back.
  Properties owns its required input publication, avoiding an unused final scene.

## Fixture and measurement

An isolated native copy of `GP10/POKUS.asmz` and 94 dependencies was used.
`build/verification/pokus-return-1210-data/original-inventory.json` records hashes;
`pokus-input-integrity-1210.json` confirms all 95 originals and copied inputs
remained unchanged. GUI changes were private/in-memory. Native persistence tests
use disposable files.

**Later fixture correction:** this copy was incomplete. Its preparation script
did not expand compressed Assembly packets, omitting 168 dependencies. The
original station contains 1,570,767 displayed triangles; the earlier copy contained
324,466. The measurements below describe only that incomplete copy and do not
establish responsiveness on the full user Assembly. See
`20261210-pokus-tab-switch-and-reference-latency.md` for the corrected fixture and
the reproduced long reference-entry delay. No original documents were modified.

Hardware: NVIDIA RTX PRO 5000
Blackwell, driver 596.58; Windows Release C++, Qt 6.11. GUI probes run the real Qt
widgets and mouse events on a private Windows desktop with GPU presentation.
No build ran concurrently with the measured GUI probes. Reference measurements
use a 2250 x 1250 logical window (1.5 device-pixel ratio). Sketch lifecycle probes
use the normal verification window. Timings include event processing and the
presented frame; camera alignment is separately recorded and allowed to finish.
They are observations on this machine, not universal latency guarantees.

| Operation | Before | After |
| --- | ---: | ---: |
| Close unchanged subassembly, three samples | 1816–1949 ms | 466–513 ms |
| Extrusion face reference, two samples | 394–432 ms | 147–163 ms |
| Revolution face reference, two samples | 651–659 ms | 143–188 ms |
| Commit new independent Sketch in nested Part | 7036 ms, one material calculation | 990 ms, zero material calculations |
| Existing nested Part Sketch inline dimension | 11.7–12.9 s in diagnostic runs | 840–841 ms, zero material calculations |

Close results: `pokus-close-1210-before` / `pokus-close-1210-final`.
Reference results: `pokus-reference-profile-1210` /
`pokus-reference-carrier-timing-1210`. Sketch results:
`pokus-sketch-1210-before`, `pokus-sketch-nested-1210-carrier`,
`pokus-sketch-nested-1210-layer` and `pokus-sketch-*-1210-private`.
Diagnostic intermediate builds are identified explicitly; they are not claimed
to be separate measurements of the published binary.

| Final GUI context | Rectangle second click | Return to Properties | New Sketch OK | Existing locked-corner drag |
| --- | ---: | ---: | ---: | ---: |
| Part in nested subassembly | 66 ms | 184 ms | 990 ms | 166–200 ms |
| Part directly in root assembly | 65 ms | 131 ms | 420 ms | 166–167 ms |
| Same large Part opened independently | 366 ms | 416 ms | 656 ms | 700–747 ms |
| Active subassembly's own Sketch | 67 ms | 130 ms | 333 ms | 150 ms |
| Root assembly's own Sketch | 67 ms | 131 ms | 308 ms | 169–170 ms |

Assembly/root final records are `pokus-sketch-assembly-1210-final` and
`pokus-sketch-root-1210-final`. Nested/immediate/standalone records end in
`-1210-private`. Entering Sketcher includes about 0.88 s of intentional camera
animation. The original nested rectangle second click already measured 83 ms;
the investigation did not reproduce a multi-second delay for that exact new
rectangle action. Existing Sketch dragging did expose repeated full scene work.

The corrected Assembly-context reference confirmations publish no new base
scene, GPU material upload or reference spatial tree and invoke no OCCT. All nine
material command families were exercised twice; complete confirmations measured
143–413 ms in the nested Part run. Immediate and standalone comparisons are in
`pokus-reference-immediate-1210-final` and
`pokus-reference-standalone-1210-final`. Sketch face placement, replacement,
inspection, confirmation and repair checks passed in
`pokus-sketch-reference-1210-final` (initial confirmation 261 ms).

## Correctness matrix and limits

| Area | Verification |
| --- | --- |
| Tab return | Three actual open/close cycles; exact material vertices, triangles and reference identities; camera restoration; background tab close; dirty Cancel and Discard; no OCCT. Unchanged close has zero GPU uploads and zero rebuilt adjacency/reference trees. |
| Private Sketch GUI | Real rectangle clicks, repeated point dragging, axis equations, successive unlocked dimension value edits, explicitly locked dimension while dragging, point movement, inline dimensions, native segment/witness equations, private and document Undo/Redo, Properties Cancel, unchanged OK and unchanged revision. All five contexts above passed. |
| Selection/context | Hover/candidate cycle, ordinary click and owning Tree synchronization, double-click dimension inspection, exact occurrence identity, source-tab return, passive outer Assembly and unchanged material. |
| Retained reference oracle | `pokus-sketch-nested-1210-oracle` and `pokus-sketch-assembly-1210-oracle`: compare prepared exact reference data with complete native geometry; exercise retained readers/copies and ownership transfers, preexisting Sketch activation, no duplicate strokes/datums, Assembly Sketch deletion and Undo/Redo. |
| Authored material profiles | `pokus-owned-extrusionaction-1210-final` and `pokus-owned-revolutionaction-1210-final`: real circle/axis drawing, return/reentry with identical definition and frame, nonempty operation preview, work-plane and full scene oracles, Cancel without document changes; both passed. |
| Existing multi-selection | `pokus-ctrl-regression-1210-final`: actual GUI source-appearance/Ctrl selection and batch-action contract passed after the scene changes. |
| Native material/persistence | `component_source_tests`: independent Sketch create/edit with and without preexisting material errors, shared immutable Body/boundary identity, zero material calculations, Undo/Redo, native save/reopen with definitions/material/diagnostics retained; existing changed-source and nested display tests. |
| Native dimensions/dragging | Existing `sketch_dimension_command_tests`, `sketch_contour_drag_tests`, `sketch_properties_command_tests`, `assembly_sketch_properties_tests`: applicable length/coordinate/angular/radius/diameter/ellipse dimensions, driving/reference and locked/unlocked states, under/full constraint, selection orders, orientations/contact sides, native/external supports, repeated edits/drags, impossible edits, trimming, persistence and history. |

All five native test executables passed, 6.57 seconds total; see
`build/verification/pokus-native-layer-1210-results.log`.
The native matrix is broader than the GUI matrix. Every dimension kind was not
repeated through the GUI on the large fixture; GUI coverage is the rectangle and
profile workflows listed here. Dirty **Save** during tab closing, arbitrary
multi-Body/history rollback combinations, other GPUs/DPI settings and Linux were
not newly verified. Unsupported optimization cases keep their established path;
this is not evidence that every such path meets the same timing target.

Localization review: no changed user-visible strings; Czech, English, German,
French and Russian catalogs validate with 6048 keys, 5589 source calls and zero
missing translations (`pokus-localization-1210.json`). Local test records remain
under `build/verification`; disposable copied configuration is not required to
reproduce them because the runner restores it from the factory export.
