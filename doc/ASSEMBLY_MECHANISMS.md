# Assembly mechanisms: preparation and design

## Spherical four-bar motion

The [native example](../examples/mechanisms/spherical-four-bar/README.md)
uses four explicit revolute joints with concurrent axes, one grounded link
and four rigidly attached pins. It uses the existing Assembly definition
and motor controller. No new document fields are required.

Preparation checks each bearing pair, identifies the four-link cycle and
intersects the two best-conditioned axis lines. All axes must pass through
the same centre within the position tolerance. In a reference frame fixed
to the drive parent, A and D stay fixed. Rotating B about A leaves C on
the unit sphere with two prescribed dot products against B and D. The sign
of the scalar triple product selects the accepted intersection. Checking
the interior extrema of B · D prevents a large input from jumping across
a gap in the reachable set.

The solver maps each pair of successive axes to a proper rotation, removes
the temporary motion of the grounded link and verifies each closed joint.
The point-drag Jacobian uses the signed minors of the angular closure
matrix. Motion updates are transient and publish only after validation.
A singular driver or an unreachable target leaves the accepted pose intact.
The example uses a single motor, without a follower, gear ratio or elastic
link in the loop. Solid contact and arbitrary spatial loops are out of scope.

## Previous delivery notes

Status: the transient planar calculation core and approved native
definition/row-identity integration are verified and delivered locally after
Windows 2026120701. The native reference-to-motion adapter is now verified as a
library. Shared rigid-pose picking, native calculated source packets and the
production View material pipeline now pass the measured checks below. The workspace
manual command is connected and its five-language interaction matrix has passed;
planar and spatial definitions, exact joint supports and spatial transmissions
are integrated. Dedicated incremental authoring commands are being verified in
the isolated candidate runtime; the complete package has not been released.
Updated 2026-12-08. The explicit approval and its boundaries are recorded below.

### Current delivery authorization (2026-12-08)

The user explicitly included Body-owned Part flexibility (the H-spring and
leaf-spring scope below) in the current mechanism delivery, rather than only
future preparation. They reconfirmed permission to change native Part and
Assembly formats and to remove obsolete ZIMA-CAD build artifacts. Preserve
authored models, private browser data, the running development application and
recoverable backups. Format permission does not waive factory-asset calculation,
template creation, protected Toyota-copy verification or packaging gates.
Commit, push and publish the Windows GitHub release after the agreed work is
complete and verified. This is authorization, not a completion claim.

Each Assembly Family variant owns its own mechanism definitions. The generic
construction and newly created variants do not share a mutable mechanism list.
Existing native evaluated variant packets provide that storage inside the same
`.asmz`; this ownership fix introduces neither a schema field nor a sidecar.
Shared geometry edits preserve each variant's definitions. Suppressing a link
invalidates prepared motion and makes it unavailable without deleting the link's
identity, definition or last construction frame. Returning the same occurrence
restores availability after explicit preparation.

Ordinary Assembly positioning remains independent of Mechanisms. Rotation arms
and ordinary angle annotations are separate; the purple endpoint has no value
label and never exports as a drawing dimension. The user refined ordinary
Assembly control eligibility on 2026-12-08: both an angular arm and a constrained
translation grip require an unlocked driving dimension with an authored lower
or upper limit. An unbounded angle remains an ordinary annotation, and a free
coaxial mate alone exposes no ordinary arm. Unreferenced component positioning
retains its origin grip and remaining translation freedoms. While Component
Properties is open, a partially constrained component also exposes that grip
when a pure translation remains possible. Its drag uses the existing exact
translation projector, preserves rotations and reference offsets, and obeys
coordinate locks. A rotational freedom about an offset axis alone is not a
translation control. Mechanism joint
controls have their separate preparation lifecycle. Both manipulation types obey all
authored bounds, including signed values and overshoot. Properties previews move
only the edited occurrence; OK solves its followers and commits one transaction.
Green mechanism helpers belong only to the active mechanism workflow.

Verification is recorded incrementally in
[the continuation record](verification/20261208-variant-controls-continuation.md).

The separate directly evaluated spatial transmission subproblem now has native
core verification: explicit revolute/prismatic supports, signed angular ratios,
coaxial screw lead, retained construction phases and limits. It supports grounded trees and, separately, one closed spherical 4R loop
with rigid attachments. General spatial loops remain outside this scope.
See `doc/verification/20261207-transmission-core.md` for the mathematical matrix
and the distinction between core timing and complete user-visible interaction.

## Agreed interaction update (2026-12-08)

Status: partially implemented and verified in the Windows development build.
Explicit Prepare below Selection, dialog-free View controls, joint Tree inspection,
gesture cancellation, construction reset and source invalidation passed the
five-language GUI matrix after restart. Existing planar definition authoring also
passed. Pairwise Add Joint and the two separate fixed-constraint commands now
reuse the shared definition editor and are undergoing GUI verification. Explicit
anchor presentations and partner inspection remain pending. Spatial transmission
authoring uses the existing spatial definition editor. See the
[restart verification record](verification/20261208-assembly-restart-checkpoint.md).
This section supersedes the older dialog-based interaction as the target workflow;
the complete target is not yet a released feature set.

- Move **Prepare motion** directly below **Selection** in the right command panel.
  Preparation is explicit after activating a mechanism or changing its sources;
  ordinary selection and activation must not calculate motion. Remove the separate
  manual-control dialog from the normal workflow. Select the intended mechanism
  in the Tree when several definitions exist; never silently prepare another one.
- After preparation, **Selection** directly drags purple controls in the View.
  Light-green helper geometry and joint symbols describe the mechanism. Retain
  explicit construction-position reset and cancellation of an active drag.
  Definitions remain native Assembly data; prepared equations and moved poses
  remain disposable runtime state. No FEM result-persistence change was requested.
- Author mechanism joints deliberately. Existing Assembly constraints may provide
  optional suggestions, but must not be copied wholesale or silently released.
  A shared Add Joint dialog selects two components, suggests compatible joint
  types from exact available references and existing constraints, and permits
  explicit type selection. Show only the required axes, points, lead, ratio or
  limits for that type. Ambiguous supports require explicit selection. Preview
  the connection and identify any construction constraints that must be released
  for this mechanism before OK; preserve ordinary Assembly placement.
- Show each authored joint below **Mechanisms > mechanism** in the Tree with its
  type icon and authored name. Selecting it highlights the corresponding View
  symbol and supports without solving, committing or opening Properties.
- Provide two separate fixed-constraint commands. **Fix to Assembly** grounds
  selected immediate components only within the chosen mechanism. **Fix Parts
  Together** preserves the relative position and orientation between a selected
  base component and one or more additional components; the rigid group can move
  unless anchored. The user's shorthand names are `FIX ASSEMBLY` and `FIX Parts`.
  Use clear localized display labels rather than requiring these English names
  in every language: Czech **Ukotvit k sestavě** and **Pevně spojit díly**.
- Both fixed commands support multiple selection. Grounding creates independently
  editable anchors. Fixing parts creates individually editable relationships to
  the explicitly chosen base component. Display a FIX symbol at the affected part
  in the View and its corresponding Tree entry; distinguish grounding from a
  connection to another part. General revolute, sliding and screw joints initially
  remain individual pairwise entries, since supports and parameters can differ.
- Selecting a component in the Mechanisms workspace highlights its **Fix to
  Assembly** symbol and corresponding Tree entry, when that grounding exists in
  the selected mechanism. This specifically identifies mechanism grounding; do
  not automatically highlight every incident joint or present ordinary Assembly
  grounding as a mechanism FIX. Keep the component as the primary selection.
  The related FIX highlight is inspection feedback only: it neither adds nor
  removes grounding, opens Properties, prepares motion or creates an Undo step.
- For **Fix Parts Together**, provide a context action **Select partners**
  (Czech **Vybrat partnery**) on a component in the View and Tree. It identifies
  the components directly connected to it by fixed relationships in the selected
  mechanism and highlights those occurrences together with the corresponding
  relationship entries. Keep the starting component identifiable so the user can
  see what is connected to what. Do not silently include unrelated joints or
  expand the complete transitive rigid group. Selecting a relationship entry
  reveals its two participants through the same inspection path.
  Reuse the established occurrence-selection presentation and Tree synchronization;
  no geometry calculation, definition changes or ownership activation is involved.
  The existing **Select parent** command in `workspace/context_menu.cpp` selects
  the containing Assembly occurrence, not a mate partner, and retains that meaning.

Implementation must retain stable identities, immediate Assembly ownership,
explicit release policy, reference-loss handling, native save/reopen and Undo/Redo.
Fixed relative relationships are not implemented by silently grounding both parts.
Any required persistence extension must follow the approved format-change and
factory-template verification safeguards. All new command text, tooltips and
validation messages require complete cs/en/de/fr/ru localization. The existing
menu checkmark correction is separately implemented and verified in a candidate
build; it has not yet been delivered to the running user instance.

## First calculation core (2026-12-07)

