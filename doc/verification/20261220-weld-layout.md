# Weld symbol and Assembly layout verification, 2026-12-20

Windows Release with the shared C++ implementation. The additions generate
ordinary Sketch entities and an optional drawing indication. No change was
made to a dimension equation, constraint solver, shared placement or file
format. No automatic sheet contact or strength calculation is implied.

## Reproducible checks

* `zima_cpp_symbol_integration` checks the issued welding family and the new
  interface variant, including the circle, line layout and text fields.
  Generate rows at 0, 90, −135 and 180 degrees. Compare every centre and
  endpoint with its analytical position after a native Sketch round trip.
  Reject invalid counts, non-positive sizes and overlapping rows.
* For spots, drive radius and diameter repeatedly. Move a free centre
  under a reference dimension, lock both centre coordinates and size, check
  that an attempted drag cannot escape and that a duplicate size does not
  change the serialized Sketch. Edit centre spacing three times in both
  selection orders using distance and nonzero X and Y projections.
* For segments, edit the length and nonzero X and Y projections three times.
  Check the adjacent segment. Move either endpoint repeatedly under a reference
  dimension and compare the reported distance to the actual endpoint distance.
* `zima_cpp_symbol_ui_contract` switches all seven languages, including the
  layout checkboxes and labels. It checks the arrow/other-side options, the
  all-around toggle and the single-line spot indication. Verify drawing
  insertion, invalid input, Undo/Redo, native reopening and PDF/DXF output.
  The DXF check reimports the combined sheet and counts vector entities.
* In an Assembly Sketch, create three 5.5 mm spots at 30 mm pitch and four
  10 mm segments at 20 mm pitch. Check transient preview, cancellation of
  spot insertion, invalid pitch, recovery after correction, model scale,
  independent point IDs, mouse dragging a centre and a segment endpoint,
  Undo/Redo, parent Sketch confirmation and native save/reopen. Verify that
  no duplicate annotation or new component appeared.

## Portable example check

Use two rectangular 65 × 100 × 1.5 mm Parts with 25 mm overlap. Assemble
them on opposite sides of the XY plane at identity placement. The spot
centres are (10,15), (10,45), (10,75) in mm. The segment starts are at
x = 25 and y = 15, 35, 55, 75. Each segment points in positive Y.

A fresh extraction retained relative paths. Reopen, regenerate and verify
9750 mm³ for each Part. Reopen the Sketch and edit the four dimensions on a
copy with the public commands. Check each after Undo, Redo and save. Diameter
5.5 → 6, centre pitch 30 → 28, segment length 10 → 9 and start pitch 20 → 22
were retained. Both Part files remained byte-identical. Dimensions belong
to the selected entities. They do not drive a persistent pattern.

## Limits

The existing solver and native editing paths are reused. The new tests do
not exhaust external supports, trimming, every angular or fully constrained
line configuration, every mouse selection order or every export device.
The example is a placement and dimensioning check only. No Linux build,
physical joint qualification, automatic attachment, 3D bead or FEM connector
is covered here.
