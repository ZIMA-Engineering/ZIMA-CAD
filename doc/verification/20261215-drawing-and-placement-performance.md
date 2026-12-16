# Linked drawing views and component placement

## Measurement setup

Windows Release and Qt on an isolated desktop. The disposable fixture from
[Nested Assembly interaction](20261215-nested-assembly-interaction.md)
contains 1,570,767 displayed triangles before insertion. These are sample
elapsed times, including UI work. Some builds and correctness checks overlapped.
The fixture and user documents are outside this repository's test sources.

## Drawing

Run the desktop executable with `--verify-startup`, set
`ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE` to the copied root, and enable
`ZIMA_VERIFY_DRAWING_ASSEMBLY_VIEWS`. This opens a temporary A1 drawing,
places a 1/5 base view, projects to the right, changes edge visibility,
exercises Undo and Redo, creates a third projection below, saves and reloads.
The base assembly is already open for placement. Reopen uses disk sources in
an isolated workspace. The reopen measurement covers native document loading
and reconstruction of all three views, excluding subsequent window painting.

| Operation | Baseline | Linked build |
| --- | ---: | ---: |
| Insert command to first preview | 23.68 s | 9.36 s |
| Start projection | 10.43 s | 30 ms |
| First move outside the parent frame | 27.49 s | 7.65 s |
| Confirm display-only edit | 45.52 s | 20 ms |
| Save through the UI | 260.72 s | 82–98 ms |
| Saved file | 6,256,850,162 B | 78,159 B |

The linked preview and display timings above are from the first end-to-end
linked run. The later identity-checked build under concurrent compilation
took 14.43 s for the initial preview, 10.91 s for the first projection move
and 28 ms for display confirmation. Native reopen went from 54.48 s to
44.01 s with hydrated sources. Both runs verified one shared source across
all three views, matching placements and scales, triangle counts, exact
measurement records, edge reference identities, projected points, depths,
thread and tangent flags and silhouettes. Camera-specific profiles and
projections remain a substantial cost. The UI shows progress during work.

## Native drawing data

The outer drawing format stays at 22. The C++ payload accepts versions 14,
15 and 16. Opening a document does not rewrite it. Older executables cannot
open the two new payload versions.

- Version 16 links ordinary interactive views to a native Part or Assembly
  when the source file has the expected document identity. It stores the
  authored source path and ID, camera, scale, placement, view settings,
  annotations, dimensions and their geometric identities. A linked view
  stores no duplicate viewer packet, projected arrays or measurement table.
  Views in the same file can still use embedded sources.
- Reopening resolves the current native files once per source. A missing
  root source fails the open. Replacing the source with a different document
  does not retarget a saved view. An already open drawing retains its
  published result across tab changes until an explicit update. The test
  changes a nested dimension from 20 to 35 mm with the timestamp preserved,
  checks that the open view remains at 20 mm and that reopen reads 35 mm.
- Version 15 stores embedded fallback geometry. This also applies inside
  version 16 to ineligible views, including sections, details, their parent
  views and unavailable or mismatched files at save time. Embedding the
  parent keeps its geometry consistent with the detail when an unsaved
  source edit differs from the native file on disk. Large source tables use
  independent Zstandard frames with checksums, up to 4 MiB per decoded frame
  and base64 encoding. The version 15 intermediate fixture took 16.11 s
  and 164,476,372 B to save and 126.81 s to load. A damaged block is rejected.
  The corresponding uncompressed intermediate fixture was 1,500,553,326 B.
- The model document formats are unchanged. No library or project conversion
  runs. The linked file needs its source documents for reopening. No auxiliary
  cache is required.

## Placement

Use the insertion gates in the nested interaction record and enable
`ZIMA_VERIFY_INSERT_DRAG`. Start with the same already-open figure Part
(16,112 triangles). Move the origin in successive one-millimetre steps in the
immediate owner's frame and return it to its original placement. Then enter
three plane reference pairs and confirm. Each measured command includes an
event flush and a presented frame. The twelve-step measurement additionally
requests presentation after every sample.

| Phase | Top level | Active subassembly |
| --- | ---: | ---: |
| Insert to staged display | 2,571 ms | 2,849 ms |
| First drag sample | 174 ms | 208 ms |
| Next twelve samples together | 782 ms | 850 ms |
| First target reference | 418 ms | 461 ms |
| OK | 536 ms | 1,693 ms |

The drag samples issued zero full scene publications and zero full mesh
uploads. A separate fresh-scene check verified reference ownership, supports
and metadata with a maximum coordinate difference of 1.25e-18 mm. The
shading comparison covered 1,586,879 triangles. First display and final
nested confirmation still take seconds.

## Other checks and limits

Whole Sketch hover and confirmation exercise all four corner markers,
Tree selection, double-click inspection and unchanged document state.
The fixture did not offer an isolated point for a separate hover check.
Extrusion and Revolution returned from the Sketcher without a scrollbar in
a 1,420-pixel main window. At 900 pixels the taller form needed 12 pixels of
scrolling. These changes concern presentation and dialog sizing. No Sketcher
constraint solver was modified or exhaustively retested. The imported-face
test covers the shared editable import representation. It does not cover
each importer individually. Linux and interactive use on a physical monitor
remain unverified.

