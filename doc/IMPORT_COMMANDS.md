# Import through shared model transactions

## SolidWorks, Autodesk and IFC

Choose **File → Import** in a Part or Assembly. Alternatively enable external
files in the file manager and double-click a supported source. Windows
includes the SolidWorks reader. For other external readers, see
[converter setup](development/20261228-cad-interchange.md).
The command runs local software with your account permissions. Use trusted
models and converter installations.

- **SolidWorks** opens SLDPRT or SLDASM with OpenSWX. Keep referenced files
  beside the source Assembly in their original relative locations. Double-click
  defaults to an Assembly for SLDASM. Rebuild stale sources in SolidWorks.
  Compare placements and counts with the original independent of converter
  success. The source limit is 512 MiB. The helper has two minutes to finish.
- **Fusion** F3D and **Inventor** IPT use MitCad CLI for a self-contained
  document of at most 32 MiB. Each conversion stage has a two-minute limit.
  Check the final geometry against the original. No IAM, F3Z or live links.
- For a Part, leave **Recover editable features and sketches** enabled to try
  one rectangular extrusion, a plate with circular through holes, a cylinder
  or a concentric tube. Check the inferred dimensions and direction before
  editing. An unmatched valid transfer remains an imported Body. Disable
  recovery to request the transferred BREP directly.
- **IFC** uses IfcConvert and accepts a STEP Physical File up to 256 MiB.
  An Assembly receives one native component per file, with imported Bodies
  for its products. Hide the component to hide the whole group. See the
  [IFC trial](../tools/ifc/README.md) for coordinates, mass treatment,
  limitations and a separate technology export.

## Blender models in a Part

In **Files → External → Blender · glTF**, double-click a GLB or BLEND model.
Choose a Part for a figure. In an open Part use **File → Import** to add it
as a separate Body. The included examples are in
`config/lib/01-ZIMA-CAD/02-NATIVE/01-FIGURES`.

* For assembly insertion, choose a native `.prtz` example. Save a project
  copy to give it an independent pose.
* In the active Part, hover over the figure to highlight it and click once
  to select it. Double-click or choose **Edit** to show the skeleton. The
  imported feature and its geometry row in the Tree offer the same commands.
  The parent Body uses ordinary Body commands. Activating, double-clicking
  or editing the Body leaves the skeleton hidden.
* Drag a purple joint in the main View. Orbit to change the plane of motion.
  The shoulder stays fixed when dragging the wrist, and a two-link chain
  clamps unreachable targets to the available span.
* Choose **Properties** to change the name or place the whole figure.
  A cyan wire follows the placement in the current pose.
* While editing, choose **Default pose** next to **OK** and **Cancel** in
  the upper right of the View. The joints return to their imported pose
  at the current placement. You can keep dragging them before confirming.
  Right-clicking the selected figure and choosing **Reset pose** opens
  the same preview. The embedded GLB keeps the original rotations through
  subsequent edits. For older Parts without stored defaults, the first pose
  opened in this version is the baseline.
* Choose a row in **Poses** to preview it. The four library mannequins
  have eleven built-in poses. **Sitting** and **Driving** use the local
  XY plane as the seat under the hips. The feet extend below it. The
  remaining presets, including **On a ladder** and **Walking**, align
  the lowest point with the local XY plane. These are static poses.
  The command does not detect obstacles or surfaces in an Assembly.
  Drag the hips up or down in a front or side view to adjust the height.
  **Place on ground** restores contact without changing the joint angles.
  Adjust the joints, type a unique **Name** and click **Save** to add the
  pose to this figure. As in Views, a lock marks a permanent row. The red
  cross on the left removes a custom row. Saved poses store joint rotations
  and rig height independently of placement and mass.
* **Include in mass** starts unchecked. The four sample weights are editable
  placeholders in kilograms (Man 80, Woman 65, Boy 32, Girl 25). The reset
  icon beside the field restores the sample value. Unchecking the box
  retains the number and removes its contribution. Each unsuppressed
  occurrence contributes the enabled weight once, even when hidden.
* **Cancel** drops all pending changes, including added or deleted poses.
  **OK** commits them in one Undo step. Save the project Part to keep them
  across sessions. Unchanged OK skips geometry calculation. New rigged figures are
  display geometry. Their triangles cannot supply CAD references or mates.
  Existing faceted figures retain their original topology and editing path.
  Import the original rig into a fresh Body to use the lightweight path.
