# Angular corner FORM and routing port checks

Windows x64, MSVC Release, OCCT 8.0.1. Linux has not been run.

## CornerGusset90

The revised factory Part is the only library entry changed. The previous solid
cutter and outward shell were loaded as a control. The preparation tool compares
the 90° cutter volume before saving and verifies the four original Body IDs
on reload. No embedded user copies are converted. The existing factory preview
test checks both selection and dimension inspection against Properties. Exact
opposed datum limits retain their original operand edge identifiers.

For a 1 mm sheet with a 1 mm inside radius, the 60° and 120° tests check the
tangent intersection, opposite half-angle plane rotations, independent solid
Cut, wall thickness, bend trim and Fuse, then the prescribed transition
radii. They compare the unrounded bodies in both directions. They also
exercise unchanged confirmation, Undo/Redo, Unbend, Bend Back, two successive
angle changes through 90° and native round trips. The edge finishing step
can still fail for shallow bends. At 45°, inside radii of 3 and 5 mm passed,
while 1 and 2 mm failed. At 30°, radii of 1, 2, 3, 5, 7, 10, 15 and 20 mm
failed. No reduced-radius fallback was used. These are sample cases, not a
general manufacturability limit.

A 60° native Part passed the corner GUI workflow. Editing a driving
section dimension needs an updated solid cutter volume. The test exercises
that edit, station edits, replacement, picking the two actual stock faces,
creation, native persistence and history. The second surface test uses the
component of its normal perpendicular to the first face normal.

## Relations and connection geometry

The component input test uses an 8 mm flange, a central 6 mm radius bore and
a 2 mm radius hole offset by 12 mm. It verifies the clocking direction, free
roll, an explicit axis, rejection of a tilted axis, a degenerate clocking
reference, missing geometry, malformed declarations, duplicate names and
invalid occurrence scope. One copy remains at the origin. After a 90° rotation
about X and translation by (55, 20, 5) mm the other seat centre must be
(55, 12, 5) mm with normal (0, -1, 0) and clocking (1, 0, 0).
The test re-reads both native formats and checks the frame after regeneration
and Assembly reopen. Both relation edits are covered by Undo/Redo.

The routing port UI test selects planar and cylindrical faces by mouse in
both document types, exercises inspection, resizes the panel, edits the name
while preserving the references and checks that Cancel leaves no declaration.
The translation contract checks all seven current catalogs, including the
icon buttons' accessible names and tooltips.

The millimetre start-template workflow, relation templates, existing sheet
FORM definitions, sheet FORM commands and ordinary FORM GUI also passed.

These declarations are inputs for future routing. They do not generate
members, divide stock, change component placement or create mates.
