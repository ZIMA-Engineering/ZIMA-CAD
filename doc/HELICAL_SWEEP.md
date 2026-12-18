# H-Sweep (Helical Sweep)

H-Curve and H-Sweep use the same adjacent **Plane** and **Sketch** groups as
Extrusion. Select XY, XZ or YZ and its signed offset before opening **Base contour and
initial point**. The selected plane button and the corresponding View plane
preview update together. These controls place the base contour and its initial
point; the radial-guide and cross-section Sketches retain their derived frames.

The properties preview shows the selected initial point alongside the base
contour, even before the radial guide is complete. Radial-guide and profile
Sketch editing retain both as passive context. The marker follows the resolved
base plane, container placement, Body placement and displayed occurrence; it
does not add editable geometry or a persisted reference. Preview edges are
submitted before point overlays so refreshing the wire cannot erase the marker.

H-Sweep is one Part history container with Solid, Thin and Surface results.
Solid and Thin support Add/Subtract. Surface supports Add only.
The default Helix owns three active Sketches. Flat spiral uses two.
Creation and edits stay pending in one internal window until OK. Finish Sketch returns
to that window. Cancel discards the whole pending container. Editing uses persisted
pre-container input and restores normal history afterward.

Add/Subtract are the bottom Properties button pair shared with Protrusion. Selection
remains pending until OK.

Start-point coordinates in the shared reference field use the
owning document's length unit and display precision, consistently with pitch
and offset fields. The underlying Sketch coordinates and selected point
IDs remain unchanged. The redundant base-circle selector is absent. Kernel approximation settings retain their explicit
physical millimetre units.

## Flat spiral

Select **Trajectory type → Flat spiral** in H-Curve or H-Sweep. In the first
Sketch, draw a circle and place a start point on its circumference. H-Curve
needs only this Sketch. For H-Sweep, draw the cross-section in the second
Sketch. Its plane is normal to the tangent at the beginning of the material.
Center a strip on the section origin to put the neutral path through its
centroid. The radial guide is inactive in this mode.

Enter a positive radial pitch and a positive, optionally fractional turn
count. For a fraction u of N turns, the radius is r0 + pitch × N × u
and the angle from the chosen start is ±2πNu. Winding direction sets the
sign. The path stays in the base plane. For example, ten turns at 2 mm
pitch take the radius from 10 mm to 30 mm.

Each straight end has an independent length. Zero omits that end and its
bend. Positive lengths create radial legs joined by tangent circular bends
of the given radius. The endpoint selections follow the actual free tips.
**Straighten** includes both bends and both legs in the developed blank.
**Restore shape** returns to the spiral.

For an angular preview, open the Body's flexibility properties, choose
**Flat spiral**, select the two terminal points and mark the H-Sweep as
deforming. Set the limits in degrees. The rotation varies smoothly between
the two authored radii and is constant beyond them. This kinematic display
keeps the original solid intact. It does not model contact, conservation
of strip length under load, torque or stress. Use the nominal shape for
straightening. The [editable example](../www/0300-documentation/work-examples/03-SPRING/SPRING-FLAT-SPIRAL.prtz)
fixes the outer tab and rotates the inner tab through ±45°.

Flat trajectories use version 2 of the embedded helical record. The saved
inactive guide identity permits switching back to Helix. Spiral flexibility
uses version 2 of the flexibility row. Absence of either version denotes
the existing version 1 representation. Older builds cannot read the new
spiral rows. See [verification](verification/20261218-flat-spiral.md).

## Helix inputs

1. Base Sketch lies normal to the winding axis and contains one closed,
   unbranched contour with tangent-continuous joins, including its seam.
   Circles, ellipses, rounded rectangles and closed splines are supported, as
   are tangent combinations of native lines, circular/elliptical arcs and splines.
   Mark helper curves as construction geometry. Select an exact native initial
   point on the contour; circle and ellipse centers are not eligible. The axis
   passes through the contour's area centroid. Existing selected circles retain
   their original center and analytical calculation. Adding points does not
   replace the persisted initial-point identity.