## Regression coverage

The first Windows runs exposed a parent/detail mismatch with an unsaved
Part and a dimension clearance change on reopening a linked source.
The first fix keeps detail families embedded together. The second saves
the signed external clearance in sheet millimetres and restores it using
the same calculation as manual regeneration. Parallel dimensions share
a projected extent calculation per direction. The Part and nested Assembly
UI checks resize the source three times, move the dimension, run Undo and
Redo, reopen before saving the changed Part, then reopen again after saving
it. Both cases check the actual disk size and the paper offset to 1e-8 mm.

Two test setup issues also surfaced. The insertion check assumed isometric
geometry while inheriting a user's front-view preference. It now applies
the tested defaults locally. The handedness check sampled the first camera
during its transition on a busy desktop. It now waits for completion with
a timeout and retains the original geometric tolerance. Both tests passed
on rerun, including the seven standard camera orientations.

The 34-test Windows rerun passed, including the drawing, clearance,
source picker, section, workspace, relocation, PDF, DXF and localization
checks. The final sequential run on the large fixture saved 78,159 bytes
in 84 ms and reconstructed the three views in 46.33 s.

## Parallel camera reconstruction

The loader resolves each source in one temporary workspace and drops the
workspace before launching camera calculations. It groups views by immutable
source packet identity and all nine camera coefficients. A detail retains
its own crop, scale, breaks and references while sharing uncut projected
geometry with a matching parent. Independent cameras run in bounded batches.
Only the calling thread updates view records, annotations, BOM and dimensions.

The large fixture used three workers for three distinct cameras and reopened
in 27.39 s compared with 46.33 s sequentially. Peak process working set
during the complete test was 22,233,284,608 bytes compared with 23,898,513,408
bytes observed in the sequential run. This process held an open assembly
and the drawing during verification. The file stayed at 78,159 bytes.
The new tests check shared projected arrays for the same camera at different
scales, separate arrays for different directions, and shared arrays between
an embedded parent and its detail.

## Shared face metadata and interactive depth

A reference picked for a balloon remains a curve contact. Visibility still
uses the depth of the solid geometry, including for a visible-edges-only
view. Retaining those depths prevents a concealed edge from being offered
or drawn as a visible stroke. A drawing does not store a second triangle
array for a linked view.

In memory, the depth-sorted projection aliases records in the immutable
face table. Flat input groups only adjacent, fully equivalent face records.
Profile lookup visits repeated instances of the same record once per run.
Trimming and visibility continue to consider every triangle. The reference
test covers both input layouts, equal identities with distinct measured
areas, detachment on source edits, sorting and lifetime after release of
the source mesh. The large fixture comparison additionally checks every
projected triangle's reference, position, depth, vertex depths and light.

The first run gave 7.82 s for the initial preview, 19 ms to begin projection,
5.98 s and 5.81 s to prepare the next two directions, 29 ms to confirm the
edge style, 92 ms to save and 30.47 s to reopen. The peak process working
set was 19,543,089,152 bytes. The three interactive depth calculations
completed 0.30–0.34 s after profile preparation and overlapped edge work.
Source loading, profiles and edges still dominate. These samples include
different levels of concurrent load and do not establish an additional
reopen speedup from this last memory change.

A repeat under concurrent test and compiler load took 8.51 s for the
first preview, 31 ms for edge confirmation, 87 ms for save, and 33.43 s
to reopen. The peak process working set was 19,536,986,112 bytes.
Both runs verified all three views after loading the 78,159-byte drawing.
The dedicated measurement picking and dimension tests passed after linking
their native drawing loaders to the workspace library.

## Reusing projection inputs and resolving authored dimensions (2026-12-16)

The root Assembly now supplies its envelope, local annotation frames and
dimensions from the same scene used to prepare the drawing. The annotation
reader still handles nested occurrences individually. An immutable source
packet owns the face, boundary and adjacency lookups shared by its cameras.
Each camera still calculates its own depth, silhouettes and contacts. Opening
a linked drawing can overlap release of the temporary source workspace with
projection after all source metadata has been captured.

The Windows comparison used the same three directions with the 3D assembly
already open for insertion. Each placement measurement includes event
processing and painting. Native reopen includes resolving sources and
reconstructing geometry and references. It excludes the first GUI paint
and was run with normal OS caching. The copied assembly had 234 Parts and
41 Assemblies. Individual results vary with machine load.

| Operation | Before this round | Shared projection inputs |
| --- | ---: | ---: |
| Initial base preview | 8.06 s | 6.75 s |
| Place base view | 6.00 s | 3.32 s |
| Start projection command | 18 / 25 ms | 23 / 25 ms |
| First preview outside parent frame | 6.18 / 5.75 s | 2.67 / 2.39 s |
| Place each projection | 2.03 / 2.12 s | 1.12 / 1.26 s |
| Confirm edge visibility change | 49 ms | 24 ms |
| Save three views | 76 ms | 78 ms |
| Reopen 78,159 bytes and resolve native data | 28.41 s | 20.32 s |

