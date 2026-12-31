# Associative 3D printing in ZIMA-CAD

Status on 2026-12-31. The [filament library](#filament-library) and
[Internal infill](#internal-infill-as-a-body-feature) are available in the
Part workspace. The [desktop prototype](#desktop-prototype) slices one
calculated Body. A Part can store multiple print setups and simulation
variants. The later workflow sections include planned extensions such as
multi-material assignments, printer libraries and device control.

## Desktop prototype

1. Open a standalone Part. Double-click **CAM** in the Tree, choose
   **Create 3D print**, name the setup and select a calculated solid Body.
   Double-click a saved setup to return to preparation. Double-click CAM to
   start another independent setup.
2. **Build plate** suggests the XY centre and lowest Z of the unscaled Body.
   The shared placement editor accepts references, an Origin and numeric
   corrections. The grid in the main view follows the plate. Its centre is
   the placement origin. Machine zero is the lower left corner. A manually
   moved plate stays where it was placed. Exceeding the envelope blocks slicing.
3. **Assign filaments** selects one material and one display colour for this
   single-nozzle setup. **Supports** enables a preview of the support paths
   in the main view. Clear the checkbox to remove them. Large previews
   sample repeated support layers. The calculated program retains all paths.
4. **Create simulation** adds a named variant below this setup. Double-click
   a variant and use the gear at the top of the command panel to edit
   **Printer settings**. The first available machine is the virtual ZC Print
   01. Set the maximum layer height from 0.10 to 0.30 mm, infill from 1 to 100
   percent and deposition speed from 10 to 100 percent of the profile feed.
   New variants inherit the selected variant's settings. Each variant keeps
   its own values. The Body, plate, filament and support switch are shared.
5. **Simulation and export** runs the selected variant. The first frame
   shows the finished print. Start replays the motion. Drag to rotate, use
   the wheel to zoom, enter a layer number or hide **Machine** to hold the
   plate still. The speed control here changes playback only. Orange paths
   represent supports with a lighter interface. Hardware settings are read-only.

Double-click a press brake study to access **Press brake settings** and
**Playback**. Each study retains its machine, stations, bend order and
clearance. The player runs the clearance check on the current profile.
Closing it leaves the saved setup unchanged.

A Part with a print setup writes native format 79 and payload 102. Earlier
Parts open with no print setups. Parts without them continue to use their
previous format. Saving stores definitions, stable identities and references.
Paths and playback buffers are temporary. After reopening, confirm **Supports**
to recalculate its preview or run **Simulation and export**. Calculating takes
an immutable Body snapshot on a worker. Playback and export use the same
timeline. The GPU draws a prefix of packed instances, including the partially
extruded segment. Elapsed time covers linear moves at constant feed. It
excludes heating, homing, retractions, acceleration and firmware delays.

The slicer reads a private copy of the calculated native shape. OCCT makes
a manufacturing mesh with 0.01 mm linear and 0.12 rad angular deflection
settings independently of viewer quality. Layers have equal heights and use
mid-plane sections. The section grid is 0.00001 mm. Clipper2 combines closed
loops per solid, offsets two walls where they fit and masks three skin layers.
Adjacent layers alternate straight fill directions. Supports descend vertically
to the plate with one free layer and up to two dense interface layers. Only
simple spans with both ends supported and a maximum length of 24 mm qualify
for bridging. This geometric heuristic does not establish printability.
Unresolved support regions prevent export. Inspect thin features, narrow gaps,
internal cavities, bridges and bed contact before use. The prototype stops at
eight million triangle crossings or two million moves.

**Export G-code** is available for PLA only. It saves a local file for the virtual ZC Print 01. It assumes
a 160 × 112 × 100 mm envelope, a single 0.4 mm nozzle, 0.5 mm roads and
1.75 mm PLA with 210 °C nozzle and 60 °C bed settings. The file uses
absolute XYZ and relative extrusion, with a rectangular flow estimate.
This profile has no hardware validation, collision certification or printer
connection. Check the target firmware, origin, homing sequence, temperatures,
clearances and material limits independently before any physical use.

### Windows verification

The native print test creates an editable bracket with a 22 mm bridge and
a 42 mm cantilever. At 0.25 mm it produces 208 layers and 11,026 deposited
segments. A Windows Release run took 13.1 ms from the calculated snapshot to
the timeline, excluding GUI and file I/O. Flipping the bracket removes the
supports. The test checks the G-code against the timeline for each move,
including accumulated filament, feed and balanced retractions. It also checks
six orientations, a bore, a sphere, a lost thin island, oversized geometry
and cancellation. Additional cases exercise an offset and rotated plate, a
gap below a solid and changes to the deposition feed. The UI test covers
two simulation variants, whole-Origin placement, inspection, cancellation,
Undo/Redo, native readback, layer selection, export and invalidation. It
checks the GPU image when available.

Run `zima_cpp_print_job_tests <output-directory>` to generate the bracket
and its offline G-code in a fresh directory. Run the three CTest cases
`zima_cpp_print_job_tests`, `zima_cpp_print_playback_tests` and
`zima_cpp_print_ui_contract` for the calculation and playback checks.

## Filament library

The [Filament folder](../../config/materials/09_filament) contains ordinary
MATZ materials. The suffix `(FFF)` distinguishes them from materials of the
same polymer family in other folders. Each entry uses a specific reference
grade for its typical values. A different formulation can have a different
density. Check the spool supplier's data before using these values.

| Material | Density at 23 °C (g/cm³) | Reference grade and manufacturer data sheet, v5.4 |
| --- | ---: | --- |
| PLA | 1.17 | [PolyLite PLA](https://cdn.shopify.com/s/files/1/0548/7299/7945/files/PolyLite_PLA_TDS_EN_V5.4.pdf?v=1731949179) |
| PETG | 1.25 | [PolyLite PETG](https://cdn.shopify.com/s/files/1/0548/7299/7945/files/PolyLite_PETG_TDS_EN_V5.4.pdf?v=1731954068) |
| ABS | 1.04 | [PolyLite ABS](https://cdn.shopify.com/s/files/1/0548/7299/7945/files/PolyLite_ABS_TDS_EN_V5.4.pdf?v=1731955200) |
| ASA | 1.13 | [PolyLite ASA](https://cdn.shopify.com/s/files/1/0548/7299/7945/files/PolyLite_ASA_TDS_EN_V5.4.pdf?v=1731955208) |
| PC | 1.19 | [PolyLite PC](https://cdn.shopify.com/s/files/1/0548/7299/7945/files/PolyLite_PC_TDS_EN_V5.4.pdf?v=1731958076) |
| CoPA | 1.12 | [PolyMide CoPA](https://cdn.shopify.com/s/files/1/0548/7299/7945/files/PolyMide_CoPA_TDS_V5.4.pdf?v=1731960892) |
| TPU-95A | 1.22 | [PolyFlex TPU95](https://cdn.shopify.com/s/files/1/0548/7299/7945/files/PolyFlex_TPU95_TDS_EN_V5.4.pdf?v=1731956391) |

* The ordinary mass calculation uses the solid CAD volume. A print estimate
  will need the extruded volume, including infill and supports. The TPU
  entry uses the midpoint of the reported 1.20 to 1.24 g/cm³ range and
  records both limits. ABS uses the density in the linked PDF.
* `PRINT_*` values describe printed test specimens. XY lies in the layer
  plane and Z runs across layers. The values are the reported central
  estimates. See the linked sheets for scatter and test conditions. CoPA
  uses the dry results after annealing at 80 °C for six hours and drying for
  48 hours. TPU has no published Z values in this sheet.
* The thermal fields describe glass transition, Vicat softening and heat
  deflection at two test stresses. Keep nozzle and filament diameters,
  machine settings and spool details separate from the material record.
* Coupon measurements do not supply a complete elastic law or allowable
  stresses. They remain descriptive properties. The structural member
  selector requires independent elastic data.

## Internal infill as a Body feature

Choose **Modeling → Internal infill** after **Shell** in the toolbar.
The command belongs in the Body history. It takes
the solid at its insertion point and creates a shell and internal structure
in one editable operation. Use one wall thickness for the entire shell
and one thickness for the internal ribs. For local reinforcement, add
material with an ordinary additive extrusion later in the Body history.
Keep per-face thickness overrides out of the first version.

* Locate the pattern origin and choose a reference direction. Two angular
  corrections tilt that direction in the local frame. A third angle turns
  the pattern about the corrected axis without changing its direction.
  Bind the zero angle to a stable transverse reference. The local corrections
  run in X, Y, Z order.
* Specify the pattern, outer wall thickness, internal rib thickness and
  cell pitch. Keep these dimensions independent of the printer and nozzle.
  Verify that changing the pitch or rotating the pattern preserves the
  exterior and leaves later reinforcing features intact.
* Preserve a continuous shell around existing openings, including the
  floor of a blind hole. Use the actual boundary so that a pocket made
  with a Sketch and a subtractive extrusion has the same protection.
  Keep **Holes** unchanged. The designer can model insert seats to the
  manufacturer's specifications and draw nut pockets with the polygon tool.
* Restrict the pattern to the interior remaining after an inward offset of
  all material boundaries by the wall thickness. Where opposing shells
  meet or overlap, keep the original material solid. Preserve every
  opening and continue filling other regions independently. Never create
  a zero-thickness cavity or bridge an existing void. Treat a failed offset
  calculation separately from a verified empty interior.
  For a 2 mm shell, test parallel walls just below, at and just above
  4 mm total thickness, a tapered web and a narrow ligament between holes.
  If the whole Body has no interior left, report that it remains solid.
* Use the resulting material volumes for mass and centre of gravity.
  Count shell, ribs and solid regions once at their intersections. A
  reduced average density for the whole Body cannot describe an asymmetric
  cavity. Verify an off-centre cavity against an independent mass balance.
  Keep estimates in a preview separate from calculated physical properties.
* Print CAM consumes the calculated geometry. Bed orientation rotates the
  complete Part, including the authored pattern. Preserve designed voids
  during slicing and keep any process infill inside the remaining material
  distinct from the designed structure. Compare model mass with predicted
  deposition separately from supports and purge.

Start with parallel ribs, a square grid and hexagonal honeycomb. Test the
cell dimensions, intersections and boundary clipping on simple solids
before adding a three-dimensional pattern such as a gyroid. The
[PrusaSlicer infill catalogue](https://help.prusa3d.com/article/infill-patterns_177130)
illustrates layer patterns and adaptive spacing. The
[Fusion volumetric lattice guide](https://help.autodesk.com/cloudhelp/ENU/Fusion-Model/files/SLD-CREATE-VOLUMETRIC-LATTICE.htm)
illustrates cell orientation and spatial structures such as gyroid and
Schwarz P. A layer toolpath and a solid rib with a physical thickness
require separate calculations.

### Implementation and Windows checks

Parts with this feature use envelope version 78 and history version 101.
Older readers cannot open them. Parts without it retain their existing
format. The feature stores its placement, pattern, pitch, wall thickness and
rib thickness in the Part. The Assembly file format is unchanged.

Straight prisms use clipped cells. For supported curved or drilled parts,
the column calculation conservatively shortens or omits cavities near
boundaries. It can leave extra material around curved faces, narrow webs
and openings. The outside stays on the authored surfaces. Other cases
use the OCCT offset and intersection path. The limit is 10,000 candidate
cells. Mass properties reflect the resulting solid. Machine settings and
slicer-generated infill can change the physical print.

The Windows Release example run used a 12 mm pitch, 1.2 mm ribs and a
2 mm shell. These are individual geometry timings on the development
machine, excluding UI, save and export. Reopen and regeneration were
checked separately.

| Honeycomb example | Calculation (ms) | Original volume (mm³) | Result (mm³) |
| --- | ---: | ---: | ---: |
| 100 × 70 × 20 mm panel | 262 | 140000 | 57381 |
| Round flange with five bores | 618 | 115611 | 55707 |
| Rounded housing, blind pocket, three bores and a thin web | 477 | 173718 | 95900 |
| Spherical dome with two bores and inclined cells | 406 | 174584 | 134555 |

The earlier offset run took 659 ms for the panel at the same volume.
It left 53447 mm³ in the flange and failed on the housing and dome.
Only the panel offers a like-for-like comparison. To reproduce the four
cases, set `ZIMA_INFILL_EXAMPLES` to an empty temporary directory and
run `zima_cpp_shell_command_tests`. Each sample also has a cutaway
with a downstream subtractive feature for inspection.

## Body printing workflow

Design proposal, 2026-12-31. Start from one calculated solid Body in an
open Part. Use the existing CAM branch for a print setup with three editable
steps. **Build plate** establishes the coordinate system. **Assign filaments**
resolves the palette and process. **Supports** proposes a removable structure.
Calculation, playback and export consume the same setup. None of these steps
changes the source Body or adds supports to its physical properties.

### Build plate

* Create an ordinary placed container under CAM. Suggest the selected Body,
  otherwise the active solid Body. Show the choice explicitly and bind by
  document and Body identity. Renaming, reordering and activating a different
  Body must preserve that choice. Include the Body's own resolved placement
  exactly once. Other Bodies remain context and contribute no contours.
* Use the shared [Placement](../../cpp/modules/document_core/include/zima/document/placement_types.hpp)
  contract unchanged, including whole Origin, position, FRONT and TOP,
  inspection and local corrections. The local XY plane at Z = 0 represents
  the print surface. Layers grow along local +Z. Position the plate in the
  model. In the print view, keep the plate level and apply the inverse of
  its resolved rigid transform to the published Body in Part coordinates.
  Keep the mapping from plate origin to machine zero in the machine profile.
* Show the common cyan frame and a switchable fine grid. Before a printer is
  chosen, show orientation only. A selected profile supplies the printable
  boundary, excluded areas and build height. An optional printer Assembly
  controls the machine view only. Keep the plate out of the BOM and STL.
* Measure minimum signed Z on the exact solid, with the job tolerance.
  Display contact, a gap or penetration with the signed distance. Check
  the contact footprint separately so that a point or edge touch is visible
  to the user. Never silently translate the Body to close a gap. Highlight
  any out-of-bounds region and check the eventual support, adhesion and
  deposition footprints too. A raised island needs a verified support path.
* If a Body or placement reference disappears, retain the last valid frame
  and mark the job unresolved. Require explicit replacement. Never switch
  targets by list position, display name or matching colour.

The existing [CAM definition](../../cpp/modules/document_core/include/zima/document/cam_definition.hpp)
already identifies a target, a work frame and calculated input revisions.
Reuse that separation. Stock, clamps and a remaining-stock solid belong to
subtractive operations. They should never be fabricated to enter printing.
Agree any additional native fields and their migration before implementation.

## Material and colour assignments

The [Body material](20261224-welds-and-body-materials.md) already overrides
the Part default where supported. The Part also records face colours by
owner and semantic key. These presentation colours can suggest a palette
when authoring a job. Applying them to a print requires an explicit choice.

Select a swatch in the print palette, then pick the target Body or face.
Show the material name alongside each colour. Two black swatches for PLA
and TPU must remain distinct even if their RGB values match. Each palette
entry has an identity independent of its colour and feeder. A black PLA
cover and a white PLA logo use two palette entries. A flexible gasket can use a separate
TPU Body. Bind a bulk material to a closed volume. A surface mark needs a
specified inward depth or a separately modelled inlay. An exterior face
alone has no printable thickness. Flag unresolvable faces, conflicting
overlaps and regions too thin for the selected process before export.

Assign each printable volume once. Show the resulting boundaries in sliced
layers and account for deposited material, supports and purge separately.
Map the palette to available tools or spool changes in the machine setup.
Changing feeders can invalidate machine code while leaving CAD references
intact. Require a supported change strategy for each transition. Keep the
first single-material demonstration independent of this extension.

For **Assign filaments**, start with an inherited Body material and a
visible default row for uncoloured regions. Group existing colour assignments
as suggestions and allow splitting a row by face identity. Resolve each row
to a material, spool and compatible tool. Keep support base and contact
material choices separate. The first demonstration uses the same spool for
all three. A later soluble interface requires a compatible material pair and
tool-change capability. Replacing a spool must leave the design colours intact.

## Automatic supports

### Evidence from filament slicers

* [PrusaSlicer support material](https://help.prusa3d.com/article/support-material_1698)
  distinguishes a stable grid from a closer contour fit, build-plate-only
  roots from roots on the model, and local enforcers from blockers. Dense
  interface layers and the sparse base have different jobs. The lateral
  clearance and top and bottom gaps are independent settings.
* [OrcaSlicer support styles](https://github.com/OrcaSlicer/OrcaSlicer/wiki/support_settings_support)
  include normal, organic, slim, strong and hybrid variants. Normal supports
  can use overlap with the preceding layer. Its
  [bridge and interface controls](https://github.com/OrcaSlicer/OrcaSlicer/wiki/support_settings_advanced)
  distinguish anchored spans from general overhangs and account for layer
  scheduling when setting the gap.
* [CuraEngine tree construction](https://github.com/Ultimaker/CuraEngine/blob/main/src/TreeSupport.cpp)
  starts at support tips and propagates possible branch locations down the
  layers before selecting paths. [PrusaSlicer organic supports](https://help.prusa3d.com/article/organic-supports_480131)
  distinguish preferred and maximum branch inclination and allow a thicker
  base. These are design references for an independent implementation.

### Proposed ZC calculation

1. **Find contacts.** Slice in plate coordinates. Retain the identity of
   the source faces on contour intervals. Compare the projected extrusion
   footprints with material actually deposited below, including wall widths
   and holes. Use a profile-specific minimum overlap. For an angle-based
   prefilter measured from XY, a planar slope of angle `a` advances laterally
   by `layer_height / tan(a)`. Treat horizontal undersides and vertical walls
   explicitly. An angle alone cannot identify floating islands or bridges.
2. **Test bridges.** Search feasible extrusion directions across the open
   region. For every span check both landing lengths on existing material,
   uninterrupted clear span and the calibrated limit for this filament,
   cooling, width, height and speed. Keep qualified spans unsupported. A
   cantilever with one free end fails this test even if it is short.
   Missing bridge data must never imply unlimited bridging.
3. **Apply exceptions.** Default to automatic detection. Allow force or
   block on native faces, with a manual-only mode. Resolve selections through
   face ancestry after regeneration. Flag ambiguous replacements, conflicting
   rules and any unsupported islands left by a block. Keep exceptions tied
   to contacts so that editing one removes any now-unused base underneath.
4. **Route to a base.** Start with straight, contour-fitting supports from
   the plate. Offer a regular grid for broad roofs. Propagate required
   footprints downward, subtracting occupied regions with XY clearance at
   each layer. Check reachability from the plate upwards as well. If the
   route ends on the part, report the affected contact unless the user
   enables roots on the model. In that case include a bottom interface.
   Keep enclosed cavities free of breakaway support. Flag unprintable roofs
   for review. A connected air path alone cannot prove removability.
5. **Generate paths.** Use a sparse supporting base, denser contact layers
   and independently controlled upper and lower gaps. Quantize gaps to the
   actual layer schedule and show the effective values. Check base footprint,
   minimum printable width and each new support layer's own support. Report
   unresolved contacts before export. Show supports separately from the
   object's paths in the layer preview, mass estimate and material totals.
6. **Extend later.** The same contact map can seed organic branches. Carry
   feasible regions downwards with limits on lateral displacement, branch
   radius and obstacle clearance. Merge only where the combined branch fits
   and reaches an allowed root. A hybrid can use a flat interface for a broad
   roof with branching trunks below it.

Internal infill already creates real cavities in the Body. Preserve all
inner loops and keep process fill inside the sliced material. For a Body
with designed ribs, propose solid deposition of those ribs and the shell.
Check for narrow walls and unsupported cell roofs. Report them instead of
filling the void or hiding a missing wall. A bridge check across a cell uses
the same profile limits as a bridge over an exterior opening.

### Acceptance examples

| Input or edit | Expected observation |
|---|---|
| Two Bodies, switch active Body and rename the source | The same selected Body prints. Deleting it leaves the setup unresolved. |
| Reorient a bracket from standing to flat | Its CAD position stays fixed. The plate coordinates and support requirements change. |
| An anchored bridge beside a cantilever of equal length | Only the anchored span is eligible for the bridge exception. |
| A roof above an obstructing ledge | Plate-only mode shows any unreachable area. Model roots require an explicit choice. |
| Closed honeycomb, through hole and a user-added boss | Cavities remain empty, the bore stays open and the boss contributes to the layers. |
| Change pitch, layer height, cooling or material | Invalidate dependent paths and estimates. Recheck affected contacts on explicit calculation. |
| Toggle the machine, scrub playback, accept unchanged settings | Zero slices and no new Undo entry. |

Measure opening, first preview, changed and unchanged confirmation, slicing,
support generation, seek and export separately. Compare the deposited
volume and path classification after save/reopen, Undo/Redo and recalculation.
Use private draft overlays while editing. A stale calculation remains
inspectable and cannot be exported as current.

## What belongs where

* **Part and CAM** own the print job. Select a native Body by identity and
  orient it on the bed. The job needs the source identity, the build transform,
  the material and process settings, the machine profile and the generated
  G-code. Keep enough profile data to regenerate independently of the library
  machine. Agree the native storage contract before implementing it.
* **Mechanisms** owns the optional machine simulation. Build the printer as
  a normal library Assembly with joints, drives, travel limits, the bed
  coordinate system and the nozzle tip. Bind motion by stable identities.
  Keep the machine's geometry and motion definition in its own Assembly.
  Reuse [motion programs](20261216-mechanism-program.md) and their transient
  playback. Exiting simulation restores the construction pose.
* **The printer connection** is optional. Start with read-only observation.
  The local job must work without a connected device, a cloud account or an
  installed machine Assembly.

## Calculation and playback

The primary CAM preview is a model of the planned deposit. The design Body
supplies the target shape. The print model represents the roads laid down
up to the current time, with their widths, heights, roles and palette entries.
Pausing partway through a layer exposes internal walls, infill and support.
Generate display geometry on demand from the same ordered motions that drive
the machine preview and postprocessor. Label this a prediction. It cannot
measure actual bead dimensions, fusion or warping.

1. Reuse the published Body and author the job in CAM. An explicit calculation
   intersects the Body with layer planes at a declared tolerance, builds closed
   contours and holes, and generates walls, fill, support, travel and extrusion.
   The existing [CAM program](../../cpp/modules/cam/include/zima/cam/program.hpp)
   provides units, motion and block concepts. Additive paths also need extrusion
   state, retraction, layer identity and thermal commands.
2. Keep the calculated result tied to its exact source revision and settings.
   On a relevant edit, retain the previous preview with an out-of-date status.
   Require explicit recalculation before exporting current machine code.
   Tab activation and switching machine visibility should do no slicing.
3. Use a single timed nozzle path relative to the bed. Draw the deposited
   material in bed coordinates. A moving bed carries the workpiece with it.
   Travel moves leave no material. A machine profile supplies firmware dialect,
   units, motion and extrusion modes, axis limits, homing and tool offsets.
4. Load the library Assembly only for machine playback. Map the commanded
   nozzle-to-bed transform to its drives. Verify the resulting relative pose
   against the path. If an axis binding is lost, keep layer playback available
   and report the unsupported machine preview. Never bake printer solids into
   the Part. A machine drawing or mesh alone cannot define control parameters.

## Printer catalogue and first machine

Proposed library location: `config/lib/01-ZIMA-CAD/03-CAM/Machines/3D Printer/`,
beside Milling and Turning. Reuse the manufacturer's catalogue interaction
for browsing, preview, explicit download, local availability and update.
The [current package reader](../../cpp/app/manufacturer_package.cpp) accepts
native Parts and selected presentation files. Keep this policy for suppliers.
Give printer packages a dedicated content policy and validate the expected
size, digest, member paths, file types and dependency closure before making a
download available. Reuse the signed catalogue and verified offline cache.
Keep local variants separate from replaceable catalogue content.

* **Printer profile.** Identify model, hardware revision, usable area, excluded
  regions, axis limits, tools, nozzle choices, filament diameter, firmware
  dialect and supported output commands. A job must still slice and export
  with its agreed profile snapshot if no machine model is installed.
* **Optional machine.** Use an ordinary library Assembly with referenced
  Parts, motion axes and stable identities for bed, tip and drives.
  The first proposed test rig, **ZC Print 01**, has one X carriage, a bed
  moving along Y and a gantry moving along Z. Test that positive relative Y
  motion moves the bed in the opposite direction when the nozzle is fixed
  in Y. Put the deposited material in the moving bed frame.
* **Firmware reference.** Offer the manufacturer's download page for the
  matching device and controller. Keep firmware installation separate from
  importing a printer or running a job. A binary firmware image plays no role
  in slicing. Check the [vendor's model-specific instructions](https://help.prusa3d.com/article/how-to-update-firmware-core-one-l-core-one-core-one-indx-mk4-s-mk3-9-s-mk3-5-s-xl_453086).

### Prusa mechanism study

The initial OCCT 8.0.2 STEP transfer check covered 22 files from the
[MK3S](https://github.com/prusa3d/Original-Prusa-i3/tree/529e5ad6892ce3b25015b7cca7f0481b8335a76c/Printed-Parts/STEP)
and 35 from the [MINI](https://github.com/prusa3d/Original-Prusa-MINI/tree/853bc30c4b10190f1d669ed6d0a567e333c28f21/STEP).
These are component sets with model-specific alternatives. Keep the MINI
pinion and filament spur together for a separate transmission test.

For a first assembly study use the community Bear MK3S
[frame and bed](https://github.com/gregsaun/prusa_i3_bear_upgrade/tree/a47d56e1a1f6a1ac3e18a9e3f1fd6f9d32cd222a/cad_files)
and [X axis with extruder](https://github.com/gregsaun/bear_extruder_and_x_axis/tree/30c0817a865884998e329bfa0c34908bda9a7cea/source).
The two transfers yielded 105 and 53 solid occurrences respectively.
They have separate coordinate systems. These counts establish readable
geometry only. The assembly and motion work remains planned.

1. Work on copies. Identify the fixed frame, Y bed, Z gantry, X carriage
   and tool. Verify units and align the guide axes before adding mates.
   Keep each mate in the assembly that owns the moving component.
2. Verify each sliding degree of freedom separately. Record the nozzle
   position relative to the bed at the datum and at both travel limits.
3. Before replacing drive parts with native components, check the mating
   dimensions, tooth counts, belt pitch, screw lead and sense of motion
   for that revision. Verify the resulting linear travel per revolution
   and compare the nozzle positions again. Keep the originals for comparison.
4. Drive a short coordinated path offline. Check that the part follows
   the moving bed and that restarting playback restores the same pose.

### OpenSCAD exchange from a Part

Start with an export of a selected Body. Preserve supported dimensions,
transforms, extrusions and Boolean operations as readable OpenSCAD code.
Offer an explicitly identified triangulated `polyhedron` for unsupported
solids only with the user's agreement. Check closure, winding, scale,
volume and bounds after rendering. Keep the native Part authoritative.

For import, first inventory the modules, local includes, loops and operations
used by the MK3S source files. Parse a documented subset without executing
arbitrary scripts. Report unsupported constructs and missing dependencies
with their source locations. Never silently omit a subtraction or pretend
that a mesh restores the original parametric history.

## Print player and connection

Reuse the press brake player's layout, with machine, nozzle, material and
process controls alongside a view with playback, layer stepping and optional
machine display. The player may be opened before Supports to establish the
profile. Revalidate the plate and affected paths on a profile change. An
explicit calculation produces the timed plan. Generate G-code with a dialect
adapter and associate the final bytes, job revision and profile identity.
Preview the effective commands after coordinate rounding, extrusion modes
and start/end sequences. Reject unhandled commands that affect the preview.

| Action | Behavior |
|---|---|
| Play in ZC | Offline replay with local pause, seek and reset. No printer connection or transmission. |
| Send to printer | Transfer the verified file to the selected device. Finish without starting it. |
| Print and follow in ZC | Confirm the device and matching job, request one start and wait for acknowledgement of the running job before following progress. |

Offer a separate Connect action. Start with read-only observation, using
[PrusaLink](https://help.prusa3d.com/article/prusa-connect-and-prusalink-explained_302608)
on compatible network printers. Other adapters could target
[Moonraker](https://moonraker.readthedocs.io/en/latest/external_api/introduction/)
or a printer hosted by [OctoPrint](https://docs.octoprint.org/en/main/api/connection.html).
Discover available capabilities per device. Keep credentials outside the
model and downloaded printer definitions.

Use the printer's job state and progress as the playback clock in live mode.
Validate file identity before mapping a reported command or byte offset to
the plan. Queued instructions may be ahead of execution. A percentage alone
supports a progress estimate only. Pause live playback on a reported pause.
Local inspection must never send a printer command. On disconnect, mark
telemetry stale and stop advancing live playback. Query job identity and
state after reconnect, including when a start response was lost. Never
blindly retry a start, assume a stop, or attach to another job. Exercise
these transitions with a simulated endpoint before connecting a machine.

Provide explicit **Pause print**, **Resume print** and **Cancel print** for
adapters that support them. [OctoPrint job operations](https://docs.octoprint.org/en/main/api/job.html)
and [Moonraker printer administration](https://moonraker.readthedocs.io/en/latest/external_api/printer/)
expose separate actions. Request the intended state explicitly, avoid a
toggle and disable duplicate requests while awaiting confirmation. Require
confirmation for cancellation. Reconcile a timeout with device status before
offering another action. Never equate pausing playback with a paused machine.

## Connecting firmware

For a Prusa prototype, [PrusaLink's status schema](https://github.com/prusa3d/Prusa-Link-Web/blob/master/spec/openapi.yaml#L1245-L1255)
limits X and Y reports to stationary periods. [Buddy firmware](https://help.prusa3d.com/article/buddy-firmware-specific-g-code-commands_633112)
also documents a position query. Check the actual firmware version, timestamps
and response semantics on the chosen machine. Keep programmed position,
controller-reported position and independent measurements distinct. A delayed
status report cannot verify continuous motion or physical clearance.

## Offline playback study

The [CAM timeline](../../cpp/modules/cam/include/zima/cam/print_playback.hpp)
accepts linear moves grouped by layer in the plate coordinate system.
Each move carries its endpoint, feed in mm/min, role, bead width and explicit
deposited volume. The planner owns the flow model. The first implementation
uses constant speed within each move. Real machine time will also depend
on acceleration, temperature waits, extrusion preparation and controller
behavior. No device commands or native document fields are involved.

### Player design

Open the print job under CAM by double-clicking it. Use the same
[transport controls](../../cpp/app/playback_controls.hpp) and two-pane layout
as [press brake simulation](../../cpp/app/press_brake_command.cpp). The left
side shows the selected Body and its revision, plate, machine, nozzle, filament,
layer height and support settings. The right side displays the active layer,
time, nozzle coordinates relative to the plate and deposited material.
Offer three views of the same instant.

| View | Geometry and interaction |
|---|---|
| Machine | Show the stationary frame, traveling bed, gantry and carriage. Keep the deposited part and supports attached to the bed. |
| Part | Hold the bed fixed. Follow the moving tip and retain the same deposited prefix. Allow hiding supports without changing their mass or the time. |
| Layer | Look down local Z. Distinguish walls, fill, bridges, support and interface. Show the current travel as a dashed line. Scrubbing back removes later paths. |

Use the shared normalized slider for coarse navigation. Layer stepping uses
the exact layer index, even for jobs with more layers than slider positions.
Pause on a seek or step. Stop returns to the initial tip and empty bed.
Reaching the end holds the final pose. Start from that pose restarts at zero.
Change playback speed by scaling elapsed wall time since the last clock
anchor. Changing views, speed or visibility leaves the program intact.
Camera interaction must never command a drive. A missing machine model
leaves the Part and Layer views available.

| Event | Calculation and publication |
|---|---|
| Open a job or return to its tab | Reuse the published result. Opening the player never slices or starts a printer. |
| Edit the Body, plate, profile or support contacts | Keep the old preview identifiable by its original revision. Mark affected geometry and downstream results stale. |
| Calculate | Capture the exact Body identity, input generation, placement and settings. Publish the entire new plan after successful validation if the inputs still match. Retain the old plan on failure or cancellation. |
| Seek, step, pause, replay or change view | Update only the playback cursor, transient deposit and optional machine pose. Preserve the document revision and Undo stack. |
| Close the player | Release presentation buffers, restore the construction pose and keep the calculated job. |

### Time and coordinate checks

The [compiler](../../cpp/modules/cam/src/print_playback.cpp) stores one end
time and cumulative part and support volumes per segment. The first segment
of each layer gives direct access to its start. At time `t`, binary search
selects the first segment ending strictly after `t`. Interpolate its tip
and volumes from the previous endpoint. A shared endpoint starts the next
segment at zero fraction. The last endpoint remains fully deposited.
Draw only completed roads and the current partial road. Travel deposits
nothing. This takes linear preprocessing, logarithmic time per seek and
constant time per layer lookup. Reject non-finite quantities, non-increasing
times, invalid layer order, off-plane deposition, travel with extrusion and
roads extending outside the rectangular envelope by half their width.
This check covers the planned lines only. It cannot certify machine clearance.

For ZC Print 01 let the nozzle's fixed machine Y be 56 mm. At relative tip
`(x,y,z)`, the carriage tip is `(x,56,z)` and the plate origin is
`(0,56-y,0)` in machine coordinates. Their difference must recover the
requested tip. A 20 mm increase in relative Y moves the bed by −20 mm.
Place all deposited roads under the moving bed transform exactly once.
The eventual mechanism adapter must verify the same equation against the
actual tool and plate frames after applying the machine calibration.

### Reproducible sample

Build and run `zima_cpp_print_playback_tests`. The optional `--fixture`
argument emits the two test trajectories as compact JSON for inspection.
It is a disposable fixture, separate from the native job and printer code.
The [fixture](../../cpp/tests/print_playback_tests.cpp) defines an analytic
112 × 26 × 52 mm bracket on a 160 × 112 mm plate. Both feet are 24 mm wide
and 40 mm high. A 12 mm roof spans a 22 mm opening and projects 42 mm
beyond the second foot. The sample assumes the bridge has already qualified.
Only the projection receives breakaway support. Use one spool, a 0.5 mm
road width and a 0.25 mm layer height. The rectangular flow approximation,
motion speeds and support pattern are illustrative inputs.

| Pose | Expected transitions |
|---|---|
| Upright | 208 layers. Sparse support through layer 157, dense interface at 158 and 159, one layer of clearance at 160, 52 bridge spans on layer 161. |
| On its side | 104 layers. The broad side touches the plate. The opening remains empty with no support or bridge moves. |

The tests also shorten the roof by 10 mm, recompile both poses, verify
decreased part volume and check that the original plan remains unchanged.
They evaluate 100,000 nonsequential time samples per pose. Timing covers
compilation and cursor lookup with pose checks. It excludes slicing, mesh
preparation, rendering and actual printer communication.

### GPU workload

Pack each depositing move into two four-float vertex attributes once. Reuse
one unit solid for every instance, stretching only the last road to its
current fraction. A horizontal cut at a layer boundary uses the smaller
of the cursor count and the layer's final road count (`through_layer`).
When the cut hides the active road the last retained road is complete.
Travel still animates the printer and adds no instances. The plate transform,
instance count and partial fraction can change without rewriting that buffer.
Keep the source B-rep unchanged and avoid a second solid for the deposit.

One Windows x64 Release run measured the following offline inputs. Buffer
sizes count only packed road attributes. The CPU timeline, GL driver,
framebuffer, rendering time and printer are outside those byte counts.

| Pose | Moves | Roads | Bytes | Pack time | 100,000 seeks with pose checks |
|---|---:|---:|---:|---:|---:|
| Upright | 18,823 | 10,699 | 342,368 | 0.16 ms | 15.50 ms |
| On its side | 15,708 | 8,738 | 279,616 | 0.16 ms | 15.91 ms |

## First desktop demonstration

Change a dimension on a bracket, regenerate and compare two layer sections.
Scrub the program once with the printer library unavailable, then show the same
job on a moving machine. Check that the part follows the bed, that the nozzle
tip follows the commanded path and that the program stays identical when the
machine display is toggled. Test pause, seek, reset, invalid travel, a missing
assembly, a lost Body reference, save/reopen and Undo/Redo. Keep the first
demonstration offline.
