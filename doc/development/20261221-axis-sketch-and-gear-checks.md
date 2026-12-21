# Sheet axis, Sketch and gear placement verification

Windows Release, 2026-12-21. The focused run executed 32 CTest entries.
31 passed together. In the generic Component Properties test, an X dimension
was identified but its inline editor was not visible after a synthetic
double-click. The same test passed separately on the final executable in
25.05 s. This interaction was intermittent during development. Linux and
physical pointing devices were not tested.

## Sheet Revolution

An attached section uses the signed distance from the oriented axis to
each endpoint of its straight generator. Reversing the sign on both ends
reverses the angular parameter once. An unchanged side, a free Revolution,
or opening a saved definition requires no correction. Only an unrolled
owner hides its Sketch rotation axis. Other guides keep their visibility.

The native sheet tests cover parallel and inclined axes, both angular
directions, a same-side move and two crossings, selective and full unbend,
rollback, suppression, manual visibility and bend back. The anchors GUI
test drags both axis handles across the generator and compares the material
departure tangent after native save and reopen. It also checks Cancel,
unchanged OK and Undo/Redo. The separate inline dimension path was reviewed
but an axis crossing driven by an expression was not exercised in the GUI.

## Sketcher

The external contact GUI and symmetric rectangle GUI cases exercise both
coordinate axes, contact at the first or second corner, a 10-pixel miss
and exact alignment, preview S, persistent C and S, external straight edges,
native reopen and Undo/Redo. The native contour suite adds 384 combinations
of orientation, side, corner, segment or point pair in either order,
distance or projected distance, driving or reference, locked or unlocked.
Each allowed driving case edits the value three times. Repeated drags
must move a free point and preserve contact and symmetry. Locked reference
creation and fully constrained drags must leave serialized data untouched.
The suite reported 1,294 cases, 2,976 point drags, 2,196 dimension edits
and 146,523 checks in 2.71 s. Trim contact (32 cases), rectangle/circle
trim (288 variants), fragment, mirror-center and symmetric junction tests
also passed. These matrices overlap. They do not form the full product
of every GUI workflow, display scaling and support type.

The role GUI test covers View and Tree selection, batching and individual
role changes. It measures gaps on a selected straight stroke before
deselection. Curved entities including splines are tested for logical role
changes but do not each have a separate pixel oracle. Solver-only ellipse
points remain hidden. No Sketch or sheet text changed. The new appearance
wheel was rendered at 16 through 32 pixels in light and dark palettes.

## Assembly

The gear pair fixture instances the same native wheel twice. Two real
flank picks follow axial and plane seating. The UI checks inspection,
rejection of the opposite flank, correction, seven translations, Cancel,
confirmation, unchanged OK, Undo/Redo, save, reopen and regeneration.
The native fixture rotates the driver repeatedly, invalidates and repairs
the pitch distance and source, and moves a spatial joint three times.
Mechanism playback releases the phase constraint while retaining the shaft
and seat. The pitch transmission is still a separate mechanism definition.

Assembly envelope 61 and payload 75 introduce the gear_teeth mate. Existing
versions have no such mate. Both tracked start assemblies were rewritten
with the native tool and compared with their previous definitions.
The version 9 baseline and preceding format were checked. The pre-version-9
cross-language nested fixture (22) remains outside the native reader.
The startup template test, Assembly contract, metadata, FEM persistence,
pitch geometry, pitch coupling, motion and translation tests passed.
No release package was built.