* ZIMA-CAD excludes the geometry of Blender and embedded GLB reference
  Bodies from mass, including closed solids imported through the Blender
  bridge. Only an explicitly enabled figure weight contributes. Use a
  separate Body for manufactured geometry. Its material contributes to the
  Part and Assembly mass. Individual geometric measurements remain available
  for ordinary imported solids. An independently imported STEP file carries
  no Blender provenance and follows the ordinary material rules.
* The GLB is embedded as a data URI in the existing frozen import source.
  Reopening a Part does not require the GLB, Blender or a helper file.
  A drawing of the Part uses mesh silhouettes without the skeleton or
  internal triangle lines. Regenerate dependent views explicitly.
* The optional Blender executable reads self-contained, trusted BLEND files
  in a background process with script auto-execution disabled. Set
  `ZIMA_BLENDER` to an absolute executable path if needed. Visible mesh
  objects without an armature and supported NURBS patches go through the
  standard STEP path. A single visible armature with its meshes uses a
  GLB transfer and requires a Part. Keep NURBS patches in a separate scene
  from an armature.
* On static geometry imported through STEP, activate the owning Body and
  open **Properties** on its geometry row. **Delete face** previews a removal.
  Confirming can turn a closed solid into an open surface. Cancel discards the
  preview. A rigged figure offers pose editing instead and rejects face removal.
* The bridge transfers local XYZ rotation limits at full influence and
  per-axis IK bounds and locks. GLB joint extras named `zcLocalXYZ` contain
  the bind quaternion in XYZW order and lower and upper XYZ angles in
  radians. Other GLBs retain their own joint hierarchy and skin. Ordinary
  glTF export need not carry Blender limits. Constraint stacks, drivers,
  IK targets, joint translations and animated poses are outside the live
  solver. The example limits are illustrative. No ergonomic certification
  or collision check is performed.

## Standalone GLB preview

Use **Open → glTF** to open a binary
glTF 2.0 file. In Blender, export GLB with the mesh and armature selected,
skins and normals enabled and at most four joint influences per vertex. Keep
the default Y-up export. Use a single embedded buffer, ordinary triangles
and translation, quaternion rotation and scale channels on joints.

* Turn on **Show skeleton** and drag the wrist or ankle in the current view.
  The two-link solver clamps unreachable targets. Rotate the view to adjust
  depth. Use the joint list, world axis and five-degree buttons to adjust a
  single joint. Dragging the background orbits, right drag pans and the
  wheel zooms.
* Undo and Redo operate on poses in the active tab. **Reset pose** restores
  the pose at open. **Save pose as…** writes a new GLB with the default joint
  rotations changed and the original embedded data intact. Existing files
  are protected. Animation channels, if present, may override those defaults
  during playback in another application.
* **Export STL…** freezes the visible mesh in millimetres, mapping glTF XYZ
  to CAD X, −Z, Y. Double-click the STL in Files and choose a Part, or import
  it into a Part as a separate Body. The standard STL import stores its
  geometry inside the native document. No live GLB link or armature is
  stored in the Part. Only facet base colors are exported, using the
  VisCAM convention. Large meshes can take considerable time to import.

The GLB tab requires OpenGL 3.3. It displays the default scene, with opaque
base colors and optional embedded PNG or JPEG base color textures on UV0.
Meshes without a skin can be inspected and exported. This is a posing tool
for visual references. Animation playback and morph deformation are not
supported. Uniform scaling in joint hierarchies is recommended.
The reader limits a file to 128 MiB, 1.5 million vertices, two million
triangles and 1,024 joints. Sparse accessors and required extensions are
unsupported. Keep the original design for precision geometry.

For an authored NURBS surface, the optional
[Blender control-net bridge](development/20261214-blender-surface.md)
can write a STEP face or a solid with a signed wall thickness.

## SolidCraft and MitCad designs

Under **Files → External**, enable SolidCraft or MitCad and double-click a
`.sc` or `.mitcad` design. Choose a new Part or Assembly and confirm the STEP
options. Both dialogs can be cancelled before the converter runs. The
installed application exports a temporary STEP from a private copy. ZIMA-CAD
imports the resulting geometry through the normal STEP path. Save the new
document and keep any generated native component files together.

