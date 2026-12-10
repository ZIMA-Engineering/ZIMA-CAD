# Assembly history dependency source reuse

## Scope and cause

The user reported a long apparent hang after moving a component with its purple
origin handle and pressing Undo. Dependency reconciliation correctly visited the
owning hierarchy, but reread closed native sources that the Workspace had already
hydrated. Nested Assembly reads also hydrated their descendants again.

`Sources` now borrows valid native Part definitions and copies the corresponding
hydrated Assembly definition from the existing Workspace cache. Open documents
remain authoritative. The cache access checks path, identity, file availability,
modification time and source generation. Family sources and invalid cache entries
continue through the existing native reader. Dependency validation, atomic
publication, placement solving and native formats are unchanged.

## Paired native measurement

Private fixture: `build/verification/assembly-performance/ZE-CAD-01/ZE0064-0000-0000.asmz`.
Each executable ran in a separate process, serially, without concurrent builds.
The baseline was linked from the same implementation with only the three cache
borrowing statements removed. Both processes loaded the Assembly, moved its first
component by 7 mm, then exercised Undo, Redo and Undo. Every step checked exact
serialized definitions, unchanged open-document count and zero Body calculations.

| History/dependency phase | Native reread baseline | Cache candidate |
| --- | ---: | ---: |
| Undo | 96,211.3 ms | 28.2207 ms |
| Redo | 115,451 ms | 19.7024 ms |
| Undo again | 106,555 ms | 18.9998 ms |

These numbers exclude scene preparation and rendering. They are not whole-CAD
or whole-Undo speedup claims. Logs: `build/undo-history-reread-baseline.log` and
`build/undo-history-cache-candidate.log`.

## Complete GUI operation

The current candidate opened the same private Assembly, selected the first
component, located its actual purple handle in the framebuffer, and sent real
press/move/release events. Undo/Redo used the GUI actions and waited for the
completed frame. Exact component placement, references and visible geometry
were restored, with zero Body calculations.

| Completed action | Elapsed |
| --- | ---: |
| Drag | 17,297.4 ms |
| Undo | 9,905.35 ms |
| Redo | 9,973.21 ms |
| Undo again | 9,869.50 ms |

The dependency phase inside those GUI operations was 24.7–30.0 ms; scene
preparation alone was 5.64–5.85 seconds. The minute-long dependency reread is
removed, but complete drag and history presentation still miss the interaction
target. Further scene optimization remains required. These GUI figures have no
paired full-operation baseline. Logs: `build/history-source-reuse-drag-undo.*.log`.

## Correctness and limitations

- Context-reference transaction, component-source and component-property native
  suites passed (three suites, `build/undo-source-cache-tests-final.log`).
- The new transaction fixture covers repeated history steps, changed native
  Part dependencies, changed/open Assembly cache rejection, wrong identities,
  missing source files and unchanged material calculation count.
- Selection of a newly authored four-segment Assembly Sketch also passed the
  existing full GUI lifecycle on this large fixture. The single click selected
  the owner and Tree row in 513.855 ms; double-click inspection took 211.979 ms.
  Both left the document unchanged and performed no Body calculation. Driving
  dimension edits, private Undo/Redo and the tab transition checks passed.
  `build/assembly-sketch-selection-current-sketch-lifecycle.out.log` records the
  complete lifecycle; opening Properties and final confirmation remain slower
  than the target. This does not constitute every Sketch dimension variant.
- No user-visible strings or persisted contracts changed in the cache fix.
  The normal development executable has not been replaced by these candidates.
- Windows only was executed. Linux and the complete release gate remain pending.

## Part Hole display refresh

The private GUI fixture opened an existing source Part in its own tab and added
a real Hole through the application command. Returning to the Assembly displayed
the new Hole in every visible occurrence of that exact source document. Undo in
the Part and another Assembly return restored the original vertex and triangle
arrays exactly. Neither Assembly transition calculated a Body or solved mates.

Ready times were 13,903.7 ms after the unsaved Hole and 13,349.8 ms after Part
Undo. The destination tab and retained image appeared in approximately 11 ms;
this is explicitly not the fully-ready time. Source refresh took 3.06–3.80 s,
appearance preparation 1.88–1.94 s and GPU adjacency preparation about 3.1 s.
The actual Hole kernel work was about 23 ms. The expensive remaining work is
propagation and presentation of calculated geometry.

Logs: `build/assembly-part-update-corrected-part-hole.*.log`. The initial test
attempt used unsupported abbreviated rotation keys; the corrected fixture uses
the established `rotation_y` and `rotation_z` arguments. Production Hole behavior
was not changed to accommodate that test error.

## Verified prepared-scene reuse after a direct component drag

Direct purple-handle movement in the active top-level Assembly retains its
pre-drag scene in the existing bounded MeshView retention slot. Exact transaction
revisions, monotonic data generations, runtime identity and viewer publication
guard Undo/Redo reuse. The ordinary source refresh, Tree and selection setup
still run. Any changed source rejects reuse. This does not optimize general
history commands, nested in-place editing or the initial drag itself.

The large ZE0064 GUI fixture passed exact placement/reference definitions,
vertex and triangle arrays, zero Body calculations, one prepared-scene restore
per Undo/Redo, and no reference-index reconstruction. A second serial baseline /
candidate comparison used the same fixture and actual UI actions:

| Complete action | Pre-scene-reuse binary | Candidate |
| --- | ---: | ---: |
| First Undo | 8,253.57 ms | 246.738 ms |
| Redo | 8,305.41 ms | 235.046 ms |
| Second Undo | 8,117.15 ms | 205.979 ms |

Median latency fell from 8,253.57 to 235.046 ms (97.15%, about 35.1 times faster).
The earlier candidate process measured 228.927 / 254.954 / 236.841 ms. These are
complete ready times including rendering, not the earlier native history-only
measurement. Initial loading and actual drag remain separate costs; the paired
candidate's drag still took 16.46 seconds.

Five small nested-fixture processes additionally passed actual Escape during a
drag, a press/release without movement, an intervening rename, an intervening
visibility edit and a camera change. Cancel/no-motion preserve document history;
other edits reject the old scene; camera changes survive a valid restore.
A sixth process changed the calculated closed source Part before Redo: reuse was
rejected, both displayed occurrences used the exact new depth, and Assembly
display did not calculate material. The private source file was restored from
its saved bytes and timestamp. No user files were modified.

Retention keeps one displaced scene and GPU upload, increasing peak memory.
The first candidate process used 18.54 GB peak working set versus 15.46 GB in
the previous nonretaining run. This is a measured memory tradeoff, not a memory
optimization. Any incompatible command may replace the bounded retained slot.
No persisted format or user-visible text changed. Linux verification remains
outstanding; only Windows was built and run.

Logs: `build/drag-scene-large-drag-undo.*`,
`build/drag-scene-paired-*-drag-undo.*`,
`build/drag-scene-guard-*-drag-undo.*`, and
`build/drag-scene-invalidation-drag-undo.*`.
The pre-prototype GUI executable is frozen as
`zima-cad-cpp-history-cache-pre-scene.exe`, SHA-256
`D144D7FBAA5AE36673FF4E9081F7F62F45B2E95C5BD8CCCAAAC1C73044DA8492`.