`zima_mechanisms` now contains a shared C++ planar rigid-body evaluator, independent
of Qt, OCCT, Sketcher, native serialization and the ordinary placement solver.
It solves revolute and prismatic joint equations simultaneously with one scalar
drive and grounded bodies, using scaled analytic Jacobians and column-pivoted
Householder QR. Motion lives in separate pose vectors. Unchanged input does no
solve; Reset restores construction poses exactly. Bounded input continuation,
explicit branch triangles, rank checks and joint limits reject invalid motion
without publishing a partial path or changing the last accepted pose.

The first calculation core alone is not a user-facing command or a general
spatial/dynamics solver. Arbitrary manual robot dragging remains unimplemented;
production rendering has since been connected as described below.
Native joint/reference preparation is verified below. Native definition storage is
implemented in the approved integration described below.
The existing Sketcher solver was inspected; its private projection/rank routines
are not a reusable rigid-body least-squares API. No working Sketcher code was
changed or copied into a second Sketch implementation. The small dense QR solver
belongs only to the initial mechanism subsystem; sparse large-system performance
has not been established.

The independent four-bar circle-intersection oracle passes 17,292 forward/reverse
poses across both branches, scales 0.01/1/100 and rotated frames. Shared joint
equations also pass offset slider-crank and rotating slotted-lever cases. See
`doc/verification/20261207-planar-mechanism-core.md` for exact scope and gaps.

## Rigid display/picking preparation (2026-12-07)

The native adapter and View preparation now share `kernel::RigidTransform`.
`RigidScene` retains immutable source packets/BVHs and inverse-transforms rays;
`RigidSceneGpuInstances` groups repeated sources and transfers only changed
64-byte pose matrices. The ordinary View is not switched to this path yet.
The 5,400-ray matrix, 24 independent raster comparisons, native adapter and
ordinary selection regressions passed. Dense synthetic 10,000-instance GPU
cases completed at approximately 3.0–3.7 ms p95 on the measured device, excluding
production View/UI costs. See
`doc/verification/20261207-rigid-motion-presentation-prototype.md` for exact
scope, operation counts and remaining integration gates; these are not GUI
responsiveness or real-Assembly performance claims.

`PreparedPlanarMotionScene` now retains the actual calculated component snapshots
without copying vertices, shares repeated sources and composes native construction,
motion and ancestor frames. Native nested picking/identity checks and 384 CAD-to-GPU
raster comparisons passed, including limits and Reset. See
`doc/verification/20261207-native-motion-scene.md`. At that checkpoint, production
appearance, helpers, silhouettes and clipping were not integrated.

The production `MeshView` now accepts prepared rigid occurrence deltas and retains
its material buffers, textures, surface images and passive context. Current bounds,
transparent ordering and silhouettes follow motion. Manual mode owns control-only
input; it restores ordinary construction selection when closed. The 410-frame
native rendering oracle, actual control-event matrix and ordinary source-wire
regression passed. See `doc/verification/20261207-production-motion-view.md`.
This changes no native document format and does not establish a general moving
reference-entry contract or large-Assembly latency.

The Mechanisms application now exposes **Manual mechanism control** for existing
native planar definitions. **Prepare motion** resolves the current native inputs
and installs the production View control. Dragging its purple grip changes only
transient poses. **Construction position** resets them; Escape during a drag
restores its starting pose; closing the shared internal dialog restores ordinary
construction display. Immediate Assembly ownership is retained inside a nested
displayed occurrence, while passive repeated occurrences remain stationary.
The original planar interaction required a driven joint with one grounded support
and visible member geometry. The December 8 update below removes the authored
drive requirement for manual control; planar input still needs a grounded support.
See `doc/verification/20261207-manual-mechanism-workspace.md` for exact coverage,
delivery evidence and remaining limits.

**Define planar mechanism** now creates and edits the existing native planar
definitions. Shared Tree/View reference entry selects immediate members and exact
point/axis supports. Placement-row adoption, mechanism-only release/restoration,
explicit grounding release, motion planes, authored joint limits and a driven
joint are supported. Construction placement remains unchanged. Prepare stays
explicit in Manual mechanism control. Mechanism Tree rows expose the same editor
and definition deletion with Undo. See
`doc/verification/20261207-mechanism-definition-editor.md` for the tested root,
nested, revolute and slider cases, native equations, localization and remaining
coverage gaps. This does not yet expose screw/gear/belt/chain couplings or the
adapter for existing Assembly placement limits.

## Approved native integration scope — 2026-12-07

After the independent calculation and native source-isolation checks, the user
explicitly approved the following native schema and placement-reference scope
("Schvaluji popsaný rozsah"):

1. Add stable IDs to component placement-reference rows. Mechanisms bind to
   `(owning Assembly, immediate occurrence ID, reference-row ID)` rather than
   row number; reordering must not change the binding. Existing reference
   definitions remain authoritative. Do not copy their mutable definitions or
   change ordinary solving, orientation, offset, lock or preview semantics.
2. Store named mechanism definitions inside the owning `.asmz`: stable mechanism
   and joint IDs, plane/frame, immediate component membership and grounding,
   exact native reference bindings, explicitly selected moving coordinates,
   joint/drive limits and initial branch choice. A definition must explicitly
   identify the construction constraints released for motion. Other constraints
   remain active; a fully constrained component must not move by inference.
3. Keep evaluated poses, playback time and preview state transient. Save,
   ordinary Drawings and BOM continue to consume construction placements. A
   frame creates no Undo transaction; editing a definition uses one ordinary
   Assembly transaction. Returning to Assembly restores construction display.
4. Increase the internal C++ Assembly schema from 52 to 53; keep `.asmz` and
   the outer native container envelope. No Part format change or required
   sidecar. Update both `START_ASSEMBLY_mm.asmz` and `START_ASSEMBLY_in.asmz`.
   The initial tracked factory inventory contains these two Assembly assets;
   re-inventory dependencies before implementation rather than assume this is
   a permanent count.
5. Prepare verified backups and an explicit conversion/re-authoring procedure
   on isolated copies before replacing any existing native Assembly. Do not
   add silent legacy loading or fallback branches to the product. Initial
   read-only local inventory finds six `.asmz` files in `ZE-CAD`, none in
   `ZE-CAD-01`, and one in the protected `ZE0176-TOYOTA-G92K1X` project.
   Resolve nested sources and inventory other affected active projects before
   any installation that requires the new format. Protected originals remain
   unchanged until their separately reviewed replacement gate passes.
6. Verify definition creation/edit/Cancel, reference loss and repair, source
   identity and last valid frames, template-based new-Assembly activation,
   save/reopen, Undo/Redo, ordinary placement regression and unchanged source
   Parts. Native Linux verification remains a separate host requirement.

Native progress and remaining GUI/delivery gates are recorded in
[Native mechanism definitions](verification/20261207-mechanism-native-definitions.md).

The independent calculation core itself changes no schema, template,
placement-reference record or protected project. The next implementation may
apply the approved scope above. Original project replacement is not authorized.
Detailed renderer work
must first demonstrate an exact transform-based motion/picking prototype and
measured publication cost; the existing CPU translation shortcut is insufficient
for general rotating mechanism instances.

## Confirmed next stage (2026-12-07)

The native adapter now resolves authored Point/Axis and placement-row bindings
into the common planar solver, then publishes transient rigid occurrence deltas.
Its 2,304-pose native matrix includes both branches, scales and rotated frames,
plus a slider, nested ownership and source-generation invalidation. Existing
placement limits cannot yet be adopted: the adapter rejects releasing a limited
row until the phase/side conversion is implemented. No motion GUI or renderer is
claimed. See [native adapter verification](verification/20261207-native-planar-motion-adapter.md).

The user confirmed the implementation order below and explicitly requested that
mechanism work start after the verified Windows repair release is published.
Begin with a planar four-bar linkage, revolute joints, one grounded component
and one driven input. Reuse calculated rigid geometry and update occurrence
transforms, retaining the construction state independently of the motion pose.
The user authorizes creating independent example Assemblies to verify this
stage and subsequent multi-joint manual dragging; do not modify their robot
fixture or protected production project to create those examples.
Verify closed-loop equations, forward/reverse motion, reachable limits and
solution-branch identity before extending the same primitives to a slider-crank.
The overall direction and the concrete native persistence/row-identity scope
above are approved. Additional changes outside that scope retain the protected
placement and format review requirements.

Further optimization of the exceptional large Toyota STEP Part is explicitly
deferred. Its last measured complete Cut confirmation was 31.934 s and first
Save 89.042 s; these are remaining costs, not accepted responsiveness targets.
Historical Toyota project recovery remains a separate task and must not overwrite
the protected originals while geometric equivalence is unresolved.

## Confirmed mechanism skeleton in the View (2026-12-07)

The user proposed a visible manipulation skeleton and explicitly confirmed the
following presentation. This is the intended interactive design, not a claim
that the controls or gear coupling are implemented:

- Revolute joints appear as clear points with their rotation axes.
- Rigid links appear as connecting segments with manipulation handles.
- Prismatic joints expose their guide and direction arrow.
- Gearing is represented by pitch circles with a point or short radial arm
  showing each angular position. Show transmission ratio and rotation direction;
  detailed modeled teeth are not required for this kinematic representation.
