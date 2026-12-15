# Blender NURBS surface to STEP

## Desktop scene transfer

The [desktop import](../IMPORT_COMMANDS.md) embeds the bridge from
`tools/blender-nurbs-step.py` at build time. Its `--scene` route copies a
self-contained file to a private directory and reads the active scene.
Unmodified NURBS surfaces retain the control net, weights and knot modes.
Evaluated mesh triangles are transformed to millimetres, with reversed
winding for reflected objects. The C++ adapter sews each object separately
at 0.0000001 mm, unifies coplanar facets, orients closed shells as solids
and keeps open shells as surfaces. Mesh input is bounded to 100,000
triangles per scene and 300,000 vertices per object. Nested cavities and
assembly constraints are not reconstructed. The STEP transfer is temporary.

The direct route supports multiple patches per object and multiple objects.
The single-patch restriction below applies to the separate thickness tool.
A rigged scene uses GLB instead of the STEP transfer. To reproduce the
library worker with its Blender source, run this command in an empty output
directory from the repository root.

```powershell
blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python tools/build-figure-library.py -- OUTPUT --save-blend
```

### Part pose verification

Run the development executable with `--verify-startup --working-directory`
and an isolated working directory. Set `ZIMA_VERIFY_FIGURES_ONLY=1`,
`ZIMA_VERIFY_FIGURE_DIRECTORY` to the absolute library directory and
`ZIMA_VERIFY_PART_GLB` to a new `FIGURE.prtz` path in that workspace.
Set `ZIMA_VERIFY_RIG_SOURCE` to the generated `Man-1800.blend` for direct
Blender import, or omit it to use the library GLB. Set
`ZIMA_VERIFY_FIGURE_DRAWING=1` to check the front projection. This test
writes the Part and must only be run with a disposable output file.

The test can also open a disposable copy of a native library Part.
It checks whole-figure hover, single selection, View and Tree double-clicks,
placement preview, reference exclusion, a wrist drag with a fixed shoulder,
Cancel, unchanged confirmation, Undo, Redo and pose reset after reopening.
The projection must contain silhouette strokes only. The ordinary figure
UI test separately checks all four library examples
and the worker's head rotation limit. These checks cover Windows.
Editing an occurrence in an Assembly and Linux execution remain unverified.

## Standalone thickness tool

This experimental authoring tool runs outside the desktop application.
It transfers one Blender SURFACE object with one NURBS patch. Use a copy
of a trusted design. Select one surface before saving in Blender, or keep
only one surface in the scene. The script reads the saved file in a
background process. It never saves the scene.

## Use

Build the optional CMake target `zima-blender-nurbs`. The bridge script
runs in Blender's embedded interpreter. It obtains scene data through
`bpy` and sends a control net on standard input to the shared C++ program.
The destination must be a new absolute STEP path in an existing folder.
The program never replaces an existing file.

From the development repository in PowerShell, with Blender on PATH and
a configured Windows build, run the following commands. Adjust the tool
directory for the selected CMake runtime output.

```powershell
$dev = "build/cpp-windows-release"
cmake --build $dev --target zima-blender-nurbs
$tool = (Resolve-Path "$dev/command-audit-runtime/zima-blender-nurbs.exe").Path
$source = (Resolve-Path "panel.blend").Path
$output = Join-Path $PWD "panel.step"
blender --background --factory-startup --disable-autoexec $source --python-exit-code 1 --python tools/blender-nurbs-step.py -- $tool $output -2
```

The last argument is a signed distance in millimetres. Use zero for
a face. A positive value offsets along the surface U cross V normal,
a negative value along the opposite direction. Import the resulting STEP
in the usual way. The imported Body holds the frozen surface or solid.
No Blender, script or bridge is required to reopen the resulting Part.

## Geometry and limits

The adapter applies the evaluated world matrix and scene length scale.
A scene scale of one means one metre per Blender unit. Blender uses
Z up throughout this route. The control grid is U-fast, with a separate
positive weight at each point. Uniform and endpoint-clamped directions
can be mixed. Each axis accepts orders 2 through 6 with at most 256 poles.
The open uniform case trims the mathematical spline to its active domain
before constructing a face.

Cyclic or Bézier knot modes, multiple patches in one object, shape keys,
modifiers, profile extrusion and bevels are rejected. Only the control
net is transferred. There is no mesh fitting, trim reconstruction,
generated feature history or automatic sheet-metal recognition.
Offsetting uses OCCT's simple thick-solid operation. Check the result
for self-intersection and clearance, especially near tight curvature.
The bridge does not guarantee a usable wall for arbitrary input shapes.

## Verification

Run the following command using the helper path from the previous section.

```powershell
blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python tools/verify-blender-nurbs.py -- $tool
```

The verifier creates a weighted 7 by 7 patch with rotation, translation,
nonuniform scale and a scene length scale of 0.1. It compares nine
evaluated locations with Blender samples for four knot and order
combinations. It checks both wall directions, a zero weight, a cyclic
surface and the no-overwrite rule. Each STEP goes through an in-memory
readback, BRep validity check, area or volume comparison and nine
projections to the original support within 0.00001 mm. For solids the
bridge also checks the signed offset at the centre.

On Windows with Blender 5.0.1 and OCCT 8.0.1 the maximum sample distance
in this matrix was below 0.00014 mm. A second weighted bicubic panel
was imported into ZIMA-CAD, saved and reopened as a face and as two
solids at +2 and −2 mm. Their STEP volumes were 111508.912 and
110649.653 cubic millimetres respectively. These measurements apply to
the fixtures only. Linux execution remains unverified.