Use trusted, self-contained designs. Recomputing a design runs the external
application with the current user's permissions. Only the selected file is
copied. Linked assets may be missing. Check the result against the source.
The transfer does not preserve the source feature tree, sketches, constraints,
mates or a live design link. Drawings and script files are outside this route.

Install the relevant CLI separately. ZIMA-CAD checks the standard Windows
install locations and `/usr/local/bin` or `/usr/bin` on Linux. For a custom
location set `ZIMA_SOLIDCRAFT_CLI` or `ZIMA_MITCAD_CLI` to the absolute path
of the trusted executable before starting ZIMA-CAD. The bridge accepts a
SolidCraft ZIP container up to 256 MiB or a MitCad JSON design up to 32 MiB.
It limits conversion to two minutes and the output STEP to 512 MiB. A
missing converter or a failed conversion leaves the document list unchanged.

### Reproducing the through-hole test

The Windows test used solidcraft-cli 0.64.0 and mitcad-cli 0.89.0. In an
empty directory, save the following as `hole.json` for SolidCraft.

```json
[
  {"command":"solid.box","params":{"length":60,"width":40,"height":10}},
  {"command":"solid.cylinder","params":{"base":[30,20,-1],"radius":5,"height":12,"operation":"cut","targets":["Body1"]}}
]
```

Save the following as `mc-hole.json` for MitCad.

```json
[
  {"cmd":"add_feature","def":{"type":"box","plane":"xy","length":60,"width":40,"height":10,"operation":"new_body"}},
  {"cmd":"add_feature","def":{"type":"cylinder","plane":"xy","center":[30,20],"diameter":10,"height":10,"operation":"cut","participants":["F1.b0"]}}
]
```

Generate the native fixtures with the installed tools.

```text
solidcraft-cli run hole.json --save plate.sc --quiet --json-out report.json
mitcad-cli run mc-hole.json --save plate.mitcad --json
```

Run the GUI startup verifier in a disposable working directory with
`ZIMA_VERIFY_CONSOLE_ONLY=1`, `ZIMA_VERIFY_DIRECT_IMPORT_ROUTING=1` and
`ZIMA_VERIFY_EXTERNAL_STEP_DIRECTORY` pointing to the fixture directory.
It exercises cancellation, import, save and reopen of both target types
through Files. Unset the last variable for the normal STEP and IGES suite.
On each reopened Part, `body_properties.create` should return volume
24,000 − 250π mm³, area 6,800 + 50π mm² and centroid (30, 20, 5) mm.
The observed absolute errors were below 0.000001 in those units.

## DWG in the 2D editor

Enable **External → DWG** in Files and double-click a DWG, or select a DWG in
Open. ZIMA-CAD runs GNU LibreDWG's `dwg2dxf` on a temporary copy and opens
the resulting ASCII DXF as a new, unsaved drawing. Save writes a sibling DXF.
If that name exists or is open, a numerical suffix is added. Reopening the
same source while its editor is open returns to that tab. No DWG is written.

Both input and generated DXF are limited to 256 MiB. Conversion has a two-minute
time limit. Unsupported objects may be omitted by the converter. The editor's
hidden-record count refers only to the resulting DXF. Check scale, dimensions,
text, block references and layer visibility before using converted drawings.
This route does not provide DWG export, solid import, DWF conversion or direct
DWG-to-Sketch import.

The Windows package can include the pinned helper described in
[Windows runtime](WINDOWS_RUNTIME_AND_BUILD.md). Linux also checks
`/usr/local/bin/dwg2dxf` and `/usr/bin/dwg2dxf`. To select a trusted standalone
executable, set `ZIMA_DWG2DXF` to its absolute path before starting ZIMA-CAD.
The editor does not search for a converter beside the drawing.

## Stage scope

Import menus and `import.step`, `import.iges`, `import.solidworks`, `import.neu`, `import.fcstd`, `import.stl`, `import.dxf` share
`workspace::import_part` for Part and `workspace::import_assembly` for Assembly.
Targeted DXF into an existing sketch uses `workspace::import_sketch`; GUI drafts and
committed command targets share `prepare_sketch_dxf`. Geometry conversion stays in
existing native interchange functions; Body/component placement rules are unchanged.

