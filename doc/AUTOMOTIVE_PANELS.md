# Automotive panels and blank estimation

## Current command boundary

**Sheet Metal → Sheet from Surface** uses the calculated face or its sewn
shell in the active Body. It takes the initial gauge from Sheet Metal
settings. Pick the side that puts material inside the vehicle. The default
is the second side of the oriented surface. A reversed source can require
the first side. The selected design skin remains a boundary of the panel.
Symmetric offset remains available in ordinary Surface Thickening. The
panel records its chosen gauge, side and source in the native Part. Check
the offset for self-intersection at tight corners. A thickened panel alone
does not define a neutral development or an exact tooling surface.

**Sheet Metal → Panel hem** adds a separate history feature to the active
solid. Pick the outer skin, then a boundary edge belonging to that face.
The two inputs define the frame. There is no placement step or separate
path to maintain. Selecting a different skin resets the edge in the draft.
The command excludes parameter seams and checks the actual coedge in the
calculated solid on confirmation. Losing either reference requires repair.

The section is normal to the tangent of the edge. At each station the
positive X direction points into the panel in the tangent plane of the
outer skin. The positive Y direction points through the gauge. Opening
measures the turn from the outward extension of the skin into the material
side. At 90° the straight land is locally perpendicular to the skin.
Set the gauge, developed length and inside gap at closure. The initial
gauge comes from Sheet Metal settings. The existing Bend command and its
simple Hem option retain their own behavior.

| View and Family value | Operation | Shape |
| --- | --- | --- |
| 1 | Open flange | Adjustable turn greater than 0° and less than 135°, initially 90° |
| 2 | Pre-hem | 135° turn |
| 3 | Closed return | Parallel bearing, with a flat, wedge or rope nose |

In Properties, click a section image or choose a stage from the list.
The two controls share one draft. OK calculates the new shape and Cancel
discards the draft. Clearing the edge keeps the skin selected. Clearing
the skin clears both references. In View, double-click the displayed
stage number and select the new stage to commit it in one step.

Use the unitless Family Table parameter `parameter:hem_stage` for the
three positions. The other dimensions are `thickness`, `hem_length`,
`hem_clearance` and `hem_angle` (opening angle in degrees for state 1).
The other states preserve this setting. The hem owns its section.
The native Part stores `panel_hem` on a Surface Thicken feature with the
source face and edge identities. Straight planar edges use a prism.
Circular rims on matching rotational supports use a revolution. Other
rails require a sweep that follows the support normal. A fixed world
direction cannot replace a missing surface frame.
Part envelope 75 / payload 98 adds this record and the optional
`sheet_panel` flag. Earlier inputs acquire no hem and retain ordinary
thickening semantics. Only explicit saves write the new version.

The section is an ideal constant-gauge strip. For gauge t and gap g, the
inside nose radius is 0.50g (flat), 0.27g (wedge) or 0.77g (rope). These
are modeling choices. In the closed wedge and rope, tangent shoulders at
145° and 210° respectively return to a horizontal land via a second arc
of inside radius 0.10g. Each arc consumes its mid-thickness radius times
its turning angle in radians. The remaining length forms the straight
runs. Increase the developed length if there is no room for a positive
land. For a straight rail, 12 mm × 0.7 mm × 100 mm gives 840 mm³ in all
nine cases. The section calculation does not predict strain, corner relief
or springback. Inspect the result along a curved rail for local interference.

## Manufacturing sequence for the complete closure

1. Approve the visible styling skin and its seam quality using
   [Surface continuity](SURFACE_CONTINUITY.md). Derive inner panels,
   reinforcements, local offsets and the intended gap and flushness.
2. Keep the drawn panel **before trimming** as a separate upstream shape.
   Retain the scrap-side addendum, spatial trim curve, retained side,
   piercing contours, tool direction and cutting clearance. Reference
   both sides of the cut for tool design. This state precedes stage 1.
   The final silhouette, the spatial trimming line and the developed
   blank are three distinct contours.
3. Trim and pierce, then flange to the open position. Check corner relief,
   inner radii, tool access and sweep direction at each edge. Keep a
   continuous rail frame tied to the same material side through edits.