- The skeleton can be displayed over the Assembly and hidden independently.
  Dragging an eligible point or link drives the coupled mechanism under its
  joint equations, limits and retained solution branch. Hiding controls does
  not alter the mechanism definition or move its components.

The user subsequently specified light green for mechanism helper geometry
(paths, link segments and guides), and purple for manipulation/control points
and handles. Keep these semantic base colors distinct from ordinary authored
model geometry. Verify contrast in both Light and Dark themes and preserve the
shared hover/confirmed-selection feedback. Independent skeleton visibility must
hide both painting and its offered interaction candidates without changing the
mechanism definition or pose. Final color values still require visual checking;
the existing ordinary selection green is not a substitute for the requested
light-green helper presentation.

## Proposed simple authoring workflow (2026-12-07)

The user requested adding a mechanism relation by selecting two existing members
after activation/preparation or adoption of Assembly placement constraints. Their
examples are a screw and nut, two gears, belt pulleys and chain sprockets. They
also requested releasing adopted Assembly constraints specifically for motion.
The following is the proposed UI flow; these controls and coupling types are not
implemented by the current planar library checkpoint.

1. **Prepare the members.** Reuse the current Assembly's selected immediate
   occurrences, designate the fixed frame, and show adopted placement rows.
   Preserve the native row identities and source ownership. Offer the rows that
   restrict the requested coordinate for explicit mechanism-only release.
   Do not silently release grounding, angles, distances, limits or a conflicting
   constraint. The ordinary construction definition remains authoritative.
2. **Add a relation.** One shared Add relation action accepts two members using
   the established reference-entry fields, independent inspection eyes and
   replacement/clear semantics. Preselection may fill the fields. Offer supported
   relation types, then ask only for missing exact supports and parameters.
   Native definitions may supply axes, pitch diameters, tooth counts, screw lead
   and handedness. A suggested type still requires explicit confirmation. Imported
   or ambiguous geometry requires explicit input; proximity is never a coupling.
3. **Prepare and move.** After a changed definition, explicitly validate/prepare
   the mechanism. Show valid purple controls and optional light-green guides.
   One independent input drives its coupled members. Changed sources or definition
   invalidate preparation. Reset restores construction; Escape during a drag
   restores the drag-start pose. Moving never commits construction placement.

Adopted rows expose **Use / Release for this mechanism / Restore**, not deletion
of their Assembly source. Independently authored mechanism relations may be
disabled or removed from that mechanism. Keep these operations distinct, including
tooltips, Undo/Redo, repair and persistence. Default to a compact useful list with
full adopted rows available for inspection. Show a short actionable status such
as a fixed drive coordinate, missing reference or reached limit. Do not equate
nonconvergence with a proven conflicting row or promise a unique minimal conflict
set without a checked diagnostic method. Additional remaining freedoms require
explicit constraints/drive selection, not arbitrary fixing by the solver.

For the screw/nut example, axial support retains the screw in its bearing and a
guide prevents nut rotation. Releasing the screw's construction angle and the
nut's axial construction distance exposes two scalar coordinates. A screw relation
couples them, leaving one input. Both releases belong only to the selected
mechanism; restoring either requires revalidation and may immobilize the system.
The example's display limits and values are illustrative, not library defaults.

Use the existing internal Properties presentation and one create/edit dialog for
each definition, with OK/Cancel and no intermediate Apply transaction. Avoid a
separate general solver-settings UI in the first workflow. The Tree lists the
mechanism and its authored relations; do not mirror every derived calculation or
require users to recreate their assembly as a second independent sketch.

### Screw relation requested on 2026-12-07

A helical relation couples relative axial displacement and unwrapped relative
rotation about explicitly chosen coaxial supports:
`z - z0 = handedness * lead * (theta - theta0) / (2*pi)`.
`lead` is positive axial advance per complete revolution, in native length units.
For a multi-start thread it is pitch times start count; pitch alone is insufficient.
Preserve the chosen axis direction, handedness and construction phase. Do not wrap
the internal angle at 360 degrees. Existing axial/orientation guides remain
explicit constraints; a scalar coupling alone does not establish a complete
spatial screw joint or remove transverse freedoms.

Verify both support orders, both handedness choices, reversed axes, multiple
turns, limits, direction changes, repeated occurrences, native persistence and
Undo/Redo when implementing it. A screw joint is spatial: do not encode axial
motion outside a plane as a fake planar prismatic joint. Gear, belt and chain
relations similarly require explicit member connections and checked ratio/sense
conventions. Their initial ideal kinematics do not imply tooth contact, belt slip,
chain polygonal dynamics or friction simulation.

For native authored gearing, derive the axis, center, pitch diameter and tooth
count from its exact gear definition. The user explicitly requested selecting
two gears and defining their transmission connection; spatial proximity alone
must never infer coupling. The connection determines ratio and rotation sense,
with the relevant external/internal gearing convention. Changes to source gear
parameters must invalidate the derived mechanism data. Imported geometry without
these semantic parameters needs explicit reference/parameter entry rather than
radius or tooth-count guesses from its display mesh.

Reuse immediate-Assembly ownership, stable reference bindings and transient
motion poses from the approved design. Shape-independent skeleton feedback is
not permission to approximate exact joint references with displayed polylines,
release construction constraints implicitly, change the protected placement
solver, or add a new persisted gear contract without the existing format review.
The first delivery remains the verified planar linkage/slider progression;
gear coupling follows with an independently checked ratio/phase contract.

Implementation tracing confirms that `AssemblyDocument::resolve_point`,
`resolve_axis` and `resolve_plane` expose the existing exact native reference
resolution. The motion adapter should consume these public results without
changing the placement solver. Resolve in the immediate owning Assembly and
retain the occurrence path separately from source IDs.
The current View uses one prepared geometry packet and shader transforms;
its general motion prototype still needs per-occurrence pose application to
positions, normals, edges, overlays and the common picker. Demonstrate rotating
and translated instances, nested passive context, exact reset and zero geometry
uploads during pose-only changes before exposing authoring/playback controls.
This is an implementation plan, not a completed rendering capability.

### Geometry-first authoring proposal (2026-12-07)

The user additionally proposed expressing the mechanism through authored
Sketches and spatial reference geometry. A possible workflow starts with a
standalone kinematic skeleton, verifies its motion, then binds real Assembly
components to its rigid links. Points locate joints, segments describe links,
axes define rotation/translation directions, pitch circles describe gearing,
and exact curves can supply paths. Planar and spatial definitions must retain
their real degrees of freedom; a 3D drawing alone does not establish a spatial
mechanism solver.

Keep geometry and mechanical meaning explicit. Shared or touching geometry
does not automatically declare a rigid connection, joint, drive or gear mesh.
Ordinary Sketch constraints continue to define the authored construction shape;
runtime mechanism coordinates belong to the transient motion state. Bind links
and references by native identity, preserve source ownership, and do not distort
the source Sketch or Part on each motion frame. This authoring proposal extends
the intended workflow; standalone link persistence and spatial solving are not
implemented by the current component-based planar definitions.

The user clarified that one Sketch may contain both contacting profiles and an
initial contact point. Assign the selected geometry explicitly to distinct rigid
links; shared Sketch ownership alone must not weld those links or make ordinary
Sketch constraints into runtime mechanism constraints. A user-authored initial
point can seed the intended contact branch. The current contact location is a
derived result and need not be a persistent authored point.

Plan for a common point-on-chain primitive over an ordered sequence of exact
native curves. It must cross connected segment/arc/spline boundaries, preserve
curve identities, direction, branch and selected side, and handle periodic seams.
Sharp corners, disconnected chains, ambiguity and deleted supports need explicit
outcomes; neither the display polyline nor a silent nearest-curve substitution
can define the reference. Reusing the H contour evaluator's exact curve and
arc-length paths is worth evaluating, but its closed C1 contour restrictions
must not be imposed on every future open guide or contact chain.

Read-only tracing found that the existing placement path already resolves exact
individual Sketch lines, circles, arcs, ellipses, elliptical arcs and splines.
`kernel/placement_route.hpp` also constructs a connected route from a selected
native Sketch member, retains its direction/seam and rejects ambiguous branches.
The current native curve-placement regression passed on 2026-12-07; this does
not establish continuous cam motion or every GUI route-entry case. Reuse these
paths where their contracts fit instead of assuming Sketch references support
only straight segments. No shared placement solver change is authorized by
this investigation.

Cam authoring should expose contact between two selected shapes. A point follower
is one supported special case, followed by roller, flat-faced and general planar
curve contact; spatial surface contact is a later solver capability. Joint and
guide constraints determine the allowed motion of both links. Solve contact
parameters on both shapes, verify the intended side and absence of penetration,
and retain branch continuity. Geometric contact alone does not establish rolling
without slip or that a real follower remains loaded against the cam. The existing
kinematics/dynamics distinction below remains in force.

The user also proposed explicit preparation before manual motion. Preparation
resolves exact references and chains, checks degrees of freedom and constraints,
and establishes a valid initial pose/contact branch. Subsequent dragging still
solves the changed pose and contact from the last accepted state, while reusing
valid prepared structure and rigid render geometry. Failed motion retains the
last accepted pose. Definition or source changes invalidate affected preparation;
this is not advance enumeration of every possible motion or material calculation
on each pointer event. The existing unchanged-input/no-solve contract still holds.

