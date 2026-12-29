# Surface continuity in ZIMA-CAD

## Current boundary

[Fillet](EDGE_TREATMENT_COMMANDS.md) works on a shared edge, including a
feasible edge of a sewn shell. The OCCT path accepts a linear radius law
with an explicit start vertex. The constant-radius ZIMA path also trims and rounds
the shared straight edge of a pair of sewn planar faces. The circular section gives G1.
The same Fillet command offers symmetric G2, G3 and G4 polynomial sections
on a sewn planar pair or along one straight shared edge between planar
walls of a solid. The solid operation requires two full contact rails.
They use a specified midpoint radius and compute the required setback.
Independent setbacks and unequal orders remain design targets.

[General Surface and Fill Surface](NETWORK_SURFACE.md) already have different
jobs. Fill Surface can constrain individual boundaries to G0, G1 or G2 on
explicit supporting faces. Sewing joins actual boundaries. Continue to
bridge disconnected faces with the existing surface tools. Do not infer a
fillet across a gap or add material to an open shell.

## Extend existing commands

| Command | Proposed change | Initial acceptance case |
| --- | --- | --- |
| Fillet, ZIMA | Separate the law along the edge from the shape across the edge. Keep the circular G1 mode and its radius. Offer a smooth section with independent setbacks and contact orders on each support. | Two planes sharing a straight edge. Trim both faces to the contact rails and keep the open shell open. |
| Variable Fillet | Key end and internal values to the authored vertices. Measure the law along the ordered path by arc length. Honor the chosen R1 end through reversal and splitting. | A chain of unequal lengths. A changed node affects the intended intervals only. |
| 3D Curve | Add endpoint conditions on a reference curve and a curvature comb. Keep tangent direction, parameter speed and physical curvature distinct. | A free curve approaching a straight line and a circle, both traversal directions. |
| General Surface and Fill Surface | Reuse the supported boundary and its side. Extend the constraint solver and the independent checker together. | Two opposite constrained rails first. Check corner compatibility before a multi-sided fill. |
| Loft and Sweep | Consume the same section law and end conditions. Prevent flips through inflections by transporting the frame from a stable initial direction. | A changing section through a straight and a curved region with rotated profiles. |
| Trim, Intersection and Sewing | Preserve support ancestry, parameter curves and side through cuts. Recheck the resulting trimmed seam. | A partially trimmed seam with an extra split vertex. |

## New controls

- **View → Zebra stripes** is a transient reflection display. Rotate a shaded
  model and watch the bands across both rails. It uses the viewer normals
  and has no effect on calculation, colors in the document or Undo.
  Faceting, stripe direction and zoom can all obscure defects.
- **View → Inspect continuity** measures one selected edge shared by two
  faces of the active Body. Select another edge in the same field to
  replace the measurement. The eye controls the wire highlight. Closing
  the inspector leaves the history and calculated geometry unchanged.
  Each row gives the largest sampled difference and its position as a
  fraction of the edge parameter interval. Sampling includes both ends
  and 31 equally spaced interior parameters. Spacing in arc length can
  vary. A singular station or an unavailable support prevents a report.

  The inspector uses the calculated B-Rep and both face parameter curves.
  G0 checks the two traces against each other and the edge. G1 measures
  the acute angle between tangent planes. In the normal section transverse
  to the edge, G2 compares signed curvature with consistent normal orientation.
  G3 and G4 compare the first and second derivatives of that curvature
  with respect to section arc length. Interpret lower orders first. Peaks
  between samples, one-sided limits at knots and derivatives outside this
  section require further checks. These samples cannot certify a contact
  order over the entire seam.
- **Match boundary** should adjust the available control rows of an editable
  surface against a read-only reference, preserving its opposite boundary
  when possible. Reject incompatible locks. Expose a curvature comb as an
  inspection overlay shared with curves. A separate command for each order
  would duplicate the selection and ownership rules.

## Native straight-edge construction

