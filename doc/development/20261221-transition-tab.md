# Smooth transition tab on a rolled sheet

The Sheet Metal toolbar uses the shared kernel transition strip in
cpp/modules/kernel_api/include/zima/kernel/transition_tab.hpp. The icon is
resources/icons/sheet-transition-tab.svg. The feature stores its source
cylinder, axial end, edge reference, last valid arc interval, reference status,
offset, width and height in Part 71, payload 94. Width and height start at
8 mm. A preview uses the
same strip as the solid.

## Rim selection

Select a circular boundary in the View. The end cap identifies the authored
generator endpoint on either skin, including a rim whose edge key changed in
a Boolean. The neutral arc coordinates of its two vertices define the
interval. The measured curve length on the selected skin checks the interval
independently. The initial position bisects that interval regardless of the
mouse position. The initial offset is zero even on a trimmed rim. An edit
measures the offset from the current midpoint of the chosen edge. The source
edge or its unique surviving descendant must still belong to that end.
A missing or ambiguous match retains the last valid interval and reports
an unresolved reference. Pick a replacement edge to repair it.

The row names the selected end. Click the field to replace the reference,
use the eye to inspect the rim, or clear the row with the red cross to start
another pick. A whole Sheet Revolution in the Tree cannot identify an end.
Earlier Parts have no selected edge identity. Conversion keeps the stored
axial end and offset relative to the complete neutral arc. The legacy end
switch remains available until an edge is selected explicitly. Opening an
old file alone does not write the new format.

## Circular Pattern

With the owning Body active, select the tab, open Pattern, choose Circular
and select the rotation axis of the parent sheet. Set the angle and count
so each enabled inlet fits on the available material. On a partial roll
this usually requires turning off Full circle. The source counts as the
first occurrence. Pattern tabs separately from ordinary solid features.

The native Pattern transforms the formed operand. Each enabled occurrence
has its own material frame at the corresponding neutral arc station and
follows the parent's branch. The kernel checks the entire inlet against the
input solid before joining it. Unbend substitutes one rectangular blank per
occurrence and Bend Back restores the formed material. Overlap between
pattern stations, crossing the open seam and an axis that displaces the
inlet off the rim invalidate the operation.

## Geometry

The strip extends out of the axial end of an open cylinder. Its width is
symmetric about the selected station on the neutral arc. The analytic limits come
from the generating sheet. At calculation time the kernel subtracts the
upstream solid from the entire inlet face to detect a missing part of the
attachment. The strip
retains the parent material frame, thickness and neutral radius. It rejects
a width crossing either limit or spanning a half-turn or more.

For normalized axial distance t, the section curvature is
(1 - 10t³ + 15t⁴ - 6t⁵) / R. The first and second axial derivatives vanish
at both ends. For across coordinate s and signed depth d from the neutral
layer, the local transverse position is

    x = (1 + k d) sin(k s) / k
    y = d cos(k s) - 2 sin²(k s / 2) / k

The zero-curvature limit is (s, d). Inverting the map uses atan2 for the
signed station and a rationalized difference of radii for the depth.
The inverse applies to the bounded strip. Section thickness is radial.
This is not a constant surface-normal offset over the entire transition.

The kernel uses its smooth through-sections construction with 17 section
profiles, exact circular input arcs and straight terminal lines. This is a
loft approximation between stations. Section IDs and skin IDs are independent
of display sampling. The entry and exit conditions above describe the analytic
map. No tolerance certificate for the interpolating surfaces is implied.

## Development and verification limits

The rectangular blank is an estimate for forming. A 10 mm wide, 5 mm high
strip on a 10 mm neutral radius has side fibres of about 5.214018 mm at
the neutral layer. The centre is 5 mm long. Returning material coordinates
to the formed state is reversible, but there is no isometric flat pattern
for this law. The test does not predict strain, springback or thinning.

Run `zima_transition_tab_tests` for the geometry matrix. Passing an output
directory also writes and reopens `Transition-tab-R10-W10-H5.step`. This is
a two-solid check model with 1 mm sheet thickness, a 25 mm arc and 12 mm
axial length on the parent. The expected total volume is 350 mm³.

The Windows native checks cover 10, 50 and 500 mm radii, widths and heights
of 5 and 10 mm, both axial ends, material orientations, K factors 0.32 and
0.5, trimmed limits and invalid dimensions. For both skins the tests resolve
the standard Bend references at the first endpoint, midpoint and last
endpoint and verify the joining direction. The native history test creates an actual 90° Bend
on the terminal edge at both ends of a cylinder. It checks Unbend, the
flat blank, a cold reopen, Bend Back, placement identity and Undo/Redo.
The dedicated GUI test creates and edits a tab and exercises the preview
and cancellation. Cuts attributed to the transition material are rejected.
Tests do not cover every intersection of a tool with several sheet branches.

The original Windows Release experiment on 2026-12-21 passed the prototype
test and all 19 existing sheet-branch gates, including the three existing
GUI contracts. The full run took 1304.66 seconds, of which the prototype
took 1.31 seconds. An additional run verified the STEP round trip.
Linux and macOS have not been tested.