Manual input responsiveness is the first acceptance step; a player and time-based
drive then feed the same accepted input coordinate. Measure pointer-to-presented
frame latency, not just solver duration, and avoid recalculating static constraint
groups or rebuilding rigid shape packets. Do not promise interactive speed until
the complete motion path has been measured on representative Assemblies.

The user highlighted transfer of angle constraints as a risk. Classify each
selected angle as a retained construction constraint, explicitly released motion
coordinate, drive or limit. Preserve directed axes, the construction angle/phase,
unwrapped turns and the selected solution branch. Test positive/negative axes,
nonzero initial angles, wrap crossings, multiple turns and fixed versus released
rows. A mechanism must not silently release every angular mate or treat a modulo
display angle as the continuous driven coordinate.

The user confirmed the following angle-transfer behavior: for an explicitly
movable joint coordinate, the ordinary construction angle supplies its initial
pose, and applicable authored limits supply its stops. The mechanism then solves
the current angle. Preserve fixed-link orientation and axis alignment; only the
identified moving coordinate is released. Ordinary placement remains unchanged
outside the transient mechanism session.

Wrapped angle display must not erase continuous turn count. The user cited
0..360 degrees; the current Assembly plane-angle editor specifically accepts
-180..180 degrees. Distinguish
30..120-degree stops, a directed 350-degree interval through zero to 20 degrees
(for example the continuous interval 350..380), a bounded single turn 0..360,
and unrestricted rotation. Verify both endpoints, reversed motion, negative axis
orientation and the crossing of the displayed zero. Do not silently interpret a
cross-zero interval as its complementary long arc or allow modulo wrapping to
bypass a stop. The planar core already uses unwrapped radians; authoring and
placement binding still need these explicit checks.

### Authorized Assembly tangency work (2026-12-07)

The user explicitly requested a new tangent mate in the Assembly, with a spherical
face tangent to a planar face as the first concrete example, and authorized file
changes ("máš povolení menit soubory ... pudje o sestavu"). Treat this as a scoped
extension of Assembly mating. Preserve ordinary Part/container placement and all
existing mate types. First implement exact sphere/plane support, both reference
orders and the selected contact side, using persisted analytic source geometry.
Only one positional equation is added; a sphere/plane contact must not falsely
lock the component's tangential translation or sphere rotation. Follow the normal
reference-entry, explicit calculation, last-valid-pose and Undo/Redo contracts.

The user subsequently requested cylinder/plane tangency in the same mate. In
addition to the signed axis-to-plane distance equaling the selected signed
radius, require the cylinder axis to be parallel to the plane. These are two
independent scalar equations and leave four rigid-body freedoms in isolation.
Keep cylinder/cylinder coaxial mating intact. A tangent mate does not imply a
rolling-without-slip relation or validate contact within trimmed surface bounds.

Before local delivery, verify independent signed-distance/radius equations,
additional constraints and conflicts, both sides and axis orientations, nested
target ownership, source changes/loss/repair, actual GUI entry/Cancel/unchanged OK,
native save/reopen and template creation. Re-inventory the affected native assets
and protect the existing project originals using the established copy/backup
procedure. This does not authorize replacing production documents or generalized
surface/surface mating without an independently verified implementation.

## Spring display driven by a mechanism (2026-12-07)

The initial request was a note only; the later Body-owned flexibility proposal
below extends the design direction, without claiming an implementation. Represent
the spring's two attachments by an authored
segment. Its current endpoint positions and length drive compression/extension
of an already prepared spring display mesh. Reuse its topology and update the
display vertices rather than calculating new native solids or saving a separate
model state for every motion frame. Retain the original native spring definition,
construction geometry and source identity, with an exact reset to their display.

When this work is scheduled, define the attachment frames, rest length and visual
deformation rule. Update normals, bounds and relevant picking consistently with
the displayed shape. Specify behavior at zero length, invalid attachment and
excessive compression. This is a proposed kinematic visualization, not an already
implemented spring-force, stress or contact simulation.

### Body-owned flexibility and reuse in an Assembly

The user subsequently proposed defining reusable motion inside a Part, accepted
the names **Define Flexibility** (Czech UI: **Definovat flexibilitu**) and
**Flexible** (**Flexibilní**), and explicitly confirmed Body ownership for
multibody Parts. The user then refined the Tree presentation: one **Flexibility**
group (**Flexibilita**) below **Renders**, containing individual definitions such
as Spring 01 and Spring 02. Each definition explicitly names exactly one target
Body and its controls and limits. The group is an organizational view, not a
transfer of Sketches or material features out of their owning Body. A definition
applies to its target Body's resulting geometry, including the result
of its Boolean history; it is not attached independently to every material
feature and does not change all Bodies in the Part implicitly.

The user's subsequent scope clarification keeps the first UI small: select the
Body, select the supported feature(s) within that Body, and define the permitted
motion. Start with exactly two deformation types:

- **Helical spring (H-sweep):** one fixed attachment and one attachment translating
  along one fixed axis, controlled by one scalar displacement. Retain the winding
  count. The user subsequently explicitly accepted axial flattening of the wire
  cross-section for this motion preview; use the simple mapping below rather
  than adding cross-section-preserving transport. Compression and extension
  follow the permitted scalar range, without transverse dragging or arbitrary spatial bending.
- **Leaf spring:** bending in a specified plane with a fixed attachment and one
  scalar bending control. The bending rule must determine the shape and moving
  end frame; two endpoint positions alone do not define a unique bent shape.
  The purple grip controls signed transverse end travel in millimetres. A leaf
  with flexible length L and bend angle a in radians has end coordinates
  x = L sin(a)/a and y = L (1 − cos(a))/a. At zero they are L and 0.
  The slider follows both coordinates. Its inverse stays on the first monotone
  branch up to tan(a/2) = a at about 133.56 degrees in either direction.
  A prismatic joint drives y through its signed ratio. Existing rotary inputs
  still drive the angle in degrees.

Optional limits bound each single coordinate. Avoid a general deformation editor
or a new general-purpose simulation framework in this first increment. Selecting
source features must retain their native identities. For Boolean-combined Bodies,
define which result region follows the deformation and verify shared boundaries;
do not detach joined material, deform unrelated regions or claim arbitrary
mixed-Body support from an isolated spring example. Implemented supported cases
and unresolved cases must be visible in the verification record.

The user explicitly requested editable **From / To** limits in the flexibility
definition. Use signed axial displacement in mm for H-springs, with zero at the
nominal span, negative compression and positive extension. Leaf limits are stored in degrees and displayed with their
equivalent end deflections. The
Assembly mechanism consumes the same limits; it must not copy independent,
divergent stops. Validate lower <= upper, a valid initial coordinate and the
deformation's admissible range. Stop continuation at a reachable bound without
wrapping the coordinate, bypassing a stop or committing an invalid pose.

The leaf model distributes section rotation from zero at the attachment
to the controlled angle at the moving end. This is a kinematic model.
The SPRING-LEAF-AXLE example mounts two opposing halves on each side of a
rigid axle. The four outer attachments move longitudinally at constant
height while the centres move with the axle. The Suspension program reaches
+20 mm at 2 s, −12 mm at 5 s and the original height at 7 s. It omits
shackles, loads and spring forces.

The user explicitly placed this feature on the future-work list and authorized
preparation now. A tension spring is the required first composite example: only
the selected H-sweep deforms. An attached hook at the fixed end keeps its pose;
the other hook translates with the moving attachment while retaining its shape.
Prepare three roles: deforming region, fixed end and moving end. Validate interface
continuity so that hooks do not detach from the winding. Body ownership does not
authorize deforming all Boolean-combined material by the same scaling transform.

The user also confirmed the shared colors: flexibility helper geometry is light
green and draggable control points are purple. Use the same helper visibility,
inspection and picking conventions as mechanism geometry. Ordinary material and
selection rendering retain their established appearance.

The **Flexibility** Tree group exists only in the Part. An Assembly does not own
a parallel Flexibility group or another editable copy of these definitions:
its **Mechanism** consumes the exposed control and connects it to component
motion. Preserve the stable occurrence/Body/definition/input binding when the
same Part appears repeatedly in different runtime states.

Preparation acceptance cases (not yet executed implementation tests): isolated
H-spring; tension spring with two rigid hooks; leaf spring with fixed-end frame;
multibody Part containing an unchanged rigid housing; two differently driven
occurrences of one Part; both displacement directions and limits; invalid or
deleted source feature; changed winding or Boolean history; exact reset; display
and picking agreement; definition Cancel and Undo/Redo; unchanged source Part,
default Drawing and mass data during motion. The first preparation deliverable
must describe the deformation equations, feature-region mapping and unsupported
interfaces before implementing native storage or authoring dialogs.

#### Multiple selected features and retained trims (user clarification, 2026-12-07)

A flexibility definition may select several features inside its one target Body.
The primary interaction should select a complete spring or feature group without
requiring the user to click every face. Explicit native face-region overrides are
a secondary option for cases that cannot be described by a feature selection;
they must not be required for an ordinary trimmed spring.

