# DXF command and placement checks, 2026-12-16

## Windows release build

The native GUI tests ran on a separate Windows desktop. The component position,
component properties, Family Table, translation and DXF editor contracts passed.
The repository launcher started the same executable and completed the Assembly
position and program checks. Linux was not exercised.

The DXF command test includes a boundary beyond an intermediate intersection,
boundary replacement after picking, clearing, click and drag, Cancel and Undo/Redo.
The test for dense drawings compares images after an edit, Undo and Redo with
20,000 lines. A 24-tooth spur gear test checks the bore and pitch diameters,
both ends of each fitted side, the root and tip radii and the transition between
successive teeth after saving. The section test places IPE 80, checks the four
root arcs and undoes the insertion. The generated blocks are static DXF entities.

The optional section check reads the manufacturing profiles from the directory
given by `ZIMA_VERIFY_DXF_SECTIONS` (the engineering tables root). Each endpoint
must have exactly one partner within 0.000001 mm. To stage the DXF libraries,
set `ZIMA_VERIFY_DXF_SECTION_OUTPUT` to a new directory in the same verification
run. The authoring pass requires new output filenames. It writes one drawing
per series and compares the type and five points on each reloaded curve with
the source within 0.0000001 mm. All 450 sections in 12 series passed. The source
Parts are read only.

## Interactive measurements

Use the [sample check](../../examples/dxf/README.md) with the Windows Release
build. A local stress fixture tiled the 5,620 lightweight polylines from the
[PhotoCAD Kiev-19 example](https://photocad.ai/sample-files) in a 3 by 3 grid.
The fixture is excluded from distribution. Results below compare two runs on
the same desktop, before and after the drawing cache change. Each gesture used
24 mouse or wheel events with paint delivery. These are elapsed times including
GUI work, subject to display pacing. They do not measure display scan-out.

| Operation on 50,580 entities | Before (ms) | After (ms) |
| --- | ---: | ---: |
| Open, fit and first capture | 1119 | 867 |
| Pan, median frame | 82.4 | 16.7 |
| Zoom, median frame | 69.4 | 54.8 |
| Line preview, median frame | 110.0 | 16.5 |

The pan and line preview captures had identical ARGB pixels before and after.
The median hover times for Measure, Dimension, Trim, Delete, Fillet and Extend
were 16.4 to 16.9 ms. These timings cover pointer feedback. A separate line
confirmation took 88 ms. Save and reread took 769 ms. Zoom still repaints
the vectors at each new scale.

Additional temporary-copy checks covered the supplied workshop example, the
RHS block catalogue, the PhotoCAD house plans and camera, and the
[CADCraft floor plan](https://github.com/storytold/cadcraft-corpus/blob/main/cadcraft/sample-floorplan.dxf).
The latter retained its external dimension picture and the original label
`360.0000`. The external picture is read only. Unsupported formatted labels
remain opaque. The house plan consists of outlines and cannot test semantic
dimension editing.
