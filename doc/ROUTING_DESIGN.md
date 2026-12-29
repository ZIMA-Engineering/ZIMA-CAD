# Routing design

The first Assembly Route command reuses Frame layout and the
[Relations editor](RELATIONS.md#routing-ports). It accepts a mixed selection of
Sketches and 3D Curves with straight segments and circular bends. Round tube chains can
turn in multiple planes. Keep branch junctions and non-circular connected
sections in one plane. Independent spans may lie in different planes.
For interpolating splines see the [spatial spline tube](HEATING_LIBRARY.md#spatial-spline-tube).
Explicitly included
two- and three-port components on straight runs trim stock at their seats.
Single-port heads can terminate a free straight end. The
[heating library](HEATING_LIBRARY.md) publishes ports on square tube ends,
including the exact tangent axes on bent stock. Check the available length
between adjacent elbows before publishing pipe stock. Let the designer edit
the original layout when the seats cross or touch.
Route can now generate EN 10253-1 type 3D elbows at two-arm mitre nodes.
See [catalogue matching and clearance](HEATING_LIBRARY.md#elbows-at-route-nodes).
[Insert flange set](HEATING_LIBRARY.md#flange-sets-on-straight-runs)
places two flanges and an installed gasket on a straight run.

## Fittings positioned by distance

Insert a Part or subassembly using the Assembly file manager. Include the
occurrence in Route, select its straight tube segment and enable **Position
on run**. Choose the component, a reference end and the named port facing
that end. Enter the distance from the reference end to the midpoint between
the two port seats. Roll is measured around the direction away from that end.
A free component must expose exactly two opposing, coaxial ports in Relations.
The route cannot take control of a mated or generated component, a set layer
or a fitting already assigned to another route.

Both seats must leave positive pipe lengths, including at the next fitting
or elbow. Fix insufficient clearance by changing the distance or the layout.
Explicit regeneration follows the selected point and both port names. The
Assembly stores these references, the distance and the roll in route record
version 5. Earlier records still load with no positioned fittings. Turning
positioning off leaves the occurrence at its current placement. Included
components without a distance constraint still trim the pipe at their fixed
positions.

## Branch openings

**Open tee branches** cuts the near wall of a straight through pipe at a
straight tube saddle. It is off by default, including for previously saved
routes. The catalogue bore of the branch defines the cylindrical cutter.
An oblique branch produces the corresponding angled opening. Neither the
profile roll nor the order of the branch endpoints changes the selected wall.

The operation runs on the generated project Part after fitting seats and
stock divisions have been resolved. Keep the whole opening inside a single
piece and choose a branch with a bore no larger than the through bore.
A saddle is not a separate tee fitting. A fitting that trims away the
saddle also removes this cut. The setting does not drill bends or split
rails. It creates no machining features in the factory source.

## Connected round tubes in space

Select the line segments of a 3D Curve or combine a Sketch and a 3D Curve.
Choose a circular tube. A two-arm corner uses a weighted mitre in the plane
of its two local directions. Alternatively select the node and enable the
catalogue elbow. A line and an authored circular bend meet at a tangent.
A change of plane between two corners does not require an extra Sketch.

For a straight span, let **t** denote its axis, **u** its transverse direction
and **v** = **t** × **u**. Each end has an independent reach gradient in
(**u**, **v**). Its length determines the extreme blank allowance and its
azimuth orients the corresponding datum plane. The two cutting planes need
not be parallel. The shortest wall is the span at the axis minus the tube
radius times the magnitude of the sum of the two gradients. Recompute the
directions from the authored runs, including after reversal. No additional
per-end orientation record is required in the Assembly.

For example, route DN 50 from (0, 0, 0) to (400, 0, 0), (400, 500, 0)
and (400, 500, 300) in millimetres. With mitres the middle tube has two
45° cuts a quarter turn apart. Two 90° catalogue elbows of radius 76 mm
leave 348 mm between their tangent seats. The native tests compare the
calculated planar faces with the two intended planes at several rolls,
then check the assembly with elbows after reopening.

## Network simulation and measured component characteristics

Use **Simulations → CFD → Pipe network (1D)** for steady network studies.
Select a Route and define boundary conditions at its free ends. Use the
original run IDs and point identities, independent of changes to stock splits.
A junction has one hydraulic potential. Conserve mass there and solve all
branch flows together. Add pressure losses along a series path at the solved
flow rate. Downstream FEM should receive wall pressure relative to the outside,
fluid weight and momentum reactions on bends, with occurrence identity,
units and coordinate frame. Structural supports and material then determine
stress. Avoid double counting end thrust or any detailed CFD contribution.

### Planned workflow from 3D CFD to a library characteristic

1. On a Part or subassembly lacking catalogue data, select its named ports.
   Run a detailed **Internal flow (3D)** study on the connected fluid volume.
   Check its closure, cap the intended openings, and verify outward normals.
2. Sweep flow rate in both applicable directions at a specified medium,
   temperature and valve position. For a tee also sweep the branch split.
   Use area or mass-flow averaged port measurements with a documented
   convention. Correct for elevation and velocity head when converting static
   pressures to irreversible loss. Retain the reference section for each ζ.
3. Review the pressure-loss curve Δp(Q), residuals, mesh convergence, mass
   balance and valid operating range. Show the resulting ζ or Kv only where
   applicable. Keep separate curves for direction, position and fluid as needed.
4. On explicit confirmation, write the characteristic with units, port IDs,
   source study, geometry revision, configuration and provenance back to the
   owning native document. Respect read-only libraries and support Undo/Redo.
   Do not overwrite catalogue values automatically.
5. The 1D study can reuse this data without meshing that component again.
   Flag changed geometry, ports, media, missing samples and requests outside
   the measured range. Never silently extrapolate or charge both an internal
   3D loss and its reduced 1D characteristic on the same component.

The 3D sweep and characteristic write-back remain design targets.
The first structural transfer creates an independent Assembly FEM study
with one mean static gauge pressure per straight stock piece. Inspect the
inner cylindrical faces and add supports and connections. No automatic
bend reactions, momenta, fluid weight or end closures are included.
Recreate the snapshot after hydraulic changes.

### Current 1D calculation

The versioned `pipe1d-v1` Assembly study saves the Route ID and the
conditions at each run endpoint in the existing CFD study table. Inputs
use SI units internally. The editor uses Pa, m³/h, m/s, mm and mPa·s.
Positive flow and velocity enter the network. A fixed total pressure or
an atmospheric opening supplies a reference in each connected network.
An outlet to atmosphere has zero static gauge pressure. On inflow this
boundary represents a still reservoir at zero total gauge pressure.
The positive Z direction is up. Liquid defaults approximate water at 20 °C.
Air uses constant density with a model limit of 0.3 Mach at 343 m/s and
5% of standard atmospheric pressure in static gauge magnitude. This excludes
compressed air systems with substantial density changes.

The network uses round CHS and PT family sizes, the internal diameter
OD − 2t, the centreline lengths of authored lines and arcs, and a common
absolute wall roughness. Stock splits leave hydraulic resistance unchanged.
The model assumes hydraulically connected intersections and ideal junctions
unless an included fitting specifies losses. This does not certify CAD
fluid volume closure. In particular a T joint still needs a physical opening.

Two-port components may supply a nonnegative dimensionless `FLOW_ZETA`
(referenced to the first declared port), or a positive `FLOW_KV` in the
catalogue convention of m³/h of water at 1 bar pressure drop, for liquids
only. A relation may compute the scalar for the active valve position.
Alternatively declare one nonnegative `FLOW_ZETA_<port name>` per leg,
for example `FLOW_ZETA_A`, `FLOW_ZETA_B`, `FLOW_ZETA_C`. Use identifier-safe
port names for that convention. A three-port fitting requires all three
leg values. They are series losses to an ideal common junction. A measured
flow-split-dependent tee requires a more general characteristic.

Solve continuity and the signed energy equation together. A Newton update
reduces the system to a weighted nodal Laplacian solved with preconditioned
conjugate gradients. Use the Darcy–Weisbach pressure drop and the Churchill
friction factor with the analytic laminar limit. The calculation checks
flow, energy and step residuals. An invalid network or unconverged solve
does not publish results. See the [Pipe Flow Module theory](https://doc.comsol.com/6.4/doc/com.comsol.help.pipe/PipeFlowModuleUsersGuide.pdf#page=55)
and [KSB loss coefficient definition](https://www.ksb.com/en-global/centrifugal-pump-lexicon/article/loss-coefficient-1118308).

## Paths and nodes

First author the centreline geometry. A single routing selection can mix
2D Sketch entities and 3D Curves. Map them to a common Assembly frame,
derive route segments from that selection, then assign a library profile
to the selected path or segment. Routing will support Parts and subassemblies as components.
Every oriented curve has a start node and an end node. Retain the identity of
the source geometry and its traversal direction. A route may introduce extra
nodes without cutting the source Sketch or 3D Curve. A derived segment
retains a link to its source occurrence, curve identity and interval. A
manufacturing split further divides a segment into stock pieces. A change
to the stock length alone must not redefine the authored route.

Keep the following concepts distinct.

- A node is a connection location on the route.
- A segment uses authored curve geometry between nodes.
- A component port identifies the seat, axis and optional roll direction.
  A generated member needs a start and end port, even when it is curved.

## Junctions

Build connectivity only from the selected curves. Count incident directions,
including both sides of a through curve when a selected branch terminates
on it. This gives a three-way node even with only two selected curves.
Split the through curve logically at the contact for routing, keeping the
source geometry intact. Use the actual curve and the document tolerance to
check contact in 3D. A crossing in screen space is insufficient.

## T joints

With no fitting, keep the through member continuous. Trim the branch to its
surface, using a saddle cut on a round tube. Use the existing frame through
member selector when there is no unique straight pair. Offer **Create flow
opening** separately from the branch trim. In pipework, cut just the near wall
to the branch's flow passage. Preserve the opposite wall. A structural frame
can keep the wall closed. Source documents still own their material features.
In particular, including an existing read-only component does not grant
permission to cut its source.

With a three-port tee, end all three runs at the corresponding seats. The
fitting owns the passage. Do not cut an extra hole through its body.

## Corners without a fitting

Use the frame layout's weighted mitre at a sharp two-member corner with no
fitting. The common cutting plane accounts for both effective profile widths.
For equal widths it bisects the angle. Reversing the source line order must
preserve the cut. For a spatial route derive the corner plane from the local
incident directions. Verify the cross-section orientations in that plane
before applying the existing frame solution. Do not treat all spatial joints
as a single planar frame.

A fitting replaces the mitre with its own seat limits. A tangent continuation
does not by itself create a mitre. Keep the existing frame controls for
end adjustments where applicable.

## Straight stock

Expose minimum and maximum lengths of a single straight piece in the
library profile's Relations. The supported names are `MIN_LENGTH` and
`MAX_LENGTH`. These limits are separate from the existing actual length
`L` used by the stock description. Avoid any fixed assumption about
commercial lengths across the engineering tables.

Place full pieces from the selected start, then a final piece for any positive
remainder. Introduce a route node at each joint. A 13,200 mm line with a
6,000 mm limit produces 6,000 + 6,000 + 1,200 mm. A 12,000 mm line produces
two pieces without a zero-length third member. Recompute the split when the
source length changes. Preserve the single authored line.

Rule for a short remainder after fitting seats have been resolved:
use the smallest possible piece count, then keep the earliest pieces as long
as possible. A 12,200 mm run with limits of 500 and 6,000 mm produces
6,000 + 5,700 + 500 mm. If necessary, borrow from several previous pieces.
For usable length `D` and limits `m` and `M`, require `0 <= m <= M`,
`M > 0` and `D > 0`. Use `n = ceil(D / M)` and check `n*m <= D`. For
each piece, reserve the minimum length of all remaining pieces. Handle
boundary comparisons with the model's length tolerance. Report an
infeasible span without moving fixed components or creating invalid stock.

## Swept profiles

Use the library profile or Sketch as a sweep section along the exact path.
This applies to a 3D Curve, fillets and other nonlinear spans. A continuous
swept member has both endpoint ports and is exempt from the straight-stock
length limit. A smooth fillet by itself requires no separate elbow.

## Components along the path

Both workflows can be used on one route.

1. Insert a Part or subassembly at a node or somewhere on a curve. An elbow
   uses the incoming and outgoing directions. A valve placed within a span
   introduces a route station. Orient new components using their named ports.
2. Include selected existing occurrences in the route calculation. Read their
   actual port frames. Keep their placements and mates fixed and adjust the
   route to them. Removing an existing occurrence from this calculation must
   leave the Assembly occurrence intact.

An elbow from the engineering tables should adjust to a node through an angle
input in Relations, following the corner FORM convention. The proposed name
is `BEND_ANGLE`. Use the turn between the incoming and outgoing path tangents.
An included angle of 135° between the two outward arms calls for a 45° elbow.
For unit vectors pointing away from the node, compute the turn as
`atan2(norm(cross(a,b)), -dot(a,b))`. The plane of the elbow is ambiguous for
collinear arms. Detect that case before constructing a frame.

Regeneration must evaluate the angle, rebuild the elbow and resolve its ports
before calculating pipe lengths. The angle belongs to the individual instance.
The existing component input mechanism rejects conflicting drives to the same
source. Distinct per-instance geometry therefore needs an explicit strategy
before placing several angles from one library source.

A complete Assembly can occupy a node just like a Part. For example, a valve
assembly publishes its inlet and outlet on the two outer flange seats. The
route positions the entire occurrence. Its internal mates remain owned by
that Assembly.

Resolve the seats of included fittings before dividing straight stock.
Terminate the adjoining pieces at those seats. Do not generate pipe through
the body of the fitting or duplicate the already placed component. For an
ambiguous match present possible branches and ports to the designer.
Read a subassembly's published ports in the correct occurrence frame.

## Placement and interaction

For placement on a curve, reuse the Point command's reference entry and
distance control. Select the curve, the end to measure from and the distance
along the curve. Store the identity of the selected end. A valve 800 mm from
the end stays 800 mm from that end after a length edit. An out-of-range
station requires repair. Do not silently clamp it, swap ends or replace the
underlying curve with a sampled polyline.

Reuse the existing Sketch, 3D Curve, Sweep, frame member, Relations,
component selection and placement paths wherever applicable. Use the same
field activation, independent inspection, middle-button confirmation and
Undo/Redo behavior as the corresponding commands. Keep routing-specific
logic focused on connectivity, seat resolution and piece lengths.

## Orientation

Follow the frame construction controls. Reversing a member exchanges its
ends. Rolling it about its axis is independent of reversal. Preserve the
choice for each occurrence through regeneration. A port's outward axis
opposes the mating axis. A clocking reference can constrain roll, for
example by pointing to a particular flange hole. Do not invent a roll
constraint for a free port.

Offer only orientations that keep all required ports connected. Two
non-collinear leg directions generally constrain the plane of an elbow.
If an attempted flip or roll cannot preserve those connections, keep
the last valid placement and identify the conflicting port.

## First integration example

Start with a long straight run in a 2D Sketch and a branch defined by a
3D Curve. Insert an adjustable elbow at an oblique corner. Position a valve
by distance from the chosen end, then repeat with an already placed valve.
Check the two adjoining lengths and the stock split. Test the branch with
a tee and with a saddle, both with and without a through opening. Change the
source geometry and verify the chosen end, port identities, roll and member
ownership after regeneration, save/reopen and Undo/Redo.

## Details to refine during prototyping

- Port mapping on asymmetric three-way fittings.
- How to choose orientation and roll for asymmetric profiles.
- Insertion depths, ambiguous directions and the treatment of missing limits.