Resolve the deforming region on the **current calculated final Body**, after
trimming, cuts, fillets and Boolean operations. Do not recover the untrimmed
H-sweep and substitute it for the user's finished shape. Surviving fragments and
the new end/trim faces that close the selected spring must travel with that
region. The accepted display mapping transforms this prepared final geometry;
it does not reapply a stationary cutter or recalculate the Boolean on each frame.
Thus a cut end remains a cut end while the spring compresses or extends.

Bind the selection to stable native feature/face identities and their proven
result ancestry. Triangle indices are disposable preparation data, never the
persisted selection. A subsequent source/history change invalidates the region
and its motion mesh. Re-resolve the authored selection; report missing or
ambiguous ancestry rather than silently selecting adjacent rigid material.

Resolve overlaps between several selected features once and assign each final
vertex one consistent deformation role. Trim caps, seam duplicates and shared
interfaces must receive compatible coordinates and normals, without cracks or
double deformation. Preserve the fixed-hook / deforming-coil / rigid-moving-hook
roles. Selecting a trim operation must not make unrelated regions cut by the same
operation flexible. If result ancestry cannot determine the intended boundary,
require an explicit region repair instead of guessing from triangle proximity.

Add acceptance cases for a spring cut at one and both ends, several selected
features with overlapping ancestry, a fillet applied after trimming, and a
Boolean-combined rigid hook/housing. Check compression and extension through
limits, closed seams, retained cut surfaces, unchanged rigid regions, source
edits/loss, Reset, persistence and Undo/Redo. Compare the simplified motion mesh
with the same final-region boundary. These are preparation requirements, not
claims of implemented or tested flexibility.

#### Agreed simple H-spring display mapping (preparation, not runtime support)

After the cross-section-preserving proposal, the user explicitly accepted wire
flattening in the visualization and requested only a proportional motion of the
prepared triangle mesh. This supersedes cross-section preservation for the
H-spring motion preview; the authored native Body and manufacturing dimensions
remain unchanged. Do not retain both alternatives as competing first-stage modes.

Let A be the fixed attachment, e the unit axis, L0 > 0 the nominal axial span,
and delta the moving-end displacement. For each vertex p in the selected
deforming region, use `t = dot(p-A,e)/L0` and
`p_display = p + t*delta*e`. The displacement is zero at the fixed attachment,
half at midspan, and delta at the moving attachment. Transform shared vertices
consistently so adjacent triangles do not separate; never translate disconnected
triangle copies by independent amounts. Retain the original vertex/index data
for exact reset. Fixed end material uses identity; the moving hook uses rigid
translation `delta*e`. Interfaces must be assigned consistently with these roles.

This is the affine map `F = I + (delta/L0) e e^T`, with axial scale
`a = 1+delta/L0`. Update display normals by the inverse transpose and normalize;
update bounds and picking from the same displayed state. Reject a <= 0 or a
degenerate nominal span, and apply authored displacement limits. This visual
approximation is not an exact deformed solid, a force law or proof against coil
self-contact. Exact source references and physical properties stay nominal.

The user explicitly prioritized touch/drag responsiveness and authorized a
substantially simplified display mesh for motion. Prepare this lightweight mesh
before interaction and reuse it while dragging; a finer prepared display may
replace it at the same state after release. Preserve the native Body, source
identities and exact control references. Do not compute mesh simplification or
an OCCT rebuild on each pointer event. Simplification must retain compatible
region interfaces and end attachments; changing display detail must not jump
the control coordinate or restore a different pose.

Measure complete pointer-to-presented-frame latency and solve/deform/upload
costs on both a small fixture and a representative large Assembly. The existing
provisional mechanism targets (p95 frame <=33 ms, input-to-frame <=50 ms) remain
targets, not measured claims. Prepare GPU-driven axis scaling/bending as a
candidate so input can update a scalar rather than copying the complete Assembly
packet; retain correct normals, bounds, visibility, clipping and selection.

#### Leaf preparation (not runtime support)

For an initially straight leaf, a minimal one-parameter candidate is circular
bending of the neutral line with length L and signed end angle theta. Set
`k = theta/L`, then in its authored bend plane use
`gamma(s) = (sin(k*s)/k, (1-cos(k*s))/k, 0)`, `0 <= s <= L`, with the exact
straight-line limit at k=0. Cross-sections rotate through `k*s`, keeping the
fixed-end frame unchanged; a rigid moving attachment follows the resulting tip
position and frame. Evaluate small angles using stable sinc/half-angle forms.
Neutral-line length is preserved; outer and inner fibres have different lengths.
This circular rule is not the deflection curve of every loaded leaf spring.
Precurved leaves and alternative supports need their own explicit baseline and
boundary rule rather than being silently straightened. Angle/range validity,
local folding (`1-k*u > 0` across thickness), self-contact and end behavior are
separate checks, not a physical load or stress calculation.

The leaf implementation requires a reproducible mapping from authored geometry to
display vertices and exact attachment curves. Prefer native sweep parameters and
source-face ancestry. A nearest-centreline projection alone can switch turns and
is not stable identity. Derived mapping data may be cached, but must be rebuilt
from the native definition after source-generation changes. Boolean result
regions and shared interfaces must be identified explicitly; unsupported mapping
must fail before motion, preserving the nominal Body and the last valid display.

A Part may therefore contain a rigid housing and a flexible spring Body. Each
Body may expose its own stable, named control points or scalar inputs (for
example attachment-to-attachment working length), with units, direction, limits
and initial state. The containing Assembly binds to this explicit interface
through the occurrence path, Body identity and definition/input identity. It
does not edit the child's Sketch dimensions or Boolean history on every frame.
The Part owns evaluation of its internal definition. Two occurrences can share
the source definition and have independent runtime states.

Reuse the common mechanism equations and lifecycle where applicable. Keep rigid
motion and a Body's shape deformation as distinct evaluators; one spring does
not require treating each triangle or each history feature as a rigid link.
Construction geometry, physical properties, native Save and default Drawing
geometry remain tied to the nominal source. A displayed deformation must not
silently become an exact native surface reference. Reference evaluation must
use a defined exact deformation/curve mapping where supported, otherwise report
that the requested reference is unsupported rather than fitting display samples.

Prepare the deformation mapping from the current calculated Body, then reuse it
while its actual inputs remain unchanged. A geometry edit or Boolean regeneration
invalidates preparation; motion frames must not rerun Boolean operations. This
does not assert that every arbitrary Body can be deformed meaningfully: an
explicit deformation rule, attachment frames and valid range are required.
Verify normals, bounds, picking, reset, invalid inputs, independent repeated
occurrences and the unaffected Bodies as well as end-to-end frame timings.

The Body definition belongs in `.prtz` and occurrence input bindings in `.asmz`.
The user subsequently explicitly approved this Part/Assembly format extension
("povoliji i upravu typu souboru ... nebo sestavy"). The communicated scope is
Body-owned definitions, stable controls/references and limits in the Part, with
Assembly mechanism bindings to each occurrence; existing extensions remain.
Do not request the same approval again. Flexibility remains the next prepared
stage rather than an already implemented or verified feature.

Before a future schema edit, inventory affected factory and native documents,
retain hash-verified recoverable backups, rewrite both relevant unit templates
with the changed native code, and run actual New Document GUI checks. Verify
conversion and reopening on isolated copies, including affected factory libraries
and the protected Toyota project. The previously inventoried project originals
remain untouched unless their replacement is separately within the agreed
delivery scope. Record unsupported historical files rather than adding legacy
loader branches. No required sidecars or per-frame native files are introduced.
This design entry itself changes neither formats nor protected Part placement.

