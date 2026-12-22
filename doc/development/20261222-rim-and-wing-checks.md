# Rim references, sharp trailing edges and spline contacts

Windows Release checks on 2026-12-22. See the [tab definition](20261221-transition-tab.md)
and [flow example](20261221-airfoil-flow.md).

## Sheet metal

Part 71 / payload 94 adds the optional selected rim to the tab. A legacy
end-based tab keeps its original location until the user picks a rim. The
measurement uses the current picked arc, its endpoints and its measured
length. A missing or ambiguous match is a repair case. The view selection
does not determine the reference by screen coordinates.

The two tab tests cover the end frames, shortened and ambiguous intervals,
reference loss, replacement, angular patterns in both directions, invalid
placements, native save and reopen, history traversal and unfolding.
BRepCheck and solid counts check that the pattern adds material to the
source sheet. The UI test picks off-centre, inspects, replaces, clears,
cancels, saves, and patterns the tab. All 18 sheet branch checks in the
focused run passed. The wider skeleton run predated direct rim binding.
A historical Part 70 tab regenerated with unchanged volume within 1e-12
in model units cubed. Both Part and Skeleton templates in both unit systems,
four FORM Parts and both clip Parts were refreshed. The v9 compatibility
fixtures remain immutable.

## Sharp closing edge

The saved and recomputed 8 m wing each gave one valid solid. The two
straight trailing edges meet at the centre. Sampling 10,001 stations per
half gave a maximum departure below 1e-10 mm. The previous presentation
classified the sharp closure as a parameter seam and blended opposite
normal fans. The new edge classification uses the end tangents. The
viewer checks the fans even on one authored face. Tests check both halves,
normal signs and the existing viewer contract. A local copy of an earlier
calculated model may need explicit regeneration to refresh edge identities.

The Part section test clicks two pixels across and one pixel above the
projected tip and checks the stored point reference, exact coordinates,
undo, redo and cancellation. Implicit snapping is limited to named vertices
in the active standalone Part section plane within 1e-6 model units.
It does not project an arbitrary vertex into the plane.

## Sketcher matrix

The rounded tangent test includes 84 spline/circle combinations. Both
selection orders and reflected geometry cover both endpoints and two
simultaneous contacts on the same circle. Cases use control splines and
interpolating splines with automatic or explicit tangent handles, native
fixed-centre circles with radius and diameter edits (including locked and
reference states), and read-only external support. Checks include successive
size and coordinate changes, repeated permitted and blocked drags, contact
identity, independent derivative/radius orthogonality, serialization,
removing tangency while retaining incidence and a native trimming case.
The UI test exercises mouse selection, both orders and reopening. The
operation expects an unambiguous end point already incident on the circle.
Free-centre variants, all possible combinations of dimensions, arbitrary
interior contact and every kind of external import have not been verified.

The final 10-test Windows run passed in 278.20 s including translation,
viewer, rounded tangent, airfoil, section, metric template, spline GUI,
both tab tests and the combined tab/block UI test. Earlier stale viewer
and translation test failures were resolved and rerun. No Linux, macOS or
physical GPU screenshot comparison was performed.