This stage covered normal active Parts and root Assemblies. Import into active
nested occurrences or pending GUI previews was tracked separately in command coverage.
DXF now also accepts embedded-profile IDs and standalone/embedded sketches in root
Assemblies. Exports: [EXPORT_COMMANDS.md](EXPORT_COMMANDS.md).

## Commands and units

- `import.step path [mesh_deflection_mm] [output_directory]`
- `import.iges path [mesh_deflection_mm] [output_directory]`
- `import.solidworks` takes a path and optional `mesh_deflection_mm`. Use the
  named Boolean `recover_history` for a Part (CLI default false). For an
  Assembly use `insert_components_directly` or `output_directory` as for STEP.
  For example, with a Part active use
  `{"command":"import.solidworks","arguments":{"path":"plate.SLDPRT","recover_history":true}}`.
  Check the returned `history.inferred` and `history.frozen` flags.
- `import.neu path [mesh_deflection_mm] [insert_components_directly] [output_directory]`
  reads a [Pro/E Neutral solid or assembly](development/20261214-proe-neutral-reader.md).
  Use one copy per component alongside the assembly file. Both `.neu` and
  `.neu.N` are accepted. Direct insertion requires an Assembly target.
- `import.fcstd path [mesh_deflection_mm] [output_directory]`
  reads one [saved FreeCAD solid](development/20261214-freecad-import.md).
- `import.stl path [mesh_deflection_mm] [output_directory]`
- `import.dxf path [sketch] [unitless_scale_mm] [maximum_entities] [output_directory]`

For a Part target the NEU and FCStd commands also accept the named boolean
`recover_history`. CLI scripts default to saved geometry. In the desktop
Part dialog, **Recover editable features and sketches** starts checked.
Clear it to request the frozen shape and choose the display deflection.
Native features use the Part's precision. Assembly import remains a transfer
of saved geometry and structure. For example, in a Part run

```json
{"command":"import.fcstd","arguments":{"path":"example.FCStd","recover_history":true}}
```

With this option the result includes `history.features`, `sketches`,
`relations`, `frozen`, `skipped` and `inferred`. Check the skipped source
records before relying on edits. Even matching material can have different
design intent. An unsupported reconstruction falls back to the saved solid
when that solid itself is supported.

All accept optional `document` to verify active-document identity. Extensions must
match commands (`.stp/.step`, `.igs/.iges`, `.neu/.neu.N`, `.FCStd`, `.stl`, `.dxf`, case-insensitive). Relative paths
use the command working directory. Paths/saved names are UTF-8, including on Windows.

`mesh_deflection_mm` is positive and finite: display-mesh deflection in millimetres,
not a change to exact geometry. Omission uses document-accuracy `mesh_deflection`;
new documents receive it from normal config/templates. Values of 1, 2 or more mm
are allowed. The GUI import dialog's template-based default is described in
[STEP_IMPORT_EXPORT.md](STEP_IMPORT_EXPORT.md).

Part DXF without `sketch` creates a new owned sketch in the active Body, or a
standard Body if none is active. With a sketch ID, it adds an independent imported
block. Targets include serialized Sweep/Loft, Helical or Hole profiles; discover IDs
with `sketch.list`. Sibling profiles and the owner remain unchanged. The owning
Body must be active and cannot be a derived copy. `unitless_scale_mm` (default 1)
applies only without specified units; `$INSUNITS` takes priority. `maximum_entities`
is an integer 1–1000000, default 100000. Source counts include unsupported DXF types,
whose warnings are returned.

```json
{"command":"import.step","arguments":{"path":"import/screw.step","mesh_deflection_mm":2}}
{"command":"import.dxf","arguments":{"path":"import/outline.dxf","sketch":"SKETCH_ID","maximum_entities":10000}}
```

## Part result and transaction

Results contain `document`, `source`, new `bodies`/`containers` IDs, `sketch`,
`import_block`, `source_entities`, `imported_entities`, `warnings`, `body_calculated`,
`changed` and new `revision`. DXF-specific fields are empty/zero for 3D imports.

The desktop queues exchange file calculations on a worker. For example, after
accepting the STEP or IGES options, switch to another document while the
destination tab shows an ellipsis. Completion leaves the selected tab active.
A warning on an inactive tab is presented when you return to it. Native
Assembly sources are staged and published without replacing existing files.
The target can wait for an open editor to close before publishing. Appending
DXF to a Sketch still uses the active editing session.