2. Radial Sketch lies in the axis/start-point plane with anchored Origin. Local X
   is radius change, Y axial height. It contains one open continuous unbranched path
   with tangent joins: segments, arcs, elliptical arcs, or open splines. Height must
   progress in one direction, radius must not reach the axis, and tangents cannot be
   purely radial.
3. Pitch is positive axial travel per complete contour circuit. Right/Left changes winding direction;
   default is right-hand.
4. Cross-section Sketch starts at the spatial path start, normal to its tangent.
   Solid accepts one closed region with holes and may be offset relative to Origin.
   Surface sweeps the contour without caps and accepts an open contour as well.
   Thin accepts a closed or open contour and uses the same thickness and side
   controls as 2D/3D Sweep. Symmetric places half the total thickness on each side;
   an open contour's direction determines its sides. Concentric circles remain
   available for a hollow Solid section.

The radial-curve endpoint ends winding even mid-turn. Turn count is absolute axial
height divided by pitch, not radial-curve arc length.

## Calculation and references

The factory approximation tolerance is 0.1 mm. **Custom precision** in Properties
enables a per-feature value in mm; clearing it restores the default saved when
the feature was created. `SweepPrecision/HelicalSweep` in configuration changes
the default for new features only. The setting affects body construction, not
just its display tessellation. See [the measured comparison](benchmarks/SWEEP_PRECISION_20260926.md).

Solid and Thin placement references offer the two endpoint caps. Surface has
no caps. Its rims and rails retain their source-curve and source-point ancestry,
including the terminal point of an open contour. Curved helical sides use the
existing [general-surface placement](GENERAL_SURFACE_PLACEMENT.md) contract on
persisted original triangles; they are not treated as analytic planes.
Whole-feature selection remains available.

Inputs → means → outputs: three Sketches and pitch → analytic spatial path,
controlled approximation, explicit OCCT Sweep → solid/thin material or an uncapped
surface in one history boundary. Changing result type does not change path precision.

See [result-mode verification and performance](performance/20260930-sweep-result-modes.md)
for analytical checks, localization, native templates and the Solid baseline comparison.

For radial path `(x(u), y(u))`, radius is `R + x(u)`, height `y(u)`, and angle
`±2π y(u) / pitch`. The base circle defines center/initial radial direction. Tangents
include winding, axial motion, and radius change. Ends are not rounded to full turns.

For a general contour `C(s)` parameterized by exact arc length, let `L` be
its perimeter, `O` its area centroid, `s0` the selected initial station and
`R = |C(s0) - O|`. The local path is
`O + (1 + x(u)/R) [C(s0 ± L*y(u)/pitch) - O] + axis*y(u)`.
The radial guide scales the complete contour about its centroid, preserving
its proportions; it is not a parallel offset of each side. The contour parameter
wraps periodically. Length, centroid, point projection and tangents use the
authored rational curves with explicit numerical tolerances, independently of
viewer tessellation. Material approximation splits at contour joins/native
knots as well as guide boundaries. The same definition drives H-Curve and H-Sweep.

Noncircular contours reuse the existing native Sketch and initial-point fields;
no native format or template change is required. Their rotation-axis ancestry
uses the base Sketch ID in place of a selected circle ID. Losing the selected
initial point leaves the feature unresolved with its last valid section frame;
regeneration does not choose a replacement by coordinates.

Preview uses only ZIMA data: path, end cross-section outlines, and longitudinal
connectors. Section frames transport along the path without extra prescribed twist.
OCCT runs on OK/explicit regeneration and retains basic pipe and Boolean validity
checks. Overlapping turns are permitted by user decision (2026-10-01); there is
no global self-intersection analysis or automatic union of those overlaps.
Construction tolerance and mesh deflection remain unchanged. The former
self-intersection-triggered retry at 0.001 mm no longer runs: construction uses
the configured tolerance. An overlapping sweep is not guaranteed to represent a
regularized material union; its reported integrals describe the generated BRep.

Start/end faces have distinct `start:from:…` and `end:from:…` identities parented to
the profile region. Pitch, height, and handedness changes do not swap roles. Analytic
planes persist in original-reference geometry for later features. Side faces reference
source profile curves; edges reference their source curves/points. Approximation sample
indexes are not persistent topology identities.

