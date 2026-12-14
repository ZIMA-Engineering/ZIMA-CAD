# Blender NURBS surface to STEP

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