Calculation owns an input-Part snapshot. The CLI waits for completion.
Workers do not mutate the live Workspace. After success, the main thread checks
open identity, revision, data generation and active Body before one combined
model/result commit and one Undo step. Failure, close/reopen or concurrent target
changes preserve current data.

DXF preserves the last calculated body. STEP/IGES/STL/NEU/FCStd explicitly calculate imported
geometry. None regenerates parent Assemblies or automatically saves the native
document; `save` remains explicit. A frozen transfer keeps the geometry
and original topology bindings in `.prtz`. Recovered models use the native
features' own references. Neither requires the exchange file after saving.

STEP and IGES import XCAF body and exact face colors. Binary STL imports the
common Magics header/facet extension and also accepts VisCAM/SolidView facet
colors. STL has no official color standard, so color interoperability depends on
the producer using one of those conventions. Imported presentation styles are
stored in the native document and survive save/reopen without the source file.

CLI separates OCCT diagnostics onto stderr, leaving exactly one result JSON line
per command on stdout.

## Part verification

`zima_cpp_import_command_tests` checks a 10×20×30 mm box (6000 mm³) from STEP/IGES/STL,
saved accuracy, Undo/Redo, source STEP deletion followed by regeneration, a 20×10 mm
DXF rectangle, authoritative header units, Czech names, invalid input and late jobs.
Process tests run real CLI with an invalid Qt platform and check all three formats
in Czech paths, native files and clean protocol. GUI regression uses both a command
and the real Import action through QFileDialog.

Full suite: 70/71 in `build/part-import-full-tests.log`; the corrected new GUI test
then passed 1/1 in `build/part-import-gui-tests.log`. The fix concerned test file
preselection while the dialog proxy model loaded, not model import. This stage had
105 commands.

## Assembly import

The same commands in an active Assembly create native sources and insert one root
occurrence. STEP preserves real product hierarchy; repeated components share one
source Part/subassembly while retaining occurrence identities. Solids and surfaces
inside one STEP product do not become separate components.

IGES/STL/DXF without `sketch` create one Part from the current Part template, containing
an imported Body or native owned sketch respectively. DXF with `sketch` adds geometry
directly to an existing Assembly sketch. New sources inherit owning-Assembly accuracy
and display units; STEP coordinates and geometry calculations remain mm.

`output_directory` is optional and Assembly-only. It must name a nonexistent directory
under an existing parent; import never overwrites existing sources. Relative paths
use the console working directory. Omission creates unique `<source_name>_zima`,
then `_1`, `_2`, etc., beside the target Assembly or in the working directory for
an unsaved Assembly. GUI uses the same layout for STEP/IGES/STL/DXF/NEU/FCStd, containing only
`.prtz` and `.asmz`, without required manifests or extra formats.

```json
{"command":"new","arguments":{"type":"assembly","name":"assembly"}}
{"command":"import.step","arguments":{"path":"import/unit.step","output_directory":"unit_native","mesh_deflection_mm":2}}
{"command":"save","arguments":{}}
```

Assembly results contain `document`, `source`, `directory`, `files`, `occurrence`,
`source_document`, source-ID lists `parts`/`assemblies`, `sketch`, DXF statistics,
`warnings`, `changed` and new owner `revision`.

Calculation and writing use separate prepared data. Both worker phases check target
open identity, revision and generation afterward. Complete owner changes including
Undo are prepared before inserting sources into live Workspace. Failure or changed/
reopened targets leave no partially inserted documents; cleanup removes only this
unfinished operation's files, never recursively deleting unrelated directories.
Successful source files are saved; the user explicitly saves the owning Assembly.

Undo detaches the single inserted root occurrence but preserves new independent
source documents/files. Redo restores the same occurrence identity. Import changes
neither active/displayed document nor other parent Assemblies through regeneration.

`zima_cpp_assembly_import_command_tests` checks four 10×20×30 mm boxes in two
occurrences of one subassembly: 24000 mm³ total, one source Part, two source Assemblies
and shared geometry. It also checks Unicode paths, units, accuracy, native save and
regeneration without STEP, Undo/Redo, 1000 mm³ IGES, DXF, and failed/concurrent
completion of both phases. Real CLI covers all three Assembly imports and reopening;
GUI uses a STEP command and actual DXF menu action.

