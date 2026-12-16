# ISO 4762 socket head cap screw

Open a project copy of [SHCS-ISO4762-generated.prtz](SHCS-ISO4762-generated.prtz)
in ZIMA-CAD. In the Assembly, select the copy as the component source and
choose a Family Table member. To change one installed screw, open its
component properties and choose another member of the same file. Use the
shaft cylinder and the XY seating plane for placement. Check the mating
hole and available clearance separately.

The generic uses the M8 × 35 geometry. The four named members are the
verified range of this example.

| Member | Pitch (mm) | Thread length (mm) | Mass (kg) |
| --- | ---: | ---: | ---: |
| M8x30 | 1.25 | 23.75 | 0.019107 |
| M8x35 | 1.25 | 28.75 | 0.021080 |
| M10x35 | 1.50 | 27.50 | 0.035007 |
| M10x40 | 1.50 | 32.50 | 0.038090 |

The Family Table drives the nominal coarse thread diameter (`d62`), shaft
length (`d9`), head diameter and height, outer radius, drive depth offset
and hexagon diameter. The thread catalogue supplies the designation, pitch
and root diameter together. Relations drive the shaft diameter, end chamfer,
thread length, socket entrance, stock designation and mass. For these short
lengths the thread length is the shaft length minus five pitches, including
the allowance for the two-pitch runout. Longer screws need their own
thread-length limits. Changing a single diameter in a row does not select
the remaining head and drive dimensions.

The Windows regression opens the four rows, checks the resulting volume
and mass, saves and reopens the evaluated members, and changes one of two
mounted screws. It checks both mates, the other occurrence, separate BOM
rows, Undo and Redo. The two reference volumes come from the separate M8 × 35
and M10 × 40 factory Parts. The shorter members subtract the corresponding
cylinder volume. These are geometry checks against the existing library.