Six more pointer moves along each prepared direction, including repaints,
took 84 and 74 ms total. Peak process working set in this run was
19,324,059,648 bytes. A separate comparison opened the earlier linked file
and calculated each camera independently without shared lookups. All
three projections matched in edge records, triangle references and
coordinates, depth, lighting, points and measuring curves. That comparison
excluded thread labels supplied by the separate annotation stage.
The nested source test also changes geometry without changing the file
timestamp and checks inherited breaks before and after the edit.

### Dimension reference checks

Resolution now projects the referenced curves once per evaluation. It
includes both intersection inputs, parallel and symmetry supports, opposite
cylinder sides and parent axes for axis crosses. Picking still considers
the full ordered candidate set. The stored reference includes its owner,
semantic identity and occurrence. An occluded original is available for
evaluation even when no corresponding stroke is shown. No permanent
reference or file format changes were needed for this optimization.

The single-dimension benchmark selected the first two straight source curves
with a horizontal span above 5 mm per camera. It checked the measured value
against the absolute dot product of the source endpoint difference and
the horizontal camera vector to 1e-8 mm. With 195,106 to 204,907 measuring
curves per view, the six evaluations took 828–1,039 ms each before filtering
and 16.8–18.7 ms after filtering. This measures evaluation alone, excluding
painting and picking.

- The original-edge test hides occurrence A while an identical occurrence B
  remains visible. A changes from 20 to 35 mm. The dimension follows A,
  hides temporarily inside a break, then stays repairable at 35 mm if A
  actually disappears. It never jumps to B.
- The 432 cylinder cases include changing from side to exactly axial and
  back. While the side is undefined the diameter keeps its last valid
  value. On return it follows the changed radius and the same side and
  occurrence even with all display strokes removed. These checks cover
  cylindrical contours, not arbitrary surface attachments.

### Inserting the same base direction again

After the three-view save and separate native reopen check, the UI test
inserts a fourth independent base view on the original sheet. The draft
can reuse ordinary unclipped geometry for exactly the same published
packet and camera. Confirmation validates the live document generations
and captured native dependencies before accepting the prepared source.
A new view retains its own identity and placement.

The preceding code took 7.29 s to preview and 38.52 s to place the fourth
view, including 22.77 s preparing the source again. The new run took
0.51 s and 1.95 s respectively. The test checks that the new view shares
both projected arrays with the original. Different concurrent build and
test loads affect these samples. In the new run the two previously unseen
directions took 2.96 and 3.26 s to preview, with six further moves taking
82 ms per batch. Saving took 96 ms and native reopening took 25.44 s.
This reuse applies to an available validated session. A new source or
a session without that retained preparation can still require a full load.

## Follow-up on 2026-12-16 (Windows x64)

The test drawing linked to a copy of the large assembly has three views.
One camera projects 1,570,767 triangles. Tests ran locally under varying
concurrent build and test loads. These are individual samples.

- The visible-only measurement picker at (0, 0) and (0, 40) with tolerance
  20 took 170,999 and 348,308 ms before indexing and 122 and 184 ms after
  indexing. Both returned 14 hits at each location. A separate comparison
  of the full ordered hit records at the center and at an empty location
  produced identical data before and after the change. The spatial index
  narrows depth checks. The original triangle tests still decide visibility.
  Prepared curve lookups use the identity of the immutable geometry.
- With Dimension active, the Qt probe exercised wheel input, candidate
  selection, two clicks, five drags and placement. It verified one dimension
  on the intended view. Reusing the support lookup reduced the five drag
  samples from 294–389 ms each to 86–92 ms each. The final placement click
  took 384 ms. This does not cover all assembly geometries or all snap types.
- Projected placement now shows only a frame outside the parent bounds,
  as requested. The first direction change after reopening the drawing by
  itself took 8.4 ms, previously 34.6 s. Three additional moves took about
  16 ms each. The cold confirmation took 43.0 s, previously 9.4 s after
  the expensive preview. This defers cold work to one confirmation.
  It does not establish a comparable reduction in total cold time.
  The base-view placement path still displays geometry.
- The GUI checks cover returning into the parent, Escape, placement, history,
  the section sketch round trip, breaks and details. A section draft keeps
  its source generation when returning from the sketch without source edits.
  The assembly test inserted a copy of the figure from a native file and
  checked cancellation, confirmation, in-context activation and explicit open.
  A separate popup check covered the three bottom selectors, including
  80 sources and dismissal without a document edit.

No new UI strings or native format changes were needed for this follow-up.
Linux was not exercised in this run.

The Windows selection of 64 CTest checks passed in 428 s. It covered
native commands and GUI paths including sections, drawing dimensions,
projection, selection, details, breaks, symbols, text, sheet controls,
PDF and DXF. This is a regression sample, not exhaustive manual coverage.