The catalog stayed at 108 commands; existing imports now covered both document types.
Integration **7/7**, 17.00 s, `build/assembly-import-integration-tests.log`.
Final regressions **3/3**, 15.52 s, `build/assembly-import-final-tests.log`, including
reopened targets, passive parents and preserving unrelated files during cleanup.
GUI/CLI rebuilt in `build/assembly-import-final-build.log`.

## DXF into owned profiles and GUI drafts

With `sketch`, Part/Assembly creates one block directly in the target sketch, without
new containers, components or directories. `output_directory` is rejected in this
mode. Assembly without `sketch` retains new-component import. Section sketches use
their own section operation.

If the edited profile has a calculated body, run `regenerate` before saving the
completed model so history boundaries match new parameters under the current native
format. Import does not make that decision itself.

Commands import a private sketch copy and then check open identity, revision,
generation and Part active Body. Shared sketch transactions commit with Undo/Redo.
No body is calculated; profile curves affect the body only on explicit Regenerate.

GUI import inside Sketcher uses the same conversion with `mutate_active_sketch`.
Profiles in open Properties remain transient; finishing Sketcher returns them to
owner drafts. Only owner OK calculates/commits the model; Cancel discards imported
draft geometry. Console commands cannot concurrently overwrite an open GUI editor.

## Ellipses, rational splines and axes in DXF

Alongside segments, circles, arcs and polylines, shared import accepts `ELLIPSE`,
`SPLINE`, `XLINE`. Ellipses/arcs become native elliptical geometry, preserving
rotation, parameter interval and negative normal. Splines retain control points,
degree, knots and weights. ZIMA-exported interpolated/periodic forms return as exact
bounded splines, not sampled segment chains. Interchange DXF does not retain
constraints or offset construction history.

Splines require valid knot vectors, control points and positive weights; missing
weights mean ones. Unclamped/periodic inputs are exactly clamped to their active
intervals as described below. Fit-point-only splines remain unsupported. Closed
splines require coincident actual curve endpoints within 1e-8 mm. Source DXF geometry
must lie in XY; existing target sketch planes remain unchanged. Scale/units affect
coordinates/axes, not knots/weights. `XLINE` becomes an infinite construction axis.
Standalone `POINT` is also supported as detailed below.

Each file first becomes an independent block draft. Only a complete validated block
is added to the target sketch copy. Circles/arcs cannot reuse coincident points from
previous imports, so moving a new block does not move old blocks. A second-entity
failure leaves no first entity behind. Target identity, plane and prior references
are preserved.

Tests cover DXF–native Sketch–DXF roundtrip, serialization, repeated-block independence,
units and rejection of incorrect counts, negative weights, unsorted knots, spatial
control points and disconnected closed splines. Command checks cover one Undo/Redo
step and `.asmz`; real CLI saves/reopens `.prtz`. GUI uses actual Import and embedded-
profile regression. Independent explicit extrusion checks an ellipse with semiaxes
3×5 mm by 10 mm (150π mm³) and a rational-spline circle r=5 mm by 10 mm (250π mm³).

Integration **10/10** (38.20 s), `build/dxf-import-curves-integration-tests.log`;
volume checks **1/1** (0.45 s), `build/dxf-import-curves-volume-tests.log`; units
**1/1** (0.10 s), `build/dxf-import-curves-units-tests.log`. Initial unit-test cleanup
failed on Windows because its input stream remained open; closing it fixed cleanup
without changing production import. GUI validation used
`build/cpp-windows-release/zima-cad-dxf-import-validation.exe`, leaving the running
user CAD untouched. Catalog: 152 commands; native format/templates unchanged.

## Standalone DXF points (2026-09-13)

`import.dxf` accepts planar POINT entities, including point-only files. Each explicit
POINT receives a distinct stable ZIMA ID even at coincident coordinates or segment
ends. Curves still share coincident vertices only within their import. Repeated
imports do not bind new points to previous blocks.

The CONSTRUCTION layer preserves construction-point status. `$INSUNITS` is
authoritative; `unitless_scale_mm` applies only without units. Spatial points,
incomplete/infinite coordinates, scale overflow and `maximum_entities` overflow
reject the whole import, preserving sketch/history.

Existing block fields are reused: `point_ids` for all points, `geometry_ids` for
curves. Curve lists may be empty if points remain. Native fields/extensions are
unchanged, with no new required files/cache. Point blocks use existing transformation
operations. Individual deletion of owned points still respects whole-block protection.