H-Curve exposes both path endpoints as reference Points with the existing
`sweep:path-point:start:from:<guide-curve-id>` and `end:from:` identities.
Conversion to H-Sweep retains those same references on its material centerline.
Pitch, height and handedness edits move the Points without replacing their roles
or source identities. This uses the existing native reference representation.
The straight winding axis and its two endpoint Points are likewise available
in both modes, using `helical:rotation-axis:from:<source-id>` and
`helical:axis-point:` identities. The source is the selected circle for the
analytical path and the base Sketch for a general contour. Axis endpoints are
distinct from path endpoints.

Placement/orientation uses ordinary container controls: three position references,
FRONT/TOP, X/Y/Z, absolute rotations/corrections, orientation flip, and ORIGIN.
View/Tree share picking. Creation arms the first position reference. Short MMB ends
reference entry; double-click confirms the whole window.

New H-Curve and H-Sweep base Sketches use the container-local XY plane; stored Sketches retain
their plane. Properties has no separate “Sketch Plane in Container” row. All three
Sketches adopt the same placement, moving the entire winding together. Derived planes
belong to the feature; there is no independent world base-plane reference. Shared
container placement is unchanged. Placement preview shows the Origin and the
transient winding axis with endpoint markers described below. Entering an owned Sketch aligns camera with its actual
plane as ordinary document Sketches do.

While Properties is open, all three source-Sketch wires remain beside the winding
preview, even with incomplete/invalid paths. Derived planes update from available
inputs; missing inputs retain the last solved Sketch frame. Display uses Sketch data
without OCCT body calculation.

Deleting and redrawing the radial guide can replace its private initial point.
Accepting that explicit Sketch edit adopts the native endpoint of the unique
open path starting at local `(0,0)`, without changing the authored geometry or
constraints. Incomplete or ambiguous guides retain the unresolved reference;
regeneration never silently replaces it by a coordinate match. A new section
cannot enter Sketcher before its path-start frame is solved. An existing section
remains repairable in its last valid frame after a guide dependency is lost.

Entering any of the three Sketches frames that Sketch's finite geometry rather
than the entire model. A small cross-section therefore remains readable beside
a large preceding body. Empty Sketches fit available scene geometry; a genuinely
empty scene uses a monitor-based working scale. The other source Sketches and available winding
preview remain passive context during drawing and dimension entry; preceding
visible bodies retain the normal history-editing context. Finish Sketch returns
to the pending container and Cancel discards its pending edits.

Double-clicking H-Sweep in the View exposes the pitch as an axial length dimension
for one turn. Its witness points lie on the winding axis and its dimension line
is offset outside the base circle. The existing `pitch` identifier can be inserted
by the Relations picker; explicit Regenerate applies a relation-driven pitch.
The displayed pitch can also be edited directly through the ordinary dimension
editor. This is the positive axial pitch, independent of winding handedness.

## Verification

`zima_cpp_helical_sweep_contract_tests` checks handedness, partial turns, cylindrical
winding volume, variable radius, radial arcs/splines, hollow sections, invalid paths,
overlap acceptance/native reopen, retained two-sided cap-rim references, and
persistent start/end references after edits/save/load.

Application integration:

```sh
ZIMA_VERIFY_HELICAL_SWEEP_ONLY=1 ./build/cpp-debug/zima-cad-cpp --verify-startup
```

It covers creation, all three Sketch editors, return to Properties, OK, saving,
reopening, owned-Sketch tree, Cancel without mutation, and shared Add/Subtract buttons.

Path calculation uses cubic segments with sampled-deviation checks against the
feature's configured approximation tolerance: half for path, half for OCCT Sweep.
Sampling parameterization does not affect face identities. Current calculation
rejects over 1000 turns per container. Use **Custom precision** or the saved
per-feature default described above; see [Numerical precision](NUMERICAL_PRECISION.md).
Mesh deviation also controls rendered winding-edge detail.

### Calculated-solid centerline

The solid publishes a dash-dot source-curve centerline (`centerline:from:<source_id>`).
Segments, fillets, splines, and helices retain shape; approximated portions share their
source reference. Only straight portions also offer axis references. Display respects
Axes visibility, including shaded mode. Geometry persists during calculation;
rendering/picking invoke no OCCT. Earlier models gain it through explicit Regenerate.

