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

The [C++ draft](../../cpp/research/component_inputs.hpp) and
[component tests](../../cpp/tests/component_input_tests.cpp) run in
`zima_cpp_component_input_tests`. They exercise explicit declarations,
immediate occurrence lookup, source identity, a dependency graph supplied by
the caller, unit conversion, local Relations and private copies of actual
Part and Assembly definitions. The test drives Revolution and Bend parameter
slots through 60°, 45°, 120° and 60°, with one document using radians.
It checks equal requests on a shared source, a separate variant identity,
and rejection of conflicting requests, missing permission, a skip across a
subassembly, incompatible units, calculated drivers, a second local writer,
a failed requirement, zero tangent and cyclic paths.

The test supplies synthetic feature definitions and a separate member ID.
It does not calculate the elbow or sheet solid, persist bindings, create
Family rows or write a source. The draft is outside the desktop application.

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

For integration, resolve the selected Sweep face back to the exact authored
2D or 3D rail and oriented section. Use its analytical or tolerance-controlled
arc length and carry a parallel-transport frame between constrained stations.
Weight bending by local stiffness and reject invalid endpoint or radius
solutions. In a mechanism, capture the complete pose before a trial step,
check every span before publication, locate the first limit along the
stepped path, restore the checkpoint on failure and report the limiting
occurrence and missing length. Test reverse motion, large time steps,
multiple simultaneous limits and repeated simulation. Preserve the nominal
source model. Reuse the existing tension/compression spring coordinate for
an extensible straight element. No mechanism stop or new flexibility mode
is wired into this development binary.
