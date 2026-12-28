# Routing design

This is a working specification for a future Assembly command. The current
[Relations editor](RELATIONS.md#routing-ports) already defines named routing
ports in Parts and Assemblies. The routing behaviors below are design decisions,
not a shipped route generator.

## Paths and nodes

First author a Sketch or 3D Curve. Assign a library profile to the selected
path or segment. Routing will support Parts and subassemblies as components.
Every oriented curve has a start node and an end node. Retain the identity of
the source geometry and its traversal direction. A route may introduce extra
nodes without cutting the source Sketch or 3D Curve.

Keep the following concepts distinct.

- A node is a connection location on the route.
- A segment uses authored curve geometry between nodes.
- A component port identifies the seat, axis and optional roll direction.
  A generated member needs a start and end port, even when it is curved.

## Straight stock

Expose the maximum length of a single straight piece in the library profile's
Relations. The proposed name is `MAX_LENGTH`. This is separate from the
existing actual length `L` used by the stock description. Avoid any fixed
assumption about commercial lengths across the engineering tables.

Place full pieces from the selected start, then a final piece for any positive
remainder. Introduce a route node at each joint. A 13,200 mm line with a
6,000 mm limit produces 6,000 + 6,000 + 1,200 mm. A 12,000 mm line produces
two pieces without a zero-length third member. Recompute the split when the
source length changes. Preserve the single authored line.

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

## Still to define

- Treatment of sharp corners and branches in a polyline.
- How to choose orientation and roll for asymmetric profiles.
- Insertion depths, ambiguous directions and minimum acceptable offcuts.
