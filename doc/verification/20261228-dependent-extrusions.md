# Reflecting dependent extrusion profiles, 2026-12-28

A direct edit in the shared profile commit path can reverse an existing
one-sided solid extrusion. Its Sketch frame must remain unchanged.
The ordinary placement solver recomputes the settled frames of dependent
features. For a unit normal `n` to the parent's Sketch, the reflected
vector is `v - 2 n (n · v)`. Compare that result for each old child axis
with the positive and negative settled axis to a tolerance of 1e-10.
Only a signed axis mapping with determinant -1 qualifies. Check the origin
separately, allowing travel along the parent normal by the change in depth,
with a 1e-7 mm positional tolerance.

The edit changes the remaining local Sketch signs and the child's extrusion
direction as required. Signed X/Y dimensions and their layout positions
follow the same basis change. A deeper descendant sees the recalculated
parent before its own mapping. Siblings can share a calculation. The change
lives in the original edit transaction. No new history entry, reference
type, native format or shared placement behavior is required.

## Boundaries

The entry condition is a change in the parent's side reversal flag in
`workspace::commit_profile`. A same-direction length edit retains normal
regeneration. Both features must be active one-sided blind solid extrusions
using internal profiles without draft or profile offset. Children must belong
to the same Body and use resolved, unoffset references exclusively within
the affected branch. External, mixed and ambiguous references, offsets,
special solution branches and direction locks are excluded. Local coordinate
changes include points, segments, circles, circular arcs, ellipses, elliptical
arcs, polynomial and rational B-splines and interpolated curves. Circular
arcs exchange their endpoint roles when handedness changes. Ellipses keep
their parameter interval and reverse their local minor direction. Preserve
the original point IDs, knots, weights, trim supports and outgoing handles.
Signed coordinates, normal-side choices and orientation angles follow the
new basis. Keep authored limits. An out-of-range value, an expression-driven
dimension, a circular offset crossing its parameter seam, a linked external
profile or a drawing template prevents automatic reflection.
Unsupported cases retain the ordinary regeneration behavior. Reversal through
a relation assignment is outside this path.

A locally projected line from an exact planar face on the same affected branch is eligible when it resolves in the settled frame. Recompute the projection from its support and reflect the original native coordinates and dimension layout once. Never modify the referenced face. An already misplaced profile saved in an older build needs restoration from its last correct state.

## Verification matrix

The Windows regression uses the same direct feature edit for a cap, a side
and a cap with a projected face line. Each configuration runs once with a
rectangle and once with a curved profile. It alternates 12 → 17 → 12 → 17 mm
while reversing the extrusion on every edit. Each intermediate state is
checked after Undo and Redo, and the final one after native save, reopen and
regeneration.

| Case | Independent checks |
| --- | --- |
| All six fixtures | World positions of persisted points and swept ends, signed X/Y dimensions, attachment identity and selected side, successful calculation |
| Curved fixtures | Five positions on each arc, ellipse, elliptical arc and B-spline, taking endpoint order into account, within 1e-7 mm of the reflected original |
| Editable profile details | Locked driving arc radius, driving major and reference minor ellipse radii, ellipse rotation, line angle, tangent circle diameter, point-to-line distance, corner identity, explicit interpolation handle and rotated text contours |
| Derived curves | Re-evaluate the equation against the stored poles and refresh the trimmed offset from its original source. Compare three positions of the refreshed offset. |
| Projected face | Stable document, feature, face and reference IDs and point incidence on the resolved support |

The GUI reversal and Sketcher manipulation tests are separate from this
matrix. The matrix does not cover every dimension selection order, contact
branch, fully constrained drag, annotation, imported block or image. It
does not exercise all combinations of these cases through the GUI.

## Evidence

- Additional Windows checks exercised native tangency, offset tangency on
  circular and noncircular supports and Undo after deleting an offset. An
  older UI test looked for Construction Properties after finishing a Sketch.
  It never confirmed Sketch Properties. With the test corrected on main, the
  Windows run confirmed the restored 3 mm offset after saving and reopening.
  This changes only the test driver after the 2026122801 application snapshot.
- The Qt offscreen plugin failed to pick an endpoint in the spline tangency
  fixture. The Windows platform plugin passed endpoint picking, repeated
  dragging, tangency, closure, Undo/Redo and reopen for both spline types.
  Offscreen picking is still unverified.

- A three-extrusion sample with a projected face line failed the cap check before this fix. After reversal, save and reopen on a copy, independent OCCT subtraction of the two corresponding solid pairs against reflected originals left zero volume in both directions. Pairwise checks avoided compound contact warnings. The largest analytical bound error was below 7e-11 mm. The new regression also checks the projected reference after Undo and Redo.

- `zima_cpp_feature_direction_command_tests` creates a 20 × 16 × 12 mm
  parent with an asymmetric 3 × 2 × 4 mm child. One case references the
  cap. The other references two side planes and uses the cap for position.
  Alternating between opposite sides at 17 and 12 mm checks eight world
  corners, signed dimensions, exact reference identity, calculation errors,
  Undo, Redo, save/reopen and explicit regeneration.
- A separate two-extrusion Part was tested on a copy. The previous behavior
  reduced two solids to one. The new result preserved two solids and the
  five placement references. Independent OCCT checks reflected the original
  STEP solids and subtracted each corresponding pair in both directions.
  Both subtractions returned zero residual solids without warnings for each
  pair, also after reopening. The maximum difference of analytical bounds
  was below 8e-11 mm. A compound comparison produced warnings at the shared
  boundary, so individual solid comparisons are the reported check.
- The Windows unit-entry and side-reversal GUI contracts passed. The latter
  drives the actual mouse handle through zero on a separate Feature fixture
  and checks repeated swaps, locks, Cancel, OK, Undo/Redo and native reopen.
- The two-extrusion sample was edited through commands. The original model
  and library were left untouched. Mouse dragging on that sample, nested
  generations, different selected contact sides, angled supports, external
  references, cuts, driven parameter variants, complex Sketch constraints,
  mixed attachment types and Linux require separate verification. No change
  to Sketcher dragging or constraint solving is claimed.
