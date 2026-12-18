# Ellipse interaction and Loft verification

Windows x64, ZIMA-CAD 9 build 2026121803, OCCT 8.0.1.

## Native definitions

The Sketch still stores its original center and two semiaxis identities.
An unused axis coordinate is an internal solver point. The four exact
quadrant snaps are available independently. A real point at a free quadrant
has its own ID and a K contact. A bound axis point can participate in profile
matching. Deleting its attachment keeps the ellipse, its axis parameters
and dimensions on the curve. Earlier winding starts remain addressable in
Helical Sweep and Helical Curve. This change requires no new file version.

Contour dragging chooses the nearer semiaxis in normalized parameter space,
holds the other radius and uses the existing dimension solver. The pick
offset is taken from the start of the gesture. Each drag changes the draft,
and release commits at most one edit.

## Windows checks

- The contour suite passed 910 cases. The new cases exercise both axes,
  positive and negative sides, three orientations, repeated changes with
  no dimension, a reference dimension, an unlocked driving dimension and
  locked fully constrained geometry. Checks cover independent coordinates,
  re-solving, K tracking, releasing both snaps, native round trips and
  document Undo/Redo.
- External curve centers passed 48 ellipse radius and angle cases. The
  separate conic contact suite passed 860 cases. The Sketcher contract
  suite, including existing trim checks, passed. Actual GUI checks covered
  both contact selection orders, deleting K, repeated drags and reopen.
- Loft tests cover both profile orders, rotation, zero, one, two and four
  points, C and K contacts, two axis attachments plus two extra points,
  start changes, reversal, repeated native readback and history. Opposed
  tangents in the two-section conic case must fail without publishing a
  folded solid. For semiaxes 15 and 7 mm, radius 10 mm and height 20 mm,
  the linearly interpolated cross sections give 2100 pi cubic millimeters.
  The test compares the calculated volume to this integral.
- A separate 84-case rotation probe covered 14 angles in both orders with
  no ellipse points and zero or two circle contacts. Each produced the
  expected volume to the printed precision. Four pre-change Loft Parts
  reopened and regenerated on copies, with the original files unchanged.
- GUI verification exercised selection of the first matching point, actual
  OK and visible material in both orders with zero and four points, plus
  the two helical commands with three consecutive mouse drags.

## Scope and limitations

Only the Windows build was exercised. The checks do not exhaust combined
external constraints, shared endpoints, trimming after every drag, or
multi-section guide networks. An exploratory open-profile probe produced
surfaces for straight lines, quarter arcs and two-segment V profiles in
both orders. All three 1 mm thickness options worked for lines and arcs.
Thickening the sharp V failed in both orders for all three options.