Let A and B be transverse setback vectors from the intersection of two
distinct planes. Let E be a nonzero span along their common straight edge.
For orders p and q in 1 through 4 use a degree p+q Bézier section. Walk p
equal steps from A to zero and q equal steps from zero to B. Store zero
once. The resulting exact strip is

    S(u,v) = origin + Bezier(u) + v E

The first p+1 and last q+1 poles are equally spaced in their respective
planes. Endpoint derivatives of order two through p or q vanish. The first
derivatives have magnitude (p+q)|A|/p and (p+q)|B|/q. Mixed derivatives
vanish along the entire strip. A regular affine parameterization of each
plane therefore matches the requested derivatives along the rail. The
first derivative is a convex combination of two non-collinear steps, so
the section cannot stall. Reversing the supports and their orders reverses
the poles exactly.

A circular section has nonzero curvature where it meets a plane. Requiring
G2 there changes the shape. A polynomial section with p=q=1 is a quadratic
Bézier, distinct from a circular arc. Neither setback is the radius of a
circle. Increasing order at fixed setbacks can increase peak curvature in
the middle. Check the minimum local radius and clearance independently.

The implementation lives in [planar_blend.hpp](../cpp/modules/kernel_api/include/zima/kernel/planar_blend.hpp).
The [native test](../cpp/tests/planar_blend_tests.cpp) differentiates the
control polygon, checks both end orders including the next nonzero normal
term, tests reversal and samples regularity for 128 angle/order combinations.
It includes a large translation and degenerate inputs. This test covers a
strip before trimming. It does not establish G4 on curved supports.

### Setting the middle curvature

Write p for the common contact order, s for the length of each setback
vector, and h for half the angle between them. The 2p first differences
are −A/p followed by B/p, each repeated p times. At parameter 1/2 the
derivative is B−A. The only nonzero second difference is (A+B)/p. At
the middle the second derivative is 2k(A+B), where

    k = (2p−1) binom(2p−2, p−1) / 4^(p−1)

Here A+B and B−A are perpendicular. The velocity magnitude is 2s sin h.
The acceleration magnitude is 4ks cos h. Therefore the middle radius R
requires s = R k cos h / sin² h. The preview and the kernel use the same
scale and poles. The preview samples the section for display. The adapter
builds the exact extrusion and trims the source B-reps.

## Acceptance for further supports

Keep the section solver independent of OCCT. For circular G1 and symmetric G2 through G4 on two planes,
the [sheet adapter](../cpp/modules/kernel_occt/src/occt_planar_edge_fillet.cpp)
builds the exact surface, trims both supports, checks the removed areas,
sews and validates the result and publishes ancestry in the ordinary
modeling transaction. The [boundary tests](../cpp/tests/boundary_surface_tests.cpp)
read the finished geometry, check rail derivatives at both ends and the
center, and recover the middle radius from the first two derivatives.
On solids a bounded tensor-product surface preserves the same poles and
the exact extrusion direction. The result must retain both full-length
contacts on adjacent planes. The [solid tests](../cpp/tests/brep_edge_tests.cpp)
check each specified order and the first nonzero normal derivative,
the midpoint radius, the signed volume and self-intersection status for
external and reentrant edges. This scope excludes curved supports, gaps,
explicit end treatments and multi-edge corners.
Inspect derivatives of the resulting faces in a shared tangent coordinate
system with consistent normal orientation. On general surfaces, compare
the complete local graphs after regular reparameterization. A single section
or equal raw UV derivatives cannot certify a seam. Check both ends, knots,
trim splits and interior extrema. Distinguish sampled estimates from bounded
results. Never substitute a lower order silently.

Before adding a saved mode, test convex and concave sides, reversed edges,
acute and obtuse corners, tiny and large setbacks, short faces, invalid
corners, closed contours, missing supports, repair, regeneration, legacy
files, save/reopen and Undo/Redo. Keep the last valid frame for repair.
Measure preview, changed OK, unchanged OK and Cancel separately. The preview
uses the same analytic definition. Only explicit calculation builds topology.