## Console and base-Sketch offset

`helical.create` adopts three existing standalone Sketches; `helical.get/set` shares
Properties transactions. Arguments/input guards: [SWEEP_COMMANDS.md](SWEEP_COMMANDS.md).

Properties includes base-Sketch offset in mm with a value lock. Adopting a Sketch
preserves its offset. Editing shifts the base-circle plane and whole winding along
its normal without changing container placement/references. The value remains in the
native base Sketch; OK commits, Cancel discards pending changes.

### Start-marker verification (2026-09-30)

The H-Sweep GUI contract compares framebuffer output with/without the start
marker before a radial guide exists. It checks the selected point's exact
resolved position in radial/profile Sketch context after container translation
and rotation, including while line, circle and dimension tools are active.
The H-Sweep and neighboring 2D Sweep GUI contracts pass in
`build/helical-marker-tests.log`. Existing finish/commit and reopen checks remain
in the same H-Sweep test. No new user-visible text, document fields or shared
placement behavior was introduced; translation coverage also passes.

### Base-plane selection (2026-09-30)

The Properties window places the result type after the three Sketch buttons and
before the base Sketch offset. Thin thickness and side appear directly below the
result type when Thin is selected.

The base Sketch plane dropdown selects the container's own XY, XZ or YZ plane.
The signed base offset is measured along that plane's normal. The helix axis,
radial guide and section follow the selected plane; container placement stays
unchanged. Existing base Sketch plane and offset values are retained on opening.

Verification: the five-language translation contract checks all plane choices,
radial-guide alignment, retained negative offset and control order. The H-Sweep
GUI contract creates and saves a YZ-based feature at -3 mm, reopens its owned
Sketches and Properties, and verifies Cancel preserves the committed plane.
The 2D Sweep GUI contract checks own-plane choices, unchanged placement/camera,
owned Sketch entry, save/reopen and Cancel. No native format change is involved.

### Rotation axis and visible Sketch context (2026-10-01)

H-Sweep displays its rotation axis and two endpoint markers from the start of
creation, including while editing the three embedded Sketches. Before a guide
height exists, the transient axis uses one pitch as its provisional length.
Before the base circle exists, it passes through the base Sketch origin. Once
the circle and guide are defined, it passes through the circle centre and ends
at the signed guide height. Base plane, plane offset and container placement
are included. Winding handedness does not change the axis.

Explicit calculation publishes the rotation axis and its endpoint references
for Solid, Surface and Thin results. Their identities derive from the owning
container and base circle; they do not depend on OCCT enumeration or winding
approximation. Existing viewer reference serialization stores them inside the
native document. No document schema or shared placement contract changes.
The existing swept-spine centerline and attachment endpoints remain available.

Previous Sketch curves are passive 3D context wires. They must enter the normal
wire rendering pass after their Sketch keys are namespaced; retaining their
active-Sketch overlay flag would exclude them from both renderers. The GUI
contract checks a rotated guide-Sketch framebuffer with and without the base
circle, as well as context during line, circle and dimension entry. Sketch fit
continues to use the active Sketch, not the distant background context.

The Add/Subtract buttons in 2D, 3D and H-Sweep reuse Extrusion's vector signs,
44-pixel height, rounded border and selected/hover appearance. Selection rules
and Surface subtraction restrictions are unchanged. Existing labels are reused
in Czech, English, German, French and Russian; no new UI text is introduced.

Verification on Windows/Fusion: GUI and CLI builds passed. The complete Helical
model contract passed (171.25 s), including Solid/Surface/Thin geometry,
references, signed height, native reopen and regeneration. The H-Sweep GUI
contract passed (23.02 s), neighboring 2D Sweep passed (14.42 s), Extrusion
prototype passed (50.83 s), and five-language coverage passed (5.21 s).
Logs: `build/helical-axis-build.log`, `build/helical-axis-model-tests.log`,
`build/helical-axis-sweep-ui-tests.log`, and `build/helical-axis-ui-tests.log`.
The last log also records an initial runner mistake: adding `CONSOLE_ONLY`
dispatched the two Sweep entries to the general console contract, where its
GUI deletion assertion failed. Those entries were rerun with the correct
flags; the general console deletion failure was not addressed by this change.
The rotated context screenshot is `Projects/test/helical-rotated-context.png`.
No Linux verification or portable release packaging was performed in this change.

