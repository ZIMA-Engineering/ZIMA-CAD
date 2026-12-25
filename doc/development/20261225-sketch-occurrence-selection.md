# Sketch visibility and selection in an active Part occurrence

## What changed

The Sketcher and the model View now retain the occurrence path when the
Tree confirms a Sketch dimension or constraint. The same Sketch ID can
appear in several occurrences. An empty path identifies the standalone
document and cannot identify the active copy in an Assembly.

Opening Properties keeps the rollback boundary immediately before the
edited Sketch. A standalone Sketch uses its draft in the rollback scene.
A Sketch authored through Feature Properties uses the transient preview
so the reusable input stays independent of the draft. Closing Properties
restores the downstream geometry.

## Windows verification

The interactive fixture was a copy of an Assembly and its source Part.
The first Sketch had a 2000 mm square outline, two internal segments and
eight points. The next feature extruded four points into straight curves.
Each row below passed with the Part active in its Assembly and with the
same Part opened independently, except where a row names a single context.

| Action | Observed result |
| --- | --- |
| Select the whole Part in the Assembly Tree | The visible Sketch, four trajectories and their endpoints all showed the selection color. The datum planes retained their own color. |
| Open the first Sketch's Properties and return from Sketcher | All six segments were visible. The later trajectories were absent during rollback and returned on close. |
| Click each horizontal and vertical dimension label | The View retained the selected dimension and the Tree selected its matching row. Double-click opened the value editor. |
| Edit Y to 2100 and 2200 mm, then undo, redo and undo twice | Height followed 2100, 2200, 2100, 2200, 2100 and 2000 mm. Width stayed at 2000 mm. |
| Edit X to 2150 and 2250 mm and repeat the history operations | The width followed 2150, 2250, 2150, 2250, 2150 and 2000 mm. Height stayed at 2000 mm. |
| Drag each label grip twice | Both Y moves measured 47.17 logical pixels and both X moves measured 42.72 logical pixels. The eight points retained their 2000 by 2000 mm bounds. |

The automated skeleton fixture exercises a translated Part, both Sketch
representations, unchanged OK and Cancel, and single-click selection and
double-click inspection of the extrusion. It checks document state and
the number of Body calculations. A separate framebuffer test covers a
wire-only occurrence with no face to use as a selection anchor.

The native Sketcher, dimension command, contour drag, mirror center drag,
trim contact and relation command tests passed. The external constraint
GUI suite reported 37 successful scenarios, including save, reopen and
history checks. Two optional scenarios require a separate form fixture
and were skipped. All 48 Sketch, Flat, Holes and Bend return-frame cases
passed. These checks cover
selection and presentation changes. The interactive copy exercise did
not repeat the full matrix of locked, reference, angular, radial and
external dimensions, all constraint states or support orders in a nested
Assembly. It did not save changes to the production documents. Linux
was not tested.

## Standalone and active-occurrence comparison on Windows

A follow-up check used a private copy of the same single-component Assembly.
The two contexts share the Part command handlers. The Assembly View also
resolves the active occurrence path, places the Part's annotations and
preview in the top-level scene, and retains the other components as context.
A Skeleton may supply references to other documents. The dependency
validator prevents it from depending on a different document.

The following medians are from a hidden Qt window with identical viewport
sizes. Each context had two runs of six passes. The first pass of each run
was excluded, leaving ten samples per context. The timing includes dispatch,
processing queued UI events and repaint requests. It excludes file opening,
activation, user input delays and monitor presentation.

| Operation | Standalone Part | Active Skeleton in Assembly |
| --- | ---: | ---: |
| Open Sketch Properties | 96.8 ms | 98.9 ms |
| Enter Sketcher | 52.3 ms | 54.3 ms |
| Return to Properties | 113.1 ms | 107.8 ms |
| Close Sketch Properties | 27.9 ms | 30.8 ms |
| Complete Sketch sequence | 291.1 ms | 292.6 ms |
| Open and close point extrusion Properties | 147.0 ms | 149.9 ms |

Neither sequence calculated a Body. The Sketcher exposed the same 82
visible action buttons and enabled states in both contexts. With the Body
active, Modeling, Surfaces, Sheet Metal and Mechanics differed in the
return-to-Assembly action and Body measurement. The latter requires the
active document to be the displayed document. With the Body deactivated,
the standalone Part exposes the Body list tools. The in-context toolbar
still offers several modeling shortcuts. This check did not change those
separate command policies.

A second probe invoked 27 Modeling actions three times per context. It
opened and cancelled 25 dialogs in both contexts, including the six
basic feature commands, sweeps, projection, wrapping, loft, holes, mirror
and pattern. Shell and shaft thread showed no dialog on this wire-only
input in either context. All 162 invocations restored the displayed edge
count and recorded zero Body calculations. Across the 25 dialogs, the
median of the individual open-and-cancel medians was 115 ms standalone
and 128 ms in context. This probe did not commit new features, test every
parameter or measure a large Assembly.

## Body commands in the active Part

A subsequent Windows check used a 10 × 8 × 6 mm block, first alone and then in two grounded occurrences of the same Part. One occurrence was translated by (80, 50, 10) mm and rotated 90 degrees about Z. Measurement of the active Body returned 480 mm³. Its preview and saved centroid followed the active occurrence with the other occurrence still visible. The test exercised Cancel, explicit Save, reopening the inspector, selection in the Tree, Undo and Redo. Inspection left the Body calculation counter unchanged.

Deactivation now returns to the Part's Body list in either context. The check compared the available creation, copy, scale, mirror, pattern and Boolean actions for one Body, opened and cancelled Body creation, measured the whole Part and reactivated the Body. It did not commit every Body-list command. The mixed-unit measurement test also covers a deferred mass value during material assignment. A direct physical quantity assignment keeps its expression when the document unit changes, while its stored numeric output still converts.

The separate nested Sketch return check passed. The longer nested Sketch drag test stopped at the assertion checking the saved point displacement, active occurrence and passive geometry. An earlier Windows executable reproduced the failure. No Sketcher solver or manipulation changes were made in this follow-up.

## Other checks

Four separate Windows GUI checks remained unsuccessful. The compact
Assembly window grew to 906 by 600 when the test requested 800 by 600.
The camera entry test reported six successful cases and then could not locate the
face-attached Sketch action. The new driving dimension test failed its
automatic editor focus and selection check. The rotated Body grip test
stopped at its Origin assertion before testing grip movement. Earlier
local executables reproduced these failures. The copy exercise above
checks double-click editing of existing dimensions, which is independent
of automatic focus for newly created dimensions.
