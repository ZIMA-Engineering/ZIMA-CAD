# Smooth transition tab on a rolled sheet

The Sheet Metal toolbar uses the shared kernel transition strip in
cpp/modules/kernel_api/include/zima/kernel/transition_tab.hpp. The icon is
resources/icons/sheet-transition-tab.svg. The feature stores its source
cylinder, axial end, neutral arc offset from the middle, width and height in
Part 70, payload 93. The Properties dialog accepts an open cylindrical Sheet
Revolution from the Tree or the View. The second-end switch changes the
axial end. Width and height start at 8 mm. The neutral arc offset locates
the middle of the inlet. A preview uses the same strip as the solid.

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
