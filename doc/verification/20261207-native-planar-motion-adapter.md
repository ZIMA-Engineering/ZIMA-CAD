# Native Assembly to planar motion adapter

Status: shared C++ preparation and transient occurrence transforms verified on
Windows. This library is not yet connected to a user-facing mechanism command,
the View motion renderer or playback. Linux remains unverified.

## Contract and lifecycle

`zima_assembly_mechanisms` consumes the existing schema-53 mechanism definitions
through `PreparedPlanarMotion`. It resolves exact authored point/axis supports
with the public Assembly resolvers once during preparation, including native
Point/Axis containers, source Origins, owning-Assembly anchors and nested leaf
geometry. Nested references drive only their immediate owning component.
No shared placement solver, native format or factory template was changed.

Motion returns rigid deltas in the owning Assembly frame. Positions, directions
and inverse point transforms share that matrix. The source frame's out-of-plane
depth and orientation are retained. The renderer must compose the containing
Assembly frame, use the inverse transform for picking and retain construction
geometry separately. Returning to construction resets the deltas to exact
identity. The implementation updates an existing small vector; it does not copy
or upload the source mesh.

Construction bearings are derived from each component's native Z-Y-X frame,
projecting local X into the mechanism plane (local Y when X is normal to it).
Revolute coordinates are unwrapped second-minus-first bearings. Prismatic
coordinates are the anchor separation along the first support's directed axis.
Consequently source order can reverse the sign. Preparation preserves the
initial phase; it does not initialize every component angle to zero. A future
authoring dialog must present this coordinate/phase convention explicitly.

The originating `AssemblySession` owns the preparation lifetime. Its identity,
document identity/address and geometric generation guard every motion request.
Commit, Undo/Redo, changed source geometry and source loss invalidate preparation.
An invalidated request retains the last accepted transient pose. Appearance-only
publication does not invalidate geometric preparation. No step modifies native
placement, the source Parts, the session revision or its Undo stack.

## Ordinary placement and supported boundary

Point coincidence and normal-to-plane coaxiality can supply a revolute joint;
in-plane coaxiality supplies a prismatic joint. Stable placement-row IDs survive
row reordering. Explicit native reference pairs can close a loop independently
of construction placement. Authored mechanism limits are enforced atomically.

Grounded occurrences require an explicit release before they can move. Every
ordinary mate must be consumed by a joint, explicitly released, or proven
invariant: the initial supported invariant is a seating-plane equality parallel
to the mechanism plane. An unconverted constraint is rejected during preparation.
Incoming mates from nonmember components to moving members are rejected as well;
the caller must include the dependent components in the mechanism.

Released placement rows with limits are deliberately rejected at this stage.
The conversion between an existing 0–360 degree placement limit and an unwrapped
mechanism coordinate still needs its explicit phase/side mapping. The adapter
does not silently discard those limits. General retained angular/tangent mates,
spatial joints, cam chains and deformation are not implemented here.

An optional plane reference must still agree with its retained authored frame.
Missing or changed support requires definition repair; the last-valid frame is
not used as evidence that the changed support is valid.

## Verification

The fixture authors and saves four real Parts with ordinary Body history and
native Point or Axis containers, then saves/reopens the Assembly and mechanism.
The first trial used an incorrect Point-Origin semantic key in the fixture; it
was corrected to the actual authored `point` reference. Production reference
resolution was not changed to accept an invented alias.

- 2,304 forward/reverse poses across 16 combinations: point/axis support,
  both four-bar branches, scales 0.01/1, and XY/rotated 3D frames.
- Independent circle-intersection oracle checks full world positions of two
  off-axis/depth witnesses on every body, inverse transforms and planar normals.
- More than one full turn in each direction preserves unwrapped phase and branch.
- Native slider, repeated shared source, owning-Assembly ground/plane and nested
  Part-in-subassembly reference cases passed.
- Missing members/references, wrong branch, grounding release, retained seating
  planes, unreleased/incoming constraints and missing/reordered row IDs passed.
- Limits, unchanged input, exact Reset, stale-source rejection, appearance-only
  refresh and Commit/Undo/Redo invalidation passed.
- Zero body calculations after fixture preparation; unchanged serialized
  construction, revision and Undo stack; stable transform-vector allocation.

Final build: `build/verification/planar-motion-build-1207-c.log`.
Final native result: `build/verification/planar-motion-tests-1207-c.log`.
The existing planar-core and native-definition suites also passed; logs:
`build/verification/planar-motion-zima_cpp_planar_mechanism_tests-1207-c.log`
and `build/verification/planar-motion-zima_cpp_planar_mechanism_native_tests-1207-c.log`.

Observed synthetic averages on this Windows host: 1.578 ms preparation and
0.0298 ms for the complete native move plus occurrence-transform publication.
The latter includes bounded continuation for roughly ten-degree input steps.
These observations exclude rendering, picking and GUI input-to-frame latency;
they do not establish large-Assembly responsiveness. A renderer/picker prototype
with end-to-end measurements is the next required gate.

Localization review: no user-visible controls or strings were added. Preparation
uses structured native error codes and separate authored IDs; a future GUI must
translate these codes in all five languages before exposing them.