4. Apply adhesive with a defined bond line and assemble the inner panel.
   Check the inner edge setback, clearances and engagement of the
   reinforcements. Pre-hem, then close, allowing for the actual process.
   Table tools and rollers have different approaches and collision envelopes.
5. Check the finished overlap, adhesive squeeze-out, sealant access and
   closure after curing. Compare predicted springback, distortion, gap
   and flushness with measured parts before accepting compensation.

The profile is independent of the operation number. The flat return has
a parallel stack. The wedge has an inclined transition to its bearing.
The rope or droplet has a larger nose and a return towards the bearing.
A multi-bend profile needs a common neutral length and continuous offsets
at both tangencies. For a flat stack with inner gauge t and bond gaps
g1 and g2, the ideal parallel gap is t + g1 + g2. A semicircle tangent
to both inside faces therefore has radius (t + g1 + g2) / 2. This
construction cannot determine material limits or the required die radius.
The drawn addendum and process checks above are design targets.

## Hull plates and formed blanks

In **Sheet Metal → Estimate blank**, pick one calculated surface face.
Choose the U or V direction and a spine position in the transverse parameter
range. The default 50% is the parameter midpoint. On a nonuniform patch
this can differ from half the physical width. Use zero offset for the
selected surface, or a signed normal offset to move the reference into
the plate. A mid-gauge reference for a 4 mm plate is +2 or −2 mm according
to the surface orientation.

On OK the command creates an ordinary independent XY Sketch inside the
active Body. Edit its shared points to adjust the blank. Recreate it to
estimate a changed face. The status bar reports the largest absolute
percentage change in total length among source trim edges. This number
is a boundary comparison. Interior strain and local maxima within an edge
can be larger. A spherical patch has nonzero Gaussian curvature. Check the
result on a trial plate and add cutting and forming allowances separately.
For developable sheet features use [sheet development](SHEET_STATE_DEVELOPMENT.md).

The estimate integrates arc length and signed geodesic curvature of the
spine on the exact offset surface, then lays out transverse coordinate
curves from their measured tangent angles. Trim loops, including cutouts,
come from the original parametric boundary curves. The result uses
straight segments with a sampled chord deviation target of 0.02 mm.
Singular evaluations, integration limits, open loops and intersecting
output edges stop creation. The calculation does not certify local
injectivity over the entire patch. Compensation, retained station edits
across regeneration, and principal strain plots remain future work.

## Verification on Windows

The Family Table test reopens the Part and calculates the three states
of each of the three sections. Each straight sample retains 3,640 mm³
of material including the panel within 0.0001 mm³. A separate circular
rim test compares the solid with the volume of revolution at 75°, 90°
and 110°. The Surface Thicken test checks a 75° opening at 81 locations
on the free end of a hem whose source normal changes along a straight
edge. It also checks regeneration after a source edit and Undo/Redo.
These examples cover specific rails. For new skins, check the offset,
the hem clearance and the [surface transitions](SURFACE_CONTINUITY.md)
separately.

## References

- [European Aluminium, Mechanical joining, section 8.1.1.1](https://european-aluminium.eu/wp-content/uploads/2022/11/8-mechanical-joining_2015.pdf#page=3)
- [European Aluminium, Hybrid joining techniques](https://european-aluminium.eu/wp-content/uploads/2022/11/10-hybrid-joining-techniques_2015.pdf#page=3)
- [AutoForm Trim](https://www.autoform.com/en/products/autoform-progdie/autoform-trim/)
  and [HemPlanner](https://www.autoform.com/en/products/autoform-assembly/autoform-hemplanner/)
- [SAE, CAE guidance for hemmed closures](https://saemobilus.sae.org/papers/effective-application-cae-guidance-hemmed-closures-throughout-vehicle-development-process-2017-01-1310)
- [Rhino, UnrollSrf](https://docs.mcneel.com/rhino/9/help/en-us/commands/unrollsrf.htm)
  and [Squish](https://docs.mcneel.com/rhino/8/help/en-us/commands/squish.htm)
