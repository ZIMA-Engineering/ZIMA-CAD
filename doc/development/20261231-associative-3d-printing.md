# Associative 3D printing in ZIMA-CAD

Status on 2026-12-31. The [filament library](#filament-library) and
[Internal infill](#internal-infill-as-a-body-feature) are available in the
Part workspace. The print job, slicing, G-code and printer control sections
describe future work. The initial target is a single-nozzle filament printer.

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

## Connecting firmware

For a Prusa prototype, [PrusaLink's status schema](https://github.com/prusa3d/Prusa-Link-Web/blob/master/spec/openapi.yaml#L1245-L1255)
limits X and Y reports to stationary periods. [Buddy firmware](https://help.prusa3d.com/article/buddy-firmware-specific-g-code-commands_633112)
also documents a position query. Check the actual firmware version, timestamps
and response semantics on the chosen machine. Keep programmed position,
controller-reported position and independent measurements distinct. A delayed
status report cannot verify continuous motion or physical clearance.

## First demonstration

Change a dimension on a bracket, regenerate and compare two layer sections.
Scrub the program once with the printer library unavailable, then show the same
job on a moving machine. Check that the part follows the bed, that the nozzle
tip follows the commanded path and that the program stays identical when the
machine display is toggled. Test pause, seek, reset, invalid travel, a missing
assembly, a lost Body reference, save/reopen and Undo/Redo. Keep the first
demonstration offline.