Part without `sketch` creates an owned sketch; an ID adds a block to that Part/Assembly
sketch. Assembly without an ID creates a component referencing a native point Part.
Save and Undo/Redo preserve all IDs without calculating a body for point sketches.
Re-export writes explicit POINT entities, not merely curve-editing handles.

Model tests cover point-only/mixed entities, coincident coordinates with distinct IDs,
construction flags, mm/inch/unitless files, exact new-block translation/rotation
without changing old blocks, point merging, invalid late entities, limits, native
Part/Assembly and Undo/Redo. Model suites **5/5 in 1.16 s**, point-Part insertion
extension **1/1 in 0.13 s**, full suite **132/132 in 553.70 s**
(`build/dxf-points-full-tests.log`). An extra mixed-block test found merging the
last segment's endpoints also detached remaining standalone points. Blocks now remain
when those points remain; existing segment-to-one-point merging is unchanged.
The fix passed **2/2 in 0.38 s**. Both apps/all tests rebuilt; final suites passed
**7/7 in 72.34 s**, including real CLI and GUI menu import
(`build/dxf-points-final-build.log`, `build/dxf-points-final-tests.log`).

## Exact unclamped spline import (2026-09-13)

`import.dxf` and GUI Import accept open/periodic SPLINE with unclamped end knots.
Fields/flags follow [Autodesk DXF SPLINE documentation](https://help.autodesk.com/cloudhelp/2016/ENU/AutoCAD-DXF/files/GUID-E1F884F8-AA90-4864-A215-3182D47A9C74.htm).
The active interval runs from the knot at degree index to the knot at pole-count
index. Exact knot insertion and trimming inactive ends preserve shape, parameterization
and rational weights, without segment approximation or OCCT.

Import and native periodic Sketcher curves share `clamp_curve_geometry` and the same
knot-insertion algorithm as exact trimming. Results use existing native clamped
splines; serialization/templates are unchanged. Already clamped splines return
unchanged. Closure checks actual result endpoints; periodic input endpoint poles
need not coincide.

Invalid counts, nonpositive weights, infinite values, invalid knot multiplicities,
empty intervals and disconnected shapes marked closed reject the whole import.
Fit-point-only inputs remain unsupported in GUI too. Import does not calculate a
body; the previous cache stays available.

Model checks compare analytical parabolas and rational variants, periodic shapes,
degrees 1–5, partially clamped ends, exact trimming, block independence, atomic
errors, Undo/Redo and native Part/Assembly. A closed four-quadratic-arc profile has
area 40/3 mm²; explicit 3 mm extrusion verifies 40 mm³.

Model suites **3/3 in 0.53 s**. After both apps/all tests built, integration passed
**13/13 in 91.43 s**, including real CLI, GUI import, offsets and exact splines
(`build/dxf-spline-model-tests.log`, `build/dxf-spline-integration-build.log`,
`build/dxf-spline-integration-tests.log`). Independent ezdxf 1.4.4 generated 24 curves
and compared CLI/native Part/DXF roundtrips at 402 samples per curve. Maximum
deviation: 1.168e-14 mm; export audit: 0 errors, 0 fixes.
Result: `build/dxf-spline-ezdxf-validation.json`.

## Editing imported features

`import.get`, `import.set`, `import.reference.set` operate on existing STEP/IGES
features without original files. Properties/placement references commit through
the same GUI operation. Details/limits:
[IMPORTED_FEATURE_COMMANDS.md](IMPORTED_FEATURE_COMMANDS.md).

## Imported Body order

STEP and IGES imports into a Part prepend their newly created Bodies before the
existing Part history steps, so imported geometry is immediately available as a
starting reference. Multi-Body STEP imports retain source occurrence order.
Existing Body/Boolean order is preserved, and Undo/Redo restores the entire import
transaction, including order and calculated geometry. DXF insertion is unchanged.

The import command tests cover a Part with existing calculated geometry, both
formats, Undo/Redo and native save/reopen. STEP model tests additionally cover
multiple imported occurrences followed by two existing Bodies. No user-visible
text or native format fields change; localization catalogs remain applicable.

The command test also follows the manufacturing DXF fixture: ten exported curves;
the construction centerline and construction point are intentionally omitted.
Standalone-point import coverage uses explicit DXF point fixtures separately.