All property-dialog Sketch-entry buttons using the shared Sketch style now use
the Feature button's 6-pixel corner radius. This includes 2D/3D/H-Sweep, sheet
transition, section and Sketch properties. This is a shape-only adjustment:
existing sizes, labels, icons and editing callbacks are unchanged. No localized
text changes are required.

The shape-only follow-up was rebuilt on Windows. Five-language coverage passed
(4.94 s), and the 2D/H-Sweep GUI contracts passed (15.33/25.63 s). Logs are
`build/sweep-sketch-shape-build.log`, `build/sweep-sketch-shape-tests.log` and
`build/sweep-sketch-shape-ui-tests.log`. The broad dialog-layout entry did not
reach its layout checks: its preliminary interaction-colour fixture failed
with "Selection colour fixture has no hover candidate". Full dialog-layout
validation therefore remains unconfirmed; no layout dimensions were changed.

### Visible rotation-axis correction (2026-10-01)

The completed Body now promotes the persisted Helical rotation axis and both
axis endpoints into its visible datum geometry. Previously they survived in
original references but were omitted by the final display filter. Endpoint
markers use the shared brown axis colour (`#AD6E2E`). Pending Properties uses
the ordinary axis/point renderer too, instead of anonymous green preview dots.
The guide-start marker keeps its existing distinct preview behaviour.

The current ordinary-View policy hides those auxiliary endpoint markers after
the command ends. Their persisted geometry and brown presentation remain
available to explicit point/reference entry; the parent rotation axis follows
the ordinary Axes control.

Loading a cached Body restores these visible datums from its persisted original
references if its display lists omit them. Endpoint visibility and display
ownership survive native save/reopen. This requires neither an OCCT calculation
nor a document schema change.

Regression checks cover visible result axes/points for Surface and Thin modes,
restoring omitted display datums on reopen, and actual brown point pixels in
both pending and committed H-Sweep View. No user-visible text changed; the
existing five-language catalogs remain applicable.
The reported pitch failure and slow unchanged OK were not reproduced on the
provided saved `Projects/02.prtz`; following user direction, this change does
not alter pitch computation or the existing no-op transaction path.

Windows verification passed: GUI/CLI build, complete Helical model contract
(111.08 s), H-Sweep GUI contract (21.92 s) and five-language catalog validation
(5.00 s). The model test includes native reopen with omitted display datums.
Logs: `build/helical-axis-visible-final-build.log`,
`build/helical-axis-visible-final-model-tests.log` and
`build/helical-axis-visible-final-ui-tests.log`. No portable package was
published and Linux was not tested in this follow-up.

### Calculation profiling (2026-10-01)

[Native-input measurements](performance/20261001-helical-reference-properties.md)
identify transported-sweep self-intersection validation as the dominant cost in
the supplied spring example. Operand reference packets now omit discarded
aggregate property integration; final Body properties and reference measurements
remain complete. This small optimization does not eliminate the expensive check.

A subsequent user-requested [disabled-check experiment](performance/20261001-helical-self-intersection-experiment.md)
reduced this example to about 21 seconds with identical persisted output. The
experiment also accepted a crossing fixture; it did not introduce overlap union
or change the production validation policy.

### Accepted fast calculation (2026-10-01)

After reviewing the experiment, the user accepted overlapping turns and authorized
removing the global transported-sweep self-intersection pass from production.
Basic validity checks remain. A separate optimization avoids computing treatment
side directions when an edge has fewer than two distinct persisted face identities;
those values were previously discarded by the two-side requirement anyway.
Real two-sided edges retain their full sampling and side identities.
See [measurements and regression coverage](performance/20261001-helical-fast-calculation.md).

The subsequent [2D/3D/H Sweep audit](performance/20261001-sweep-audit.md) verifies
unchanged Properties confirmation, preserves Undo/Redo, and removes remaining
discarded aggregate-property calculations from grouped reference/cap packets.
