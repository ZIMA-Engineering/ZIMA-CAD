# Cam followers, oriented tool targets and distance components

Windows x64, 2026-12-16. The implementation is shared C++. Linux was not run.
All 18 selected CTest cases passed in the isolated runtime, including
the millimetre and inch startup GUI checks, exact surfaces, curve-plane
intersections, spatial motion, oriented poses, assembly storage, placement,
translations, measurements and the three cam examples. Fourteen affected
cases also passed after linking in the original development directory.

## Inspection

The distance inspector uses the existing pair of closest points that define
the 3D connector. The result is the second point minus the first, expressed
in the displayed model frame. The sign follows selection order. The existing
approximation marker applies to the components as well. This adds no saved
measurement data.

The GUI contract uses two rotated occurrences. The points in Assembly axes
are (449, -970, -480) and (470.5, 500, 480) mm. The expected signed components
are (21.5, 1470, 960) mm. Reversing the order negates all three and leaves
the distance unchanged. Reopened measurements on separated components verify
a 25 mm gap and its projections in mm, cm, m and in.

## Cam contact

See the [example assemblies](../../examples/mechanisms/shaped-cam/README.md).
The original point follower retains its intersection rule. For external
roller and flat contact the guide must form a closed planar profile. A
translator runs along a grounded prismatic joint. Construction contact fixes
the side. A gap at preparation is an error.

The exact rational spans are prepared once by knot insertion, using the
same Bezier decomposition as surface trimming. In profile coordinates
centred on the follower, Y points outwards along the slide axis. For a flat
face take the maximum Y over the profile. For roller radius r take the
maximum of y + sqrt(r² - x²) over all spans where |x| <= r. A bound on the
control hull and values on the curve bracket the maximum. Subdivision stops
within 5e-10 mm of the bound, or fails if the work limit is exhausted.
The acceptance tolerance is 1e-8 mm. Display strokes never enter this test.
The face is an ideal supporting plane. Finite face edges, rolling dynamics
and general curve-against-curve contact are outside this model.

The spatial motion test generates two four-piece profiles. Both have R20
and R10 ends 15 mm apart. One uses two tangent lines with one authored in
reverse order. The other uses tangent R40 arcs. Each is driven in both
directions through complete turns at one-degree intervals, including both
ends. The independent oracle intersects offset circles and straight lines
with the axis or evaluates the flat support. It checks all six profile and
follower combinations, Reset, attempted slide escape, unchanged history,
unchanged solid calculation count and a rejected 0.1 mm initial gap.
Rollers and flats additionally run on the opposite side for 180 positions.
The native tests save and reopen the examples and exercise attachment
Undo/Redo. GUI tests inspect contact and radius, change type, verify Cancel,
reopen the selected type and run the actual examples for 200 motor steps.

One Release run of the 722 checked native positions per combination took
7.17 and 7.57 ms for the roller, 3.17 and 2.88 ms for the flat, and 197.58
and 249.38 ms for the point (straight and circular flanks, respectively).
These include the independent equation checks and exclude loading, solid
calculation, preparation and rendering. They are not frame times.

## Native storage and localization

Assembly wrapper 48 maps to payload 62. The new contact type and roller
radius are required only on non-null followers. Versions 60 and 61 migrate
to point contact with zero radius. Unsupported kinds, absent fields and
invalid radii are rejected. No Part or Drawing format changed. Both startup
templates were regenerated, with only the two expected version fields changed.
The previous eccentric example remains in format 47.

The storage executable loaded and saved isolated copies of the v9 fixture,
the previous eccentric cam, a retained copy of ZE0176 Toyota and all 111
factory Assemblies. Each of the 114 checks compared the reopened definition
with the first in-memory conversion, the source bytes with their original
contents and the solid calculation count with its initial value. Both new
examples also passed the isolated readback check. No library was rewritten.

Each of the seven Qt catalogs has the same ten additions with matching
placeholders. The roller example changes language and verifies all contact
labels and both measurement strings. The translation contract runs separately.

## Proposed program

The [design note](../development/20261216-mechanism-program.md) is a proposal.
The spatial pose test uses the existing six-axis solver, an offset and rotated
tool, an inclined 6 by 4 mm semi-axis ellipse and independent target rotations.
It verifies 360 targets in each direction, two orientation axes and the
position at each target, bounds each successive joint change and checks that
the six final coordinates return to their starting values. The previous 160
reachable targets and unreachable-target rollback remain covered. This is
a discrete numerical test, not a program editor or a continuous-path guarantee.
