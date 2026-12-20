# Welds in Assemblies

## What works now

The ISO 2553 symbol family includes fillet, square butt, single-V, single-bevel
and resistance spot indications. The [symbol guide](SYMBOLS_USER_GUIDE.md#resistance-spot-weld)
describes full-size spot rows and [intermittent weld segments](SYMBOLS_USER_GUIDE.md#intermittent-welds-in-an-assembly-sketch)
in Assembly Sketches. The native circles and line segments use the existing
file format and can be edited independently. They do not create an
associative joint, a manufacturing procedure or solver constraints.

## Proposed Weld command

The following is a design for the next stage. Use one Properties window for
creation and editing. Selecting the joint type changes the required references
and the section illustration. Show **Indication** and **3D weld** as alternatives.
A solid may also supply the associated drawing indication. Generating a drawing
must never create a second mass contribution.

| Type | Inputs from the active Assembly | Geometry to inspect |
| --- | --- | --- |
| Fillet | Two sets of supporting faces, side, effective throat a or leg z | Common trimmed route, both toes, root and flat or convex face |
| Butt | Opposing prepared faces, root edges and closing limits | Actual groove, root opening, extent and optional reinforcement |
| Resistance spot | Two overlapping sheet faces and centres from Sketch points, circles or a pitched row | Diameter at the interface, centres and actual contact discs |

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
* Offer explicit FEM connectors derived from individual validated patches.
  Leave gaps, suppressed items and non-contacting regions free. Sketches
  and annotations alone must never tie entire sheet faces. The user must
  choose the analysis model and inspect its support and assumptions.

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
