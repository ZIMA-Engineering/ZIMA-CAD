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