Terminology checked against primary vendor documentation: SOLIDWORKS uses
[Make Part Flexible](https://help.solidworks.com/2023/english/SolidWorks/sldworks/t_flexible_component_add.htm)
for its spring example; Creo documents
[Flexible Parts](https://support.ptc.com/help/creo/creo_pma/r12/usascii/part_modeling/part_modeling/About_Flexible_Parts.html)
with per-occurrence varied items; Inventor distinguishes
[Adaptive geometry from Flexible subassemblies](https://help.autodesk.com/cloudhelp/2022/ENU/Inventor-Help/files/GUID-7300AC15-E23A-4259-9698-ADCFBFFE7B6C.htm).
These names inform the UI proposal; their different implementations are not a
claim of feature equivalence or of the proposed runtime performance.

## Retained hypoid scope (2026-12-05)

The user reaffirmed that hypoid gears remain on the development list. Keep the
native tooth/solid geometry work in [Hypoid gear research](HYPOID_GEAR_RESEARCH.md)
separate from the future Assembly motion coupling described here. The existing
research arithmetic is not a completed gear command. Neither this reminder nor
the interim Windows build declares the pending solid/contact verification done.

## Existing preparation

The first stage adds presentation and application navigation only. An Assembly
Tree contains Sections, Mechanisms and Assembly groups in that order. Origins,
components and authored history remain under Assembly; the Mechanisms group is
empty. Existing native identities, immediate Assembly ownership, history order
and insertion cursors remain authoritative.

Assembly and Mechanisms use the ordinary exclusive application actions and
remember the selected mode independently for each open document. Double-clicking
a group or choosing its Activate context action reuses ordinary top-level or
nested component activation. A single click selects the group without pretending
that it is a component or an exact geometric reference. Activated Parts retain
their ordinary Part applications and the displayed top-level Assembly context.

That first navigation stage exposed Selection and a disabled preparation message.
The manual command described above has now replaced that message. Definition,
drive and joint authoring remain unimplemented; selecting the application alone
continues to show construction geometry.
Switching between these applications only updates commands and Tree feedback;
it must not republish model geometry, solve mates, invoke OCCT, dirty a document
or create an Undo step. No native format extension or required sidecar is added.

The later stage will own named mechanism definitions inside the native Assembly.
The detailed proposal below separates application activation, control visibility
and motion state. Returning to Assembly restores the construction state; showing
or hiding controls alone does not move components. Rigid motion must reuse
calculated source geometry and update occurrence transforms, without regenerating
material on animation frames. The persistent contract and solver are not
implemented by this preparation.

The user clarified on 2026-12-04 that future mechanisms should reuse suitable
component-placement constraints and their exact geometric references. A shared
axis can support a rotational or cylindrical joint, depending on the remaining
constraints. Mechanisms may add drives, travel limits, transmission relationships
and grounded components. Define explicitly which placement constraints remain
active during motion; two solvers must not independently overwrite the same
occurrence transform. Construction placement provides the initial configuration,
and animation must not rewrite that persisted configuration on every frame.

A closed kinematic chain, such as a four-bar linkage, is a simultaneous constraint
system. It is not the prohibited circular authoring dependency in which each
feature needs the other's calculated geometry before it can be created. Future
mechanism design must preserve this distinction, immediate Assembly ownership,
reference identity and the existing protection of shared container placement.
These are design requirements, not implemented mechanism behavior or approval
for a new persisted format or solver contract.

Component placement definitions are currently owned by each occurrence in its
immediate Assembly's native file. Feature and Sketch references remain with
their owning feature/document. A common derived dependency index may expose those
authoritative definitions to placement, repair, regeneration and mechanisms; it
must not introduce a second mutable definition or required external database.
Use the index to schedule independent branches and invalidate only affected
results, preserving exact source/occurrence identities. Ordinary opening already
reads saved occurrence transforms without solving all mates. Planning concurrent
source loading is separate from solving a changed constraint system, and any
parallel reader must improve measured complete-open cost rather than merely
increase worker count. This shared-index design is not implemented by this note.

The user further proposed hierarchical ownership: each Assembly's common
placement/mechanism model acts only on its immediate Parts and subassemblies.
Each subassembly owns its internal placement and mechanism definitions. Display
composes the parent's occurrence transform with the child's local motion state;
the parent does not directly solve or overwrite internal child placements.
Static placement is the default configuration, with mechanisms adding permitted
motion and drives. Ordinary insertion and placement must remain available without
requiring the user to create a named mechanism first. Reuse an unchanged child
result only while its actual source/configuration inputs remain valid. Coupling
motion across Assembly boundaries requires a future explicit interface, not
implicit access to a child's internal constraints.

The 2026-12-04 code audit confirms that the current
`AssemblyDocument::calculate_placement_references()` already indexes only its
immediate `components`. A nested target contributes a dependency on its first
occurrence-path element at that level. The solver rejects a cycle before
publishing any pending placement. Ordinary `AssemblyDocument::load()` restores
the native definition and hydrates sources without invoking this mate solver.
This does not mean nested source data or display geometry are free to load; it
distinguishes existing calculation ownership from the separate opening costs.

The Windows UI gate passed five languages, Light/Dark/Light, group order, mouse activation,
immediate history cursor/reordering availability, nested Assembly and Part
ownership, native saving and zero material-calculation counts in 10.08 seconds.
It also checks the inactive application's text palette after changing theme.
The existing history-cursor, Assembly-presentation and application-tools gates
passed. The new-document test now checks that the Skeleton follows the Origin
inside the Assembly group instead of assuming those rows are direct root children.

An additional `default_origin_nested` regression stops at its older selected-Point
pixel assertion before reaching its later cases. The same failure was reproduced
with the unchanged published 2026112803 executable, commit
`de735241c1553f636c561187c2648cfa4ce86803`; it is not claimed as passing. The new
mode gate independently covers nested Assembly/Part ownership and top-level
display retention. Native Linux execution remains unverified.

## Next-release proposal: simplest coherent implementation

The user requested this implementation order on 2026-12-05:

1. Lever linkages and joints, including a closed four-bar linkage.
2. Crankshaft, connecting rod and piston.
3. Cam and follower.
4. Gear transmissions.

Mechanisms in subassemblies must be reusable in their containing Assembly.
Finish the currently authorized repairs and their release before implementing
this proposal. Separate accepted requirements from the recommended design below;
the numerical implementation, persistence schema and UI are not yet approved or
verified product functionality.

### Inputs, means and outputs

- Inputs: current calculated rigid Parts, exact native points/axes/curves,
  occurrence paths, construction placements, suitable placement constraints,
  selected moving coordinates, limits and a manual or time-dependent input.
- Means: existing reference resolution, rigid transforms, shared controls and
  renderer resources; a small mechanism-specific kinematics evaluator consuming
  those inputs. Audit reusable numerical routines before introducing a dependency.
- Outputs: valid component poses, controllable motion, clear failed/limited
  states and repeatable playback, while construction placements and ordinary
  drawings retain their authored state.

| Candidate | Assessment |
| --- | --- |
| Recalculate material or use general solid contact every frame | Unnecessary for rigid linkages; too much work and does not directly express joint intent. |
| Write a separate animation formula for every mechanism | Useful as independent test oracles, but does not scale to connected linkages or reuse. |
| One small rigid-body constraint evaluator, with direct solutions for simple subproblems | Recommended. Joints, cam contact and gear coupling contribute equations to one motion state. |

Start with planar linkage motion in a chosen plane, represented by 3D occurrence
frames. Use revolute and prismatic joints plus a grounded link. This covers the
first two stages without committing to arbitrary spatial mechanisms or a general
dynamics engine. Preserve an interface that can later accept spatial joints.
Do not force users to redraw existing rigid Parts as a second Sketch mechanism.
A skeleton Sketch is an optional authoring/reference aid.

The current placement path is not a ready-made closed-loop mechanism solver.
It solves occurrence-owned references in authoring dependency order and rejects
cycles. Reuse its exact reference resolver and established math where applicable;
do not remove its cycle rejection. A mechanism loop simultaneously relates
already calculated rigid components, without creating a source-document cycle.

### Construction state, motion state and controls

Keep three independent concepts:

1. **Construction state:** authored placements, used by ordinary Assembly editing,
   saving, BOM/physical analysis and Drawing sources.
2. **Mechanism pose:** transient occurrence transforms and unwrapped joint
   coordinates, initialized from construction state. Dragging or playback updates
   this state. A frame never edits Part geometry or commits construction placement.
3. **Control visibility:** purple handles and optional joint symbols. Hiding them
   neither changes the pose nor changes the enabled constraints or drive.

Activating Mechanisms switches commands and makes its handles operable. Activation
alone does not advance time. Returning to Assembly stops playback and restores the
construction display. Reset returns the active mechanism to its initial pose.
Escape during a handle drag restores the pose at the start of that drag.
The existing ordinary component drag commits placement on release; reuse its
interaction utilities, not that commit behavior, for mechanism manipulation.

Use the existing view with one moving Assembly. A translucent construction pose
is optional, off by default, preferably restricted to selected moving components.
It shares geometry buffers and is excluded from normal picking. It does not
require a second document or a second full Assembly calculation. A separate
viewport and explicitly selected mechanism poses in drawings can be later work.

A rotational coordinate gets a purple lever/arc and endpoint; a translation gets
a purple point with an axis; path motion gets a point on the path. Create handles
for allowed motion, not one unconditional handle on every Part. Fixed components
have no motion handle. A closed linkage can have many joints but only one
independent input. Dragging another permitted coordinate is inverse kinematics,
not an extra simultaneous drive. Keep any drive conflict explicit.

Per-joint choices can be hidden, symbol only or symbol with a valid control.
Show the active mechanism's useful controls by default; do not display every
underlying placement reference. Selection and inspection remain the ordinary
shared interaction. All eventual UI text requires cs/en/de/fr/ru and Light/Dark
verification; this design change adds no runtime UI strings.

### Manual dragging of articulated mechanisms (2026-12-07)

The user explicitly includes manual mouse dragging of a multi-joint robot arm.
Dragging a selected point/member supplies a transient target; the remaining
permitted joint coordinates must adapt together. Where several valid poses
satisfy that target, use a configurable weighted preference for joint movement
from the previous accepted pose. Larger movement penalties favor retaining that
joint coordinate. Normalize rotational/translational scales explicitly.
The user's preferred default is local compliance: the grabbed member and nearby
effective joints move most readily, while resistance increases through joints
farther along the kinematic chain. Derive default weights from kinematic graph
distance to the grabbed member, not screen/world distance, and recompute them
when the grabbed member changes. For closed loops, evaluate graph-distance
weights within the simultaneous constraint system rather than sequentially
moving independent links. A nearby joint that cannot influence the target or
has reached a hard limit must allow feasible motion through other joints.
Use a smooth finite weighting progression; verify its feel and continuity on
the actual mouse-driven robot fixture before choosing the final values.
Weights select among feasible motions; they must never relax a joint, break
loop closure or override a hard travel limit. They cannot create mobility in a
fully constrained mechanism. Preserve the chosen solution branch and use the
previous accepted pose as the next solve's starting point. Keep orientation
constraints explicit; dragging a point alone does not constrain every rotation.

Recommended numerical investigation: constrained local inverse kinematics with
bounded steps and damping near singularities, primary dragged-target tracking
and secondary weighted posture/movement preference. Retain the last valid pose
when no feasible step is available and report unreachable targets without
oscillation or branch jumps. This is a design direction, not a selected dependency
or a verified solver. References: [Buss and Kim, selectively damped least squares](https://math.ucsd.edu/~sbuss/ResearchWeb/ikmethods/SdlsPaper.pdf)
and [Drake differential inverse kinematics](https://drake.mit.edu/pydrake/pydrake.multibody.inverse_kinematics.html).
The first four-bar gates remain required; redundant spatial-arm dragging follows
with independent joint/closure equations, limits, reversible mouse motion and
measured input-to-presented-frame cost.

### Reusing placement without weakening it

Resolve the exact axes, points, planes, offset sides and occurrence paths already
used by placement. Offer suggested joint interpretations for confirmation:

- Coincident axes alone generally permit both axial translation and rotation.
  An additional axial constraint is needed for a revolute joint.
- A prismatic joint retains orientation and two transverse translations, leaving
  one signed axial translation.
- A spherical joint retains a common point and allows three rotations; it is
  mathematically simple locally but does not by itself make a complete mechanism
  well constrained. Add spatial variants after the planar gates.

A fully located Part does not become movable automatically. The mechanism
explicitly designates which placement angle/distance becomes a moving coordinate,
and which constraints remain fixed. A mechanism-only override leaves the stored
construction value intact. Do not silently drop constraints, infer a rotational
joint merely from a cylindrical face, or overrule a lock without explicit intent.

There must be one authoritative definition of each reused placement reference,
with a derived mechanism view of it, not two independently editable mate copies.
The approved schema now gives `ComponentPlacementReference` rows persistent IDs;
native mechanism bindings use those IDs. Vector row index or display order is
not acceptable identity. Added joints, drives, limits
and couplings belong to the mechanism. A convenient entry action from placement
may be considered later, without changing ordinary placement semantics.

### Solver, tolerances and branch continuity

Let q contain the selected joint coordinates and, where required, link poses.
Each joint and loop contributes an exact residual F(q) = 0. A drive adds
q_k = d(t). With a grounded frame, solve only the connected affected mechanism.
Use direct rigid-transform propagation for open chains and direct geometric
subproblems where valid. Close loops with a scaled, rank-aware numerical solve.
QR/SVD and damping are candidates to evaluate, not a committed library choice.
Never accept a least-squares compromise that violates a required joint.

Use the previous valid pose as the initial guess, bounded input steps and adaptive
subdivision. Keep the chosen assembly branch, contact side and winding count.
At a real unreachable input, retain the last valid pose and identify the reason.
Distinguish a geometric limit, a singular input coordinate and numerical failure;
a failure to converge alone does not prove that the mechanism is impossible.
Do not jump to another assembly branch to make a frame appear successful.

Position, orientation and dimensionless residuals need separate explicit tolerances
and scale normalization. Validate the original unscaled geometric equations after
each solve. Provisional development targets are 1e-8 mm for the small analytical
fixtures and 1e-8 rad angular error, with production scale/range policy to agree
and measure. Display tessellation is never the curve or surface definition.

The loop/Jacobian approach and multiple-solution issue are supported by
[Modern Robotics, closed chains](https://modernrobotics.northwestern.edu/nu-gm-book-resource/kinematics-of-closed-chains/).
The project-specific recommendation is to isolate that simultaneous motion solve
from acyclic authoring. [SolveSpace's solver description](https://solvespace.com/tech.pl)
and [linkage tutorial](https://solvespace.com/linkage.pl) provide a useful existing
CAD precedent for stepped constraint motion; adopting its library is not assumed.

### Stage 1: levers and joints

First deliver an individually driven revolute link and a prismatic slider, then
a four-bar linkage with both assembly branches, limits, reversible dragging and
repeatable full cycles where the geometry permits them. Multiple passive links
must move from one input without changing their length or default placement.

For a planar four-bar, grounded pivots are O = (0,0), D = (d,0). With crank length
a and angle theta, A = (a cos(theta), a sin(theta)). The other joint B satisfies:

```text
|B - A|^2 = b^2
|B - D|^2 = c^2
```

Circle intersection provides an independent analytical oracle, including two
branches and the reachability test |b-c| <= |D-A| <= b+c. At tangency the branches
meet; continuation requires an explicit policy and may have to stop for user
choice. Do not deduce total mobility solely by subtracting a nominal number of
constraints: dependent constraints and singular configurations need rank checks.

### Stage 2: crankshaft, rod and piston

Use the same revolute/prismatic primitives and loop closure. A multi-cylinder
crankshaft is a rigid component with phase-separated crankpins, not a separate
solver for every piston. A slider-crank oracle with crank radius r, rod length L,
slider axis y = e and slider coordinate x is:

```text
A = (r cos(theta), r sin(theta))
(x - r cos(theta))^2 + (e - r sin(theta))^2 = L^2
x = r cos(theta) + branch * sqrt(L^2 - (e - r sin(theta))^2)
```

Retain `branch` from the chosen assembly. A negative radicand beyond numerical
tolerance is unreachable, not a value to clamp into a manufactured solution.
For the in-line example r = 25 mm and L = 100 mm, piston travel is 50 mm. At dead
centre a crank-driven mechanism can continue normally; a piston-driven inverse
solution can be ambiguous. Do not stop all mechanisms merely because the piston
velocity is momentarily zero.

### Stage 3: cam, path and follower

First cam scope was reaffirmed on 2026-12-07: one exact cam curve (including a
connected native Sketch chain), one guided follower point and one drive. Prove
correct, responsive motion before extending it. General shape/shape contact,
rollers and spatial cams remain later work; do not make a generalized contact
framework a prerequisite for this first useful example.

The user noted the common spherical contact tip. A later rounded-tip variant
must account for its radius and selected normal side when solving the tip's
centre; it cannot attach the centre directly to the cam flank. A planar circular
section model is valid only under its stated coplanar contact assumptions and
must not be presented as general three-dimensional sphere/surface contact.

The user's Sketch proposal is suitable if its exact native curve is attached to
the cam's moving occurrence frame. A point on a curve alone leaves follower
orientation and potentially extra freedom unresolved; add its slider or pivot.
Keep a prescribed path distinct from physical contact with a cam flank.

Start with a planar cam and a guided point follower, then a roller follower.
For exact cam curve c(u), cam pose T_c and follower contact point p(q):

```text
Point follower:       p(q) = T_c c(u)
Roller centre:        p(q) = T_c [c(u) + side * R * n(u)]
```

Here R is roller radius and n(u) the oriented unit curve normal. Solve the
follower coordinate and curve parameter together, preserving the selected flank
and curve branch. The roller centre is offset from the flank, not a point on it.
Check curve endpoints, periodic seams, zero tangents, cusps, offset singularities,
multiple contacts and penetration; a local normal solution alone is insufficient.
Flat-faced followers require different contact equations and are later work.

The first cam stage is ideal constrained contact with an explicitly assumed
return mechanism. It does not establish that a real spring/gravity follower
maintains contact at speed. Contact loss, force, impact and spring sizing require
dynamics. Cam synthesis from a prescribed lift law is a separate later command.
These distinctions follow the definitions in
[CMU, Cams](https://www.cs.cmu.edu/~rapidproto/mechanisms/chpt6.html).

For constant-speed path travel use arc length, not constant curve-parameter speed.
Integrate the exact curve derivative and invert arc length within tolerance;
a validated cache can accelerate repeated evaluations. Specify how orientation
is held or transported along the path and how curve joins are treated.

### Stage 4: gears

Recommend a dedicated **mechanism coupling** between two rotational coordinates.
Ordinary placement still locates the shafts. Choose the ratio/tooth counts,
axis directions, external/internal mesh and initial phase explicitly. The first
implementation does not need to regenerate or collide every modeled tooth.

For positive tooth counts z1, z2 and parallel axes oriented consistently:

```text
External mesh: z1*(theta1-theta10) + z2*(theta2-theta20) = 0
Internal mesh: z1*(theta1-theta10) - z2*(theta2-theta20) = 0
Rack/pinion:   x-x0 = side * pitch_radius * (theta-theta0)
```

Angles remain unwrapped across full turns. For a common carrier, use angles
relative to the carrier. A simple sun/ring/planet set has the Willis relation
`z_s*(omega_s-omega_c) + z_r*(omega_r-omega_c) = 0`; this alone still leaves two
independent inputs before a member is grounded or a second input is specified.
Planetary trains follow fixed-axis external/internal pairs and compound trains.
Do not infer a ratio from rendered tooth counts. Exact shaft geometry and chosen
gear metadata can provide separate compatibility checks where available.

An ideal ratio is not validation of involute geometry, module compatibility,
interference, backlash, tooth strength or friction. Those are independent design
or dynamics tasks. The pitch-circle/velocity relationship is documented in
[CMU, Gears](https://www.cs.cmu.edu/~rapidproto/mechanisms/chpt7.html).

### Reusing mechanisms from subassemblies

Each Assembly owns only its immediate components' definitions. An inserted
subassembly can expose named inputs/outputs such as shaft angle or piston stroke,
plus their unit, direction, limits and stable ID. A containing mechanism references
those ports through the complete occurrence path. It must not reach into the
child and rewrite internal mates or Part placements.

Start with one-way driving of an exposed input. The child evaluates its own
mechanism, and the viewer composes parent placement with child local poses.
Two occurrences of the same source can have distinct runtime motion states while
sharing the same definition and rigid geometry. Allow a rigid/frozen child instance
where internal motion is unwanted. Referencing an existing child definition does
not copy it into a second editable definition in the parent.

The user has added YASKAWA robot STEP components to the supplier library and will
author their Assembly placements/joint references, then provide the prepared
fixture. Use that future robot for spatial-joint and nested-reuse verification.
Do not modify or import this private fixture as part of the current repair batch;
its availability does not bring deferred manufacturer-content work into scope.

Cross-subassembly closed loops are a later extension. They require explicit
boundary equations and a coordinated solve, not recursive parent/child solvers
overwriting each other. Internal variable condensation is a possible technique,
subject to measurement and singularity handling. Document dependency cycles
remain forbidden even when a kinematic constraint graph contains a loop.

### Performance and lifecycle gates

On explicit mechanism start, prepare reference geometry, joint frames, fixed
structure and required render resources once. On drag or playback, update joint
coordinates, the affected constraint group and occurrence transforms. Source
geometry changes invalidate affected preparation using actual generation and
identity. A tab switch, visibility toggle or inspection must not solve mates.

The current translation optimization still copies/prepares large CPU packets and
updates vertex coordinates; it is not already a general instance-transform motion
renderer. Measure a limited transform-based prototype before committing to broader
viewer work. Reuse exact native geometry for picking through inverse occurrence
transforms, with correct world bounds, normals, silhouettes and clipping.

Targets, not measured promises: fluid interaction on the representative large
Assembly, provisionally <=33 ms p95 presented frames and <=50 ms p95 input-to-frame
latency; record first interaction separately. Measure 100/1,000/10,000 static
occurrences with 5/20/100 moving links, repeated sources, nested instances and the
user's private large-Assembly copies. Record solve, preparation, copy, upload and
presentation times, counts and memory. No material calculation per motion frame.

Keep first-stage functionality to kinematics. A dynamics engine would introduce
mass/inertia, forces, friction, contact and integration that these requested
examples do not yet need. [MIT's multibody notes](https://underactuated.mit.edu/multibody.html)
explain how additional force equations enter constrained dynamics. This distinction
is the reason to defer it, not a claim that kinematics predicts real loads.

One drive abstraction should serve manual control, constant speed, a tabulated
motion program and eventual recording/playback. Start with one scalar input per
independent degree of freedom. Playback speed scales time; it must not alter the
mechanism dimensions. Offline video samples deterministic output times; real-time
playback may skip presented frames while retaining valid internal solve steps.

Before each stage is accepted, verify exact closure, branch/side identity,
limits and failure behavior, repeated forward/reverse motion, manual and driven
input, default Drawing geometry, unchanged source documents, two instances of one
subassembly, reference loss/repair, Cancel and definition Undo/Redo. After an
approved persistence change also verify native save/reopen, updated templates and
all affected factory assets, with Windows/Linux coverage stated explicitly.
The ordinary placement and large-Assembly performance gates must still pass.

Persistent definitions eventually belong inside `.asmz`, not sidecars. Binding
IDs, child ports, joint definitions, authored initial state and drives require a
reviewed native-format plan including affected libraries and the protected
ZE0176 production project. No file-format or protected placement change is made
by this proposal, and none is required to finish the current repair release.

### Mathematical sanity check performed on 2026-12-05

Independent Python double-precision calculations sampled 0..2*pi at 7,201 angles.
These check example equations only, not the ZIMA solver, GUI or performance:

| Example | Check | Maximum absolute error |
| --- | --- | --- |
| Slider-crank r=25, L=100, e=12 mm, both branches | Recomputed rod length, 14,402 poses | 2.85e-14 mm |
| Four-bar ground/crank/coupler/rocker = 80/20/70/60 mm, both circle intersections | Both closing link lengths, 14,402 poses | 3.56e-14 mm |
| Eccentric circular cam R=30, eccentricity=7, guide offset=3 mm; point and R=5 roller | Cam radius and contact distance, 14,402 poses | 1.43e-14 mm |
| 20:60 external/internal pairs and carrier-relative relation | 603 algebraic phase checks | 2.85e-14 rad*teeth |

The four-bar fixture stays away from its branch-merging singularity. These samples
do not validate arbitrary spline cams, a general iterative solver, singular
continuation, contact feasibility, nested coordination or performance. Those
remain explicit implementation gates rather than inferred success.

## Point targets, adopting poses and trajectories (2026-12-08 discussion)

The saved GP10 arm now provides the acceptance fixture for independent spatial
joint control, including its middle joint. Native marker equations and actual
GUI drags passed for all three existing joints; see the continuation verification
record. This does not establish inverse kinematics or trajectory playback.

The user proposed selecting an attachment point on the moving end and asking
the mechanism to reach a target point. Reuse an existing native point or ordinary
Point authoring; a complete tool solid is not required. Position-only targeting
does not imply an orientation target. Preserve joint stops, prefer continuation
near the accepted pose, verify the endpoint equation independently, and reject
unreachable targets without changing accepted state. Singularities and multiple
branches require explicit tests before exposing this command.

The user clarified that adopting a reached pose means **new ordinary component
placement in the Assembly**, not merely a different mechanism playback start.
This is a distinct, undoable command. It must reconcile construction constraints
with the adopted placement: writing transforms while retaining contradictory
global-plane equations would allow the next regeneration to undo the result.
Do not silently remove, replace or reinterpret authored constraints. The command
needs a concrete placement-ownership design and native/GUI verification before
implementation; transient motion alone is not evidence that pose adoption works.

Family regeneration must resolve each active variant's own mechanism and stable
reference identities. Missing members retain their definitions and last valid
frames; unavailable dependencies must not collapse a chain to an Origin or cause
nearest-object substitution. A restored member can resolve by its native identity
on explicit regeneration. Repeating an unsatisfiable solve is not a repair.

The user explicitly placed **both trajectory workflows in future scope**:

- Author an ordinary Sketch/3D curve and bind the selected moving point to it.
  Follow exact curve identity, direction and branch; verify the whole traversed
  path, not only its endpoint, against reachability and joint stops.
- Record the trajectory of a selected native point during mechanism motion.
  Persist sampling/interpolation meaning and tolerance when producing an authored
  curve; do not present a display polyline as exact mechanical geometry.

These trajectory additions are not release gates for the current repair,
spatial-mechanism and Part-flexibility package. They remain unimplemented.

The user further clarified that an ordinary Assembly Sketch or 3D Curve may
already define the path. Mechanisms must consume that existing native geometry,
not require another drawing inside a separate mechanism editor. Bind an exact
point-on-curve coordinate and connect the moving member/tool point to it; retain
curve identity, traversal direction, branch and permitted interval. Source edits
invalidate preparation and resolve on explicit regeneration. External source
geometry stays read-only and immediate Assembly ownership still applies.

Final workflow clarification: all ordinary curve drawing and point creation,
placement and constraint authoring remain in **Assembly**. Mechanisms only
consume those native references and may generate the recorded trajectory of a
selected moving point. Do not duplicate Sketch/3D Curve/Point editors in the
mechanism workspace. The user also explicitly deferred speed profiles,
acceleration/deceleration and motion optimization to a later stage.

## Manual control and separate motor command (2026-12-08)

Manual dragging does not require an authored motor or driven-joint selection.
Prepare chooses an initial movable joint for the runtime control only; the native
definition retains an empty `driven_joint_id`. Spatial joints can then be selected
individually in the Tree. Grounding, connected support geometry, authored limits
and solver feasibility still apply. Incomplete or disconnected definitions report
their preparation failure without changing construction placement.

The requested **Motor** command is a separate future feature: select what will be
moved and how it will be driven. Do not equate this with the initial joint chosen
for a manual grip, or require it before manual dragging. Its command, icon and
drive-definition workflow have not been implemented in this repair.

The Mechanisms Tree group exposes New mechanism. Individual definitions have a
distinct mechanism icon, Properties and deletion. The redundant management command
is removed from the right toolbar. Unselected grounding markers are yellow;
selected markers use the existing cyan inspection state. Joint symbols are visible
before preparation; the purple handle controls a prepared manual movement.

Verification and remaining placement/performance issues are recorded in
`verification/20261208-manual-motion-and-import-origin.md`.
