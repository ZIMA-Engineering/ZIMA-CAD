# Welds in Assemblies

## What works now

The ISO 2553 symbol family includes fillet, square butt, single-V, single-bevel
and resistance spot and seam indications. The [symbol guide](SYMBOLS_USER_GUIDE.md#resistance-spot-weld)
describes full-size spot rows and [intermittent weld segments](SYMBOLS_USER_GUIDE.md#intermittent-welds-in-an-assembly-sketch)
in Assembly Sketches. The native circles and line segments use the existing
file format and can be edited independently. They do not create an
associative joint, a manufacturing procedure or solver constraints.

## Creating a 3D weld

In the active Assembly, choose **Weld**. In **Weld representation**, choose
**Weld symbol (ISO 2553)** to open the existing symbol and attachment
editor, including resistance spot and seam variants. This creates an indication
with zero added mass. For a joint, keep **3D weld** and pick one
support face on each of two Part occurrences. You can also pick a specific
copy of a Part in a pattern owned by the active Assembly. Use the eye to inspect a face or
click its field to replace it. The wire shows the pending shape. Only
**OK** commits a joint. To edit it, right-click the weld in the Tree and
choose **Properties**. The Tree also offers suppression, restoration and removal.

For a straight fillet, enable **Allow straight edge selection** to start with an edge.
Confirm the supporting faces if the edge has more than one possible joint.
The weld keeps the original support references. Selecting a weld in the View
or Tree highlights its wire and selects the same weld in both places.
Enable **Place an ISO 2553 symbol after OK** to open the symbol editor with
values from the new joint. The symbol is a separate, editable indication.
Cancelling its placement leaves the weld in place. Later changes to the weld
do not update the indication.

* For a **fillet weld**, pick faces meeting along one straight line. Enter
  the effective throat **a**. On a right-angle joint the legs have equal length. The material side
  comes from each face's orientation on its final solid.
* For a **rib on a cylinder**, pick a rib flank parallel to the cylinder
  axis and the outer cylindrical face. The deposit follows the cylinder.
  A flat rib end can touch the crown yet leave clearance at the two flanks.
  For a centred 10 mm rib tangent to a cylinder of radius 62 mm, the flank
  gap is `62 − √(62² − 5²)`, about 0.202 mm. The computed gap must be
  smaller than **a**. Check manufacturing limits separately.
* For a **double-sided fillet**, use **Add segment** to pick the other
  flank on the same pair of Parts. For a **double bevel**, select the
  straight land first, then the first bevel. Add the opposite bevel on
  the same land. The command checks the common span and opposing openings.
  The two bevels can have different depths. The symbol editor chooses
  the two-sided variant when both sides form one joint.
* A flush single bevel on a bent sheet may follow a continuous chamfer
  through a bend. Pick its common straight land and the chamfer. The
  cylindrical bend can produce a conical bevel between planar flanks.
  The combined deposit must form one valid solid.
* For a **square butt weld**, pick parallel opposing faces separated by a
  positive gap. Their projected overlap must be rectangular with a unique
  longer edge. The longer dimension sets the seam length. Enter the fill
  depth across the shorter dimension. **Fill from the other side** swaps
  the starting rim. The command does not machine a gap or prepare bevels.
* For both types, leave reinforcement at zero for a flat surface. A positive
  value specifies the sagitta of a convex circular arc. Choose the filler
  material in the material library. Check its displayed density.
* Clear **Full length** for a partial or intermittent weld. Choose the first
  end, centre or second end. End offsets are measured inwards. Centring keeps
  the whole run centred on the joint after regeneration. For separate welds,
  the start-to-start pitch must exceed segment length. Two 10 mm segments at
  a 20 mm pitch cover a 30 mm span with a 10 mm gap. On a centred 75 mm seam,
  each end is 22.5 mm from the nearest segment.

* For a **resistance spot weld**, pick two opposite, touching planar
  sheet faces. Set the diameter and number of spots. For a row, set the
  centre pitch and angle in degrees. **Row centre X** and **Row centre Y**
  offset the middle of the row from the area centroid of the face overlap.
  The X direction follows the first Part's projected X axis, using its Y
  axis when necessary. The first face's outward normal defines positive
  rotation by the right-hand rule. Check the preview circles. Each disc
  must fit inside both trimmed faces, clear of holes and other spots.
  The joint connects existing material and adds no mass or filler.

* For a **resistance seam weld**, create an Assembly Sketch in the plane
  where the two sheets touch, before creating the weld. Draw a single
  connected, unbranched path of line segments and circular arcs. In the
  weld editor, pick both opposing planar faces, choose that Sketch in
  **Seam path** and enter the full **Seam width**. Inspect the path with
  the eye. Each arc radius must exceed half the width. The preview
  shows individual strokes. Confirm to merge them into one contact.
  The entire strip, including its round ends, must lie on both faces,
  clear of holes and other resistance contacts. Recheck the joint with
  **Regenerate** after an edit or a source replacement.

For deposits the operation checks the entire contact strips and rejects metal crossing
existing solids. For a failed calculation, adjust the inputs or cancel.
Confirming the same failure twice retains an unresolved definition for
repair. A missing support retains the last valid guide. After editing a
source Part, use **Regenerate** in the Assembly. Check the Tree before
using mass properties. A suppressed weld contributes nothing. An active
unresolved weld prevents reporting a complete mass.

The Assembly owns the weld, its density snapshot, exact calculated shape,
and volume integrals. The source Parts are unchanged. The deposit adds
mass, first moments and inertia without creating a component or BOM row.
The ochre display colour identifies deposited material. Sketch indications
remain independent and contribute no mass. A 3D weld is available to FEM
studies in its owning Assembly. Creating it leaves existing studies,
drawing annotations and welding procedures unchanged.

## Limiting a continuous straight weld

Keep **Full length** selected and enable **Weld limits**. Select the
**Start limit**, **End limit** or both. An empty field leaves that end
at the natural end of the joint. Clear the row to replace the reference.
The eye inspects the chosen geometry independently. Each end can use a
different Part, including a different member of the same pattern.

* A **planar face** uses its supporting plane. With **Trim start to face**
  or **Trim end to face** selected, this plane cuts the whole deposit.
  Clear the checkbox to keep a square cut at the same root intersection.
* A **vertex** projects orthogonally onto the root axis.
* A **straight edge** uses the point on the finite edge closest to the
  root axis. Choose a vertex instead if the edge is parallel to that axis.

The start must precede the end on the original straight run. For both
sides of a rib, one physical plane cuts both deposits, even when their
travel directions differ. The cut only removes material. It cannot extend
a joint past the available supports. Circular paths, chains around corners,
intermittent runs, complete butt end fills and resistance joints use their
own end conditions.

Moving a reference changes the result on regeneration. If an occurrence
or copy disappears, the definition and last valid frame remain available
for repair. Restore the reference and regenerate or replace it in
**Properties**. A limiting Part contributes no additional FEM bond.

## Connecting Parts through a weld in FEM

1. Activate the Assembly containing the weld and create or edit an Assembly
   FEM study. Under **3D weld connections**, check the weld number, type,
   material and pair of supporting faces. The list identifies each face on
   its Part occurrence.
2. Select the weld. The dialog adds the two supporting Bodies if needed.
   A selected whole Part already includes its resulting Bodies. Clearing
   a weld leaves the Bodies available for other connections and conditions.
   Remove any full bonded connection between the same two Bodies. Otherwise
   the bond would transfer loads directly across the unwelded interface.
3. For deposited metal, check the displayed Young's modulus in MPa and Poisson's ratio. The
   study stores these constants when you select the weld. A material change
   on the weld requires clearing and reselecting it. Use the same steps to
   refresh constants after editing a material in the library.
4. Confirm the study, apply supports and loads to the Parts, generate a
   volume mesh and solve. After editing a Part, regenerate the Assembly
   before generating a new mesh. Repair or deselect an unavailable weld.

Both flat and convex fillet and square butt deposits participate as real
elastic solids. Each segment shares mesh nodes with each Part only on the
two contact regions. Simple straight runs use strips. Inclined limits,
curved supports and grooves use intersections of the exact deposited
solid with the trimmed joint faces.
The mesher checks coverage of the selected interfaces,
including the midside nodes of quadratic elements. The rest of the touching
Part surfaces stay independent. A weld symbol or Sketch line has no solid
and cannot transfer load. Welds inside a subassembly belong to studies
defined there.

For a **resistance seam**, include both sheets and the weld in Solid FEM.
The mesher uses the union of planar strokes offset by half the width on
each side of the path. Only that patch is bonded. Avoid adding a separate
bond across the whole overlap. An isolated straight path of length 24 mm
and width 4 mm has contact area 96 + 4π mm². Like a spot, the interface
adds no mass. The ideal bond does not predict weld failure or residual stress.

Assembly payload 83 accepts a seam record with version 1 and the persistent
Sketch ID. The existing size field stores full width. Reopening retains the
last outline. The exact FEM patch can be rebuilt from the Sketch and faces.
Older weld kinds omit the seam record. Use a build supporting seams to
open files that contain this type.

For a resistance spot joint, the mesher partitions the interface along
the circles. Only nodes on the two matching disc patches are shared,
including midside nodes. Both sheets retain their own elastic constants.
There is no third Body. A symbolic circle alone does not join any nodes.

This linear elastic model assumes perfect adhesion on the selected patches.
It does not model sliding, gap closure, failure, residual stress or
heat-affected zones. Check mesh convergence before interpreting local
stresses, particularly at sharp toes and roots.

### Worked example

For a right-angle joint with a 300 mm seam, choose **Fillet weld** and
S235JR at 7,850 kg/m³. Set **Throat a** to 4 mm and **Reinforcement** to
zero. Clear **Full length** and enter a 25 mm offset, a 40 mm segment
length, a count of 4 and a 70 mm pitch. The resulting deposits start at
25, 95, 165 and 235 mm. Both end margins are 25 mm. The flat section has
an area of 16 mm², so the four segments occupy 2,560 mm³ and add 20.096 g.
Changing only the material reuses the solid and updates the mass.

### File compatibility

Assembly format 52 introduced deposits in payload 66. Format 53 stores the
selected weld IDs, material names and elastic constants per study in
payload 67. Format 54 (payload 68) adds resistance spot joints and their
selection per study. Conversion preserves earlier deposit selections.
Studies predating format 53 start with no welds selected. Only explicit Save
or Save As writes the new format. Format 55 (payload 69) added [sketch frame inputs](FEM_STATUS.md).
Payload 83 supports versioned optional references. A missing copy path
means a direct Part. Missing end references preserve the natural ends.
Version 1 limits use an inclined plane and version 2 distinguishes a
square cut at a plane, a straight edge or a vertex. The last valid planes
are repair data. Regeneration resolves the native subshapes again.
The double-bevel and cylindrical rib extensions carry separate version
markers. Keep copies for collaborators
using older releases.

The native `zima_cpp_assembly_weld_tests` check covers the worked example,
convex sections, butt fills from both rims, repeated subassemblies,
interference, loss and repair of a support, suppression, persistence and
Undo/Redo. The `zima_cpp_assembly_weld_ui_contract` check exercises the
dialog, face picking, rollback, confirmation and explicit regeneration.
Set `ZIMA_WELD_TEST_OUTPUT` to an empty directory when running this GUI
check to retain the sample Assembly, its two Parts and the screenshots.
With FEM enabled, the check also saves `WELD-FEM.asmz`, a plate and rib
with four fillet segments, a fixed base and a 1 MPa pressure on the rib.
The companion `zima_cpp_fem_assembly_calculation_tests` check compares
end displacement and reactions with an axial three-material model and
checks that the gaps in an intermittent fillet remain independent.
The GUI fixture also writes `SPOT-EXAMPLE/SPOT-FEM.asmz` with two 2 mm
sheets, a 40 × 40 mm overlap, four 5 mm spots at 10 mm pitch, a fixed
base and 0.01 MPa pressure. The calculation tests verify equilibrium
and separation outside the discs for linear and quadratic tetrahedra.

## Further design work

The next stage would extend the shared 3D weld editor. Selecting the joint
type would change the required references and section illustration.
A solid may also supply the associated drawing indication. Generating a drawing
must never create a second mass contribution.

| Type | Inputs from the active Assembly | Geometry to inspect |
| --- | --- | --- |
| Fillet | Two sets of supporting faces, side, effective throat a or leg z | Common trimmed route, both toes, root and flat or convex face |
| Butt | Opposing prepared faces, root edges and closing limits | Actual groove, root opening, extent and optional reinforcement |
| Resistance spot | Two overlapping sheet faces and additional centres from Sketch points or circles | Diameter at the interface, centres and actual contact discs |

Use the shared reference table, wire preview, eye, replacement and cancellation.
No independent container origin is necessary. A face reference consists of
the source document, occurrence path, owner and exact support identity.
Do not write a feature into either source Part. Resolve geometry in the
immediate owning Assembly. An ambiguous intersection requires a branch pick.
A missing or shortened support must keep the last valid position for repair
and invalidate the dependent result. Never migrate to a nearby edge silently.

### Dimensionable locations

The path can follow a shared edge, an exact intersection of selected faces,
or a selected open Sketch chain. Validate a sketched path against the joint
before allowing a 3D calculation. Keep one selected direction, start station
and branch. Each element owns permanent endpoint IDs. A dimension attached
to a removed element becomes unresolved. Reordering or shortening the series
must never reassign such a dimension by display index.

For a route of arc length L, a first offset b, n elements of length l and
centre pitch p, element i occupies the closed interval
`[b + i p, b + i p + l]` for i from zero through n−1. The occupied span is
`(n−1)p + l`, the clear gap is `p−l` and the deposited length is `n l`.
For a centred pattern set b to half the unused length. For a terminal margin
subtract both the span and margin from L. Reject overrun, overlap, zero
length and non-integral count. A single element requires no pitch.
Dimension the true curve length separately from a projected chord.
A drawing field that expects the clear gap must never receive the pitch.

Example in mm on a 300 mm seam with four 40 mm elements at 70 mm pitch,
centred. The intervals are 25–65, 95–135, 165–205 and 235–275. Both margins
are 25, each gap is 30 and the total deposited length is 160. Show solid
Sketch segments only on these intervals, with selectable endpoints even
when only the indication is requested.

For resistance spots the pitch measures centre to centre. Four 5 mm spots at
30 mm pitch span 90 mm between outer centres. Check that the *entire* disc of
each spot lies in the shared trimmed contact area, accounting for holes.
A groove weld, an all-around indication and a plug weld in a hole describe
different joints. Do not cut holes for resistance spots.

### Material, appearance and analysis

* An indication contributes zero volume and mass. A 3D deposit belongs to
  the Assembly and needs a material with a known density. Sum its actual net
  volume times its density only once, also in nested or repeated Assemblies.
  Preserve the existing unknown-mass state for missing data. No additional
  Part, countable component or BOM row is required.
* An equal-leg flat fillet at 90 degrees has section area `z²/2 = a²`.
  For a straight constant section with a = 4 mm, the 160 mm example gives
  2560 mm³ and 20.096 g at an illustrative density of 7850 kg/m³. Use this
  as a test oracle only. Convex sections, trimmed ends and nonuniform groove
  fills require the actual solid volume after excluding parent material.
* Resistance welding fuses existing sheet material. An optional nugget
  visualization may identify the fused zone, but adds no filler mass.
  [TWI explains the process](https://www.twi-global.com/technical-knowledge/faqs/what-is-spot-welding).
* Use a distinct optional bead colour. Map any decorative texture along the
  path only at rendering time. It must not change mass, measurement,
  selection, contact geometry or calculation tolerances.
* Extend FEM connections to future joint types only after their actual
  contact patches and material assumptions have been validated.

### Process information and drawings

Store the process number separately from type and shape. Offer a project
procedure identifier and revision, position, preparation and quality
requirement as optional metadata. Neither these fields nor preview presets
qualify a weld or select fabrication settings.

| Information | Basis and scope |
| --- | --- |
| Drawing indication and dimensions | [ISO 2553](https://www.iso.org/standard/72740.html). Keep the existing system A convention. |
| Process | [ISO 4063](https://www.iso.org/standard/75108.html). Examples include 21 for resistance spot welding, 111 for manual metal arc, 135 for MAG with solid wire and 141 for TIG with solid filler. [Process examples](https://www.twi-global.com/technical-knowledge/job-knowledge/welding-and-joining-process-classification-001?vAction=swpTextOnly). |
| Position and steel preparation | [ISO 6947](https://www.iso.org/standard/72741.html) and [ISO 9692-1](https://www.iso.org/standard/62520.html) for applicable steel processes. |
| Quality level | [ISO 5817](https://www.iso.org/standard/80209.html) covers specified fusion welds in steel, nickel, titanium and their alloys. Do not apply it to a resistance spot by default. |
| Arc procedure and qualification | [ISO 15609-1](https://www.iso.org/standard/75556.html) for the WPS and [ISO 15614-1](https://www.iso.org/standard/51792.html) for procedure tests within its material and process scope. |
| Resistance welding | [ISO 15609-5](https://www.iso.org/standard/53804.html) for the WPS, [ISO 15614-12](https://www.iso.org/standard/79821.html) for procedure testing and [ISO 14373](https://www.iso.org/obp/ui?_escaped_fragment_=iso%3Astd%3Aiso%3A14373%3Aed-3%3Av1%3Aen) for applicable low-carbon steel sheet joints. |

These references identify relevant standards by their published scope.
Verify the governing edition, amendments, material, thickness and customer
requirements before implementing compliance checks. No process parameters,
allowable stresses, acceptance thresholds or certification claims follow
from the examples above.

### Comparable CAD workflows

[Inventor](https://help.autodesk.com/cloudhelp/2026/ENU/Inventor-Help/files/GUID-019B1B74-A92A-4761-BA4B-58A4583B1FDC.htm)
uses face sets and adjustable extents. [SOLIDWORKS](https://help.solidworks.com/2025/English/SolidWorks/sldworks/HIDD_DVE_COSMETIC_WELD_BEAD.htm?id=d451f9d5bc7542a19e9295f6e4771e4c)
separates path selection from intermittent bead spacing.
[Creo](https://support.ptc.com/help/creo/creo_pma/r12/usascii/welding/About_Spot_Welds.html)
supports explicit points and rows defined by a direction and pitch.
These workflows motivate deriving ordinary seams from faces while retaining
Sketch input for dimensioned positions and irregular point patterns.

### Acceptance gates for the associative command

Verify each joint on both sides, reversed routes, oblique and rotated
occurrences, gaps and holes, source replacement, suppressed inputs, nested
ownership and part edits followed by explicit regeneration. Check exact
net volumes, contact sets and reference continuity across Undo/Redo and
native save/reopen. Use one rollback scene and private wire previews.
Unchanged OK and Cancel must create no geometry or history. Changes to
persistent Assembly definitions need a versioned conversion and the native
template and compatibility checks before shipping.
