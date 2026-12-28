# Geometry-driven component inputs and flexible routes

## A common input for an elbow and a sheet corner

A source document should declare which inputs a parent Assembly may supply.
The parent selects an immediate occurrence and binds an exposed input to
an independent construction, parameter or expression. The source keeps its
own Relations and decides how to map that input to dimensions. Placement
remains a separate question, owned by the immediate Assembly.

For example, the author exposes `turn` as an angle. A route has two directed
tangents. Use the incoming travel direction and outgoing travel direction
to calculate the unsigned turn using `atan2(|in × out|, in · out)`. An
included angle of 120° gives 60° of travel deflection. The elbow maps
`turn` to its revolution angle. The corner may map it to an inside angle,
an allowance or a Bend parameter through a different expression. Keep the
chosen orientation and tangent sense separately. Collinear tangents alone
cannot define roll. A port frame or a selected oriented plane must supply it.

The [input contract](../../cpp/modules/workspace/include/zima/workspace/component_inputs.hpp) and [component tests](../../cpp/tests/component_input_tests.cpp) now include a real elbow. The Relations editor and explicit Regenerate support lengths and angles. See [Component inputs](../RELATIONS.md#component-inputs). The command test checks an open source, cold reopening, repeated edits, volume, shared requests, refusals and grouped history. The lower-level test also covers a Bend angle and radian conversion. A separate Family instance and geometric route selection remain design work.

## Proposed Regenerate transaction

1. **Declare inputs in the source.** Each declaration has a stable ID, display
   name, quantity, admissible range, default and optional geometry kind.
   Start with exact lengths and angles. Support point, directed axis, plane
   and rigid coordinate frame as typed values. The user can replace an
   input reference in the shared reference cell. A consumable frame has an
   origin, a normal, a roll direction and an explicit choice of side.
2. **Resolve in the immediate owner.** Bind the occurrence ID and exposed
   source input ID. Resolve exact references on the current upstream
   geometry. Convert points and directions to the agreed component frame.
   Passing a value to a subassembly lets its own Relations address its
   children. A top Assembly cannot position a grandchild directly.
3. **Prove the evaluation order.** Construct edges for each independently
   evaluated stage. Include local assignments in all branches, external
   references, geometry measurements, Family evaluation, placement dependencies
   and existing consumers of affected sources. A typical valid chain is
   layout → measured turn → declared input → local feature → mates → results.
   Reject feedback from a driven face, post-solve pose, mass or downstream
   measurement to its own input. Report the full cycle. A stored numeric
   input is a value transfer at Regenerate. Persisting a reverse Part
   reference to the parent Assembly would create a file dependency loop.
4. **Merge requests before writing.** Key by authoritative source document,
   resolved Family member and input. Convert to canonical units once and
   compare using declared tolerances. Coalesce equal demands. Reject
   incompatible values and missing, ambiguous or locally driven targets.
   Different angles require distinct variants or independent documents.
   An unloaded project that also uses the source cannot be inspected without
   a dependency index. Integrate ownership checks with PDM before promising
   global conflict detection.
5. **Stage and publish once.** Only explicit Regenerate reads current open
   sources and pending changes. Prepare private drafts, check local requirements,
   calculate new solids, resolve mates and dependent operations and verify all
   participant revisions again. Publish a single multi-document change with
   coordinated Undo/Redo. Failure leaves every prior revision and valid
   frame intact. Unchanged values produce no calculation and no Undo record.
   Do not save silently or trigger propagation on tab activation.
6. **Enable persistence only with conversion and verification.** Agree a
   version transition, empty declarations for old documents, factory and
   template migration, immutable version-9 fixtures, protected project copies
   and save/reopen, Undo/Redo and GUI gates before authoring live bindings.

The relevant Creo precedents are the distinction between
[model identity and occurrences](https://support.ptc.com/help/creo/creo_pma/r2027/usascii/fundamentals/fundamentals/Using_a_Session_ID_of_a_Component.html),
[relation evaluation order](https://support.ptc.com/help/creo/creo_pma/r2027/usascii/fundamentals/fundamentals/About_Order_of_Evaluation_of_Rela.html)
and [selection of the target model](https://support.ptc.com/help/creo/creo_pma/r13/usascii/assembly/asm/About_Enter_Relations_in_Assembly.html).
ZIMA should use durable native identities. Session numbers and labels are
unsuitable persistence keys.

## Flexible hoses, cables and ribbons

The [single-span experiment](../../cpp/research/route_span.hpp) starts from
a supplied neutral-axis length, two anchors and an oriented bend plane.
It uses two parabolic arcs meeting at a common maximum with continuous
tangent. The bias controls the location of that maximum. For half-width
`w`, rise `h` and `k = 2h/w`, the half-length is

```text
w / 2 * (sqrt(1 + k²) + asinh(k) / k)
```

The straight limit is `w`. Bisection brackets the rise between zero and
half the neutral length. The target residual is 1e-12 relative. The absolute
endpoint tolerance is 1e-9 mm. A span longer than the available length
returns no candidate. Exact tautness permits motion back toward slack.
A projected bend direction parallel to the span is ambiguous and rejected.
The width frame rotates by a specified total twist times normalized arc
length. Offsets in this frame keep the pitch between four adjacent strands.

`zima_cpp_route_span_tests` covers 72 combinations of planar and inclined
spans, three biases, four extensions including tautness and three twists.
An independent 20,000-chord check bounds length error to 0.000005 mm for
these 150 mm cases. Test sections also check orthogonality, pitch and end
rotation. Extending to 150.01 mm fails, and a later 135 mm pose succeeds.

This model conserves the neutral axis. Under twist each lane can have a
different physical length. Independent inextensible conductors require
additional strain constraints or explicit sliding. The free-tangent
single-span solution is insufficient for prescribed connector tangents,
multiple clips, contact, minimum bend radius or a generally nonplanar path.

## Body flexibility for sweeps

The production path uses the native Sweep request. Bind a face or the
feature of one open 2D or 3D solid Sweep on an unscaled Body. The stable
feature and terminal point IDs identify the route. A version 3 flexibility
record stores the minimum bend radius and bow bias for a hose. Existing
spring records keep their versions. The original solid remains authoritative.

In a linear trial the last endpoint moves along the chord of the last span. Earlier points
stay in place. Each exact line, arc or cubic interval has its own neutral
length. Rounding intervals also keep their own budgets. An automatic smooth
junction can turn with the last span when the preceding interval has slack.
Prescribed tangents keep their authored directions. The end frame follows
the change in tangent. A section rotates as a unit, preserving existing
offsets and twist. This does not impose a separate length on each strand.

Adaptive Gaussian integration measures the rail. The solver brackets the
bow amplitude and checks speed and curvature bounds over each interval.
The Part linear tolerance governs length and radius acceptance. Zero
disables the radius check. Reaching the remaining slack limits extension.
An incompatible tangent or bend rejects the attempted pose. A linked
prismatic joint uses the same prepared motion with the sign of its ratio.
The motion preview deforms the viewer mesh only. The nominal BRep is
unchanged. Use a tension or compression spring for extensible material.

### Moving fittings in a spatial mechanism

The Assembly stores an optional version 2 flexible input with two immediate
occurrence IDs. Unversioned inputs convert to the original single joint and
ratio. A fitting follows the native sweep station and tangent. Its initial
offset from the carrier is fixed by the construction pose. With H for the
hose occurrence, C for its carrier and 0 for construction, each fitting
delta in current hose coordinates is `H⁻¹ C C₀⁻¹ H₀`. The renderer applies
the hose occurrence pose once. Grounded components are valid supports.

A common motion of both ends of a single interval moves it rigidly. For a
change in relative pose, cubic Hermite corrections impose the two terminal
derivatives. The bow has zero value and derivative at both ends. Analytic
length and radius tests run on the affected end spans and their immediate
neighbours. Each free, smooth intermediate grip shares a rotation with its
neighbouring spans. The grip position remains fixed in the hose frame.
An authored intermediate tangent prevents this rotation. The existing ΔL
limits apply to the change in the last span’s chord length.

For display, transport the section width along the original and deformed
tangents. Distribute the residual roll by material distance. The integer
number of turns follows the last accepted pose and is part of each motion
checkpoint. Use increments below half a relative turn. A pair of endpoint
orientations alone cannot distinguish multiple revolutions in one step.
Reset clears this transient state. A failed trial restores geometry and
turns together. The Assembly stores the mountings and the nominal route
stays in the Part.

A rejection means this shape family could not produce an admissible pose.
It does not prove that every possible route is infeasible. Self-contact,
independently moving intermediate grips, stress and strand strain remain
outside the kinematic preview.
