# Assembly Sketch lifecycle investigation

## Scope and evidence

The user reported delays while creating a Sketch directly in the representative
ZE0064 Assembly, including an unreferenced four-segment rectangle. This is
distinct from editing a component Part in its own tab or activating it in place.
The user also requested a command-lifecycle review in both Assembly and Part.

The private copied fixture is under `build/verification/assembly-performance`.
The user document and running normal development executable are not modified by
the benchmark. `assembly_sketch_performance.inc` drives the actual actions,
dialog buttons and two rectangle mouse clicks, and waits for a presented frame.
The pending definition remains private until the final feature OK. Independent
rectangle equations and the material-calculation counter are checked.

## Confirmed baseline

Candidate executable SHA-256:
`708418769E39180CF771697C70CE909300B6040F0CD5F3EA6D4909D298562484`.
Results are one Windows Release run, not cross-machine thresholds. The log is
`build/sketch-lifecycle-current-sketch-lifecycle.out.log`.

| Complete interaction | Time, ms | Scene publications | Reference packet builds | Source refresh calls |
| --- | ---: | ---: | ---: | ---: |
| Open new Sketch Properties | 21042.5 | 2 | 2 | 2 |
| Enter the empty editor | 7478.77 | 1 | 1 | 1 |
| Start Rectangle | 119.641 | 0 | 0 | 0 |
| First rectangle click | 194.24 | 0 | 0 | 0 |
| Second rectangle click | 7537.42 | 1 | 1 | 1 |
| Return to Properties | 16804 | 2 | 2 | 2 |
| Confirm the feature | 13656.5 | 1 | 1 | 1 |

All six measured editing transitions and the Rectangle action performed zero
OCCT material calculations and zero GPU mesh uploads. The excessive work was
scene/reference preparation, including rebuilding unchanged Assembly context.
This evidence does not establish that analytic surface evaluation itself is the
bottleneck. Cylinder, fillet and chamfer reference support remains required.

An earlier log named `sketch-lifecycle-baseline-sketch-lifecycle` accidentally
ran the older normal executable, which did not recognize the new verification
switch. It is not a Sketch lifecycle result. The runner now requires the
specific Sketch completion marker as well as a successful exit code.

## Implementation under verification

- Borrow the command-owned exact reference packet inside Sketch Properties,
  avoiding a duplicate deep copy with the same lifetime.
- Reuse a qualifying current Assembly reference publication. Exact surface
  supports use the established conversion to the Assembly coordinate frame,
  matching native Assembly construction resolution.
- Keep the unchanged full-history base while displaying a new Sketch placement
  preview. Source generation, runtime identity, active document/occurrence and
  publication identity guard reuse. Existing history edits keep their normal
  rollback boundary.
- Introduce a private editable Sketch wire suffix. Its points, edges, axes,
  dimensions, constraints and images remain in the ordinary displayed packet
  and participate in actual picking. Solid/reference packets and GPU buffers
  are retained. General reference entry rebuilds its display picking index on
  demand; ordinary Sketch picking uses its small interaction packet.
- Reject unsupported suffix packets without changing the scene. Real source
  publication invalidates the suffix. External face projection/intersection
  currently takes the complete established scene path.
- The return callback already updates the preview and scene; remove its second
  redundant publication.

## Measured candidate progress

`build/sketch-layer-native-pick-sketch-lifecycle.out.log` completed with actual
corner picking, two successive point drags, Undo/Redo, independent rectangle
equations, private-draft checks and actual completed-Sketch View selection.
Candidate SHA-256: `A7A848969459E37CED28C5B488C3F897E34C15E45420C4DCAC833E111FB57D8A`.
Return to Properties took 568.582 ms; final OK took 7709.9 ms. Compared with
the measured baseline, these are approximately 29.6 and 1.77 times faster.
These are individual Windows runs, not a universal performance guarantee.
Final OK remains too slow and still publishes one full scene/reference packet.

The subsequent inspection candidate also passed two actual inline driving
dimension changes, Undo/Redo, native length equations and actual double-click
inspection. Its log is `build/sketch-layer-inspection-sketch-lifecycle.out.log`.
Dimension edits took approximately 0.3 s, return 0.58 s, selection 0.53 s.
Inspection correctly exposes native Sketch dimensions and preserves the document
and Tree owner, but still takes 6.97 s because it rebuilds the scene. The new
Assembly inspection path now preserves dimensions from the authored Sketch;
ordinary single-click selection still hides them.

The initial drag probe failed because it reused the original input pixel during
a still-running camera animation. The corrected probe waits for that animation,
projects the persisted native point and checks actual movement and identity.
The failure is retained in `sketch-layer-drag-origin-sketch-lifecycle.err.log`;
it is not a successful drag verification.

Origin-only native Assembly construction resolution now avoids building component
geometry. `build/assembly-origin-layout-regression.log` records 54 exact
comparisons against the previous full-source resolution path, covering reference
counts, Sketch planes, flips and successive placement changes. Existing occurrence
reference, native ownership, deletion and subtract-only conversion checks pass.

`build/sketch-layer-comparison.log` records 72 incremental-versus-full publication
comparisons with equal framebuffers and actual candidate identities/order. A
further small-packet picking optimization including native annotation candidates
also passed these 72 image/candidate comparisons and direct comparison with the
general scene picker. In `sketch-layer-local-picker-sketch-lifecycle.out.log`,
the second rectangle click took 254.958 ms, two actual drags took 877.826 and
890.418 ms, and inline dimension editor opening took 792.432 and 757.595 ms.
Passive annotation/source-invalidation additions expand the comparison matrix
to 144 cases. All pass in `build/sketch-layer-144-comparison.log`, including
exact images and candidate order for both fast and general picking and full
source publication while an editing layer is present.

## Read-only Sketch inspection layer

Candidate `1EAA1D71A870C46A1DC44552A76793F2C8A6F71CF36E40326B4590AD5AF30126`
passed `build/sketch-inspection-lifecycle-sketch-lifecycle.out.log`:

| Complete interaction | Time, ms | Full publications | Reference builds |
| --- | ---: | ---: | ---: |
| Inspect completed Sketch dimensions | 220.902 | 0 | 0 |
| Finish inspection with actual middle click | 146.457 | 0 | 0 |
| Inspect again before another command | 200.893 | 0 | 0 |
| Open another Sketch after inspection | 4946.1 | 0 | 0 |
| Cancel that new Sketch | 486.872 | 0 | 0 |
| Return from another Part tab | 644.568 | 1 retained restore | 0 |

Inspection replaces only transient authored dimensions. Its source-generation,
runtime and publication guards retain the actual base scene. A real publication
retires the overlay; leaving the document retires it before retaining the tab.
The test verifies ordinary single click, double click, middle-click retirement,
another command's Cancel, another Part tab, return, Tree owner and unchanged
Assembly revision. No OCCT calculation or GPU mesh upload occurs.

Opening another Sketch still rebuilt its reference source despite unchanged
geometry. An extension permitting current native reference reuse with existing
standalone Sketches now passes the exact native-versus-View comparison in
`build/sketch-reference-normalized-assembly_command_scene.out.log`. The initial
comparison omitted the View's existing exact segment-midpoint augmentation:
28 derived points accounted for the difference. The oracle now applies that
same augmentation before comparing the complete serialized packets, including
all identities and coordinates. It does not discard unmatched geometry.
The test covers successive XY/XZ/YZ layouts and opening/cancelling another
Sketch without changing the document, publication or exact packet. The earlier
reference-entry, replacement, inspection, source-invalidation and Pattern
rollback/Undo/reopen checks also pass. Large-Assembly timing of this extension
is recorded below. Final feature OK remains unfinished.

## Existing-layout reference reuse measurement

Candidate `89BB90283B108B1DB67A3C1C687F318A8240A5A30FA05CC96E4F46E87BFD5B9D`
passes `build/sketch-existing-layout-reference-sketch-lifecycle.out.log` on the
private ZE0064 Assembly (1,228,282 triangles). No build or other test ran during
this measurement. The first complete load/frame still takes 60.25 s; this work
does not establish an initial-loading speedup.

| Complete interaction | Time, ms |
| --- | ---: |
| Open first Sketch Properties | 1308.36 |
| Enter empty Sketcher | 322.783 |
| Return to Properties | 633.753 |
| Open driving dimension editor, twice | 769.811 / 763.547 |
| Change driving dimension, twice | 242.310 / 261.147 |
| Return from dimensioned Sketch | 587.525 |
| Final feature OK | 7635.32 |
| Select completed Sketch | 525.012 |
| Inspect completed Sketch dimensions | 214.400 |
| Open another Sketch after inspection | 1307.55 |
| Cancel that new Sketch | 463.758 |
| Return from another Part tab | 550.002 |

The additional Sketch opening is approximately 3.78 times faster than the
preceding 4946.1 ms sample. Every listed operation makes zero OCCT calls and GPU
geometry uploads. Only final OK builds a full new reference packet; tab return
restores its prepared scene. Repeated actual drags, dimension edits, native
equations, private-draft isolation, Undo/Redo, selection and inspection/command/tab
lifecycle checks pass. These are local individual measurements, not universal
speedup promises. Final OK and the first load remain substantial open work.

## Retiring replaced CPU scene data

Large replaced CPU packets now use the existing asynchronous retirement path
even when the displayed GPU buffers are identical. Equal buffers do not make
destruction of the previous native reference vectors and indices inexpensive.
Retirement owns only detached CPU data; it does not defer a required geometry
calculation, change reference identity, or access UI objects from the worker.

Serial interleaved large-fixture runs B0/A0/B1/A1 all pass the complete native
rectangle, dragging, dimension, Undo/Redo, selection, inspection and tab checks.
Logs are `build/sketch-retirement-{a0,a1,b0,b1}-sketch-lifecycle.*.log`.
The original executable SHA-256 is
`91943C8DEBF2CE066E39420E8734FD50D58B4E7A3EBC84C344C8AE287B963D1E`;
the retirement candidate is
`E0FD4CF39343A5753AA428DDD05C043051DB7D01F0E3F22DE6E519414A36EA97`.

| Complete final OK | Run 1 | Run 2 | Mean |
| --- | ---: | ---: | ---: |
| Previous synchronous retirement | 7868.20 ms | 7858.91 ms | 7863.56 ms |
| Detached CPU retirement | 7388.36 ms | 7417.40 ms | 7402.88 ms |

The local reduction is 460.68 ms (5.9%). The presentation phase falls from
1087/1027 ms to 614/641 ms; the initial first-frame phase stays around 0.5 s
in both versions. Sampled peak working sets are 15.43--15.46 GiB across all
four runs, and sampled private-memory peaks overlap. Every final OK still
publishes one scene and one reference packet, with zero OCCT calls and GPU
uploads. This is a useful but partial reduction; final OK remains too slow.

## Spatial picking tree reuse investigation

The next candidate rebuilds current picking metadata and conservative bounding
boxes, then reuses an immutable spatial tree only when every indexed box and
packet index matches exactly. Box comparisons preserve floating-point bits,
including signed zero. Sparse prefixes conservatively rebuild. Uncullable
dynamic helper tails are always current and do not belong to the shared tree.
Exact triangle/edge tests still read the new mesh, including when a changed
shape fits the same box. New point and axis geometry is not stored in these
trees. No cached hit result or old face identity is reused.

The final native test passes 3648 complete candidate comparisons across 19
source/identity/order/tail mutations, with fresh-index and unindexed oracles,
including signed zero. The 144 full/incremental Sketch framebuffer and candidate
comparisons and the complete appearance suite also pass with this candidate.
Logs: `build/picking-reuse-final-native-results.log`,
`build/picking-reuse-144-results.log` and
`build/picking-reuse-final-appearance-results.log`. The complete application
SHA-256 is `5F89B89E8944ED488CF49B79D8CA24B4939D31CD06AC2BC4140526222D7DCE2B`.
Six serial interleaved full lifecycle runs (B0/A0/B1/A1/B2/A2) pass on the same
large fixture. Baseline SHA-256 is the detached-retirement candidate above;
logs are `build/sketch-spatial-{a0,a1,a2,b0,b1,b2}-sketch-lifecycle.*.log`.

| Complete final OK | Run 1 | Run 2 | Run 3 | Mean |
| --- | ---: | ---: | ---: | ---: |
| Rebuild every spatial tree | 7448.34 ms | 7570.03 ms | 7574.14 ms | 7530.84 ms |
| Reuse identical spatial trees | 7603.13 ms | 7093.73 ms | 7003.76 ms | 7233.54 ms |

The mean complete-operation reduction is 297.30 ms (3.9%); the first candidate
sample is slower and is included. Scene assembly varied independently (candidate
B0 3814 ms versus baseline A0 3482 ms), so the isolated index savings must not be
reported as a guaranteed complete-operation speedup. At final OK the candidate
builds one display edge tree and reuses the display triangle tree and both
reference trees, rather than building all four. New current metadata, helper
tails, points and axes are still published. All runs retain one scene/reference
publication, zero OCCT calls and zero GPU uploads. Initial opening remains about
59--61 seconds. This is another partial optimization, not completion of the
one-second interaction goal.

## Component scene allocation investigation

Candidate `289EE4B9A54A9355D410CF8D0965E5AE6FAA06C1843E8D8293103C91BAEA0F60`
reserves component scene vectors from the exact sizes of visible, unsuppressed
source packets plus the Part-Origin packets that the existing builder appends.
It does not cache source data or alter transforms, filtering, append order,
validation, reference identities or the owning Assembly's separate datum packet.
This targets repeated vector relocation both in ordinary scene assembly and in
nested source hydration. Its baseline is the spatial-index candidate above.

Three rebuilt native suites pass in `build/scene-reservation-native-results.log`
(Assembly contract, native documents, Assembly Sketch properties; 13.34 s).
The actual Assembly command-scene GUI contract passes on `tab-ff70a546`, including
full native/reference packet equality, source invalidation, rollback, persistence
and Undo/Redo. All 37 generated external-constraint GUI scenarios also pass on
`tab-5c1e3a21`, including exact support equations, contact dragging, unchanged
external source Sketches, native persistence and Undo/Redo. Optional supplied-FORM
scenarios 23/24 remain outside this generated run.

Four serial interleaved full large-fixture lifecycle runs B0/A0/B1/A1 pass with
native-I/O profiling enabled equally in both executables. Baseline SHA-256 is
`5F89B89E8944ED488CF49B79D8CA24B4939D31CD06AC2BC4140526222D7DCE2B`;
logs are `build/scene-reservation-{a0,a1,b0,b1}-sketch-lifecycle.*.log`.

| Complete operation | Baseline 1 | Baseline 2 | Candidate 1 | Candidate 2 |
| --- | ---: | ---: | ---: | ---: |
| Initial open and first complete frame | 58401.2 ms | 58524.1 ms | 54769.0 ms | 56913.8 ms |
| Final Sketch OK | 6879.23 ms | 6988.91 ms | 5937.74 ms | 5823.08 ms |

Mean final OK decreases from 6934.07 to 5880.41 ms (15.2%); mean complete opening
decreases from 58462.65 to 55841.40 ms (4.5%). Nested source-scene construction
decreases from 8862/9059 to 5839/6131 ms, while native Part reading varies
independently (31472/31628 versus 32193/32820 ms). Final-OK appearance preparation,
including scene assembly, is 2298/2314 ms in the candidate. All source/scene
counts and lifecycle assertions remain equal, with zero OCCT calls and GPU
uploads during final OK. These are warm OS-cache, fresh-process measurements;
they do not establish cold-disk loading performance or meet the one-second goal.

## Native packet allocation

Candidate `D36A3652FFB71B9E87753D66504037772438ADF30D0D808391EB82390CA34329`
adds six reservations for decoded native reference/display triangle tags, edges
and points, using their validated persisted array sizes. It changes no document
format, decoding equations, validation, reference identity or user-visible text.
Its baseline is the component-reservation candidate `289EE4B9...` above.

Six serial, interleaved loading runs B0/A0/B1/A1/B2/A2 completed successfully.
Both executables used native-I/O profiling, the same private fixture and a
completed first-frame barrier. No build or second runtime test ran concurrently.
All six published identical geometry counts. Logs and sampled memory are under
`build/packet-reservation-{a0,a1,a2,b0,b1,b2}-loading`; extracted measurements
are in `build/packet-reservation-comparison.json`.

| Complete opening / first frame | Baseline | Candidate |
| --- | ---: | ---: |
| Pair 1 | 77048.8 ms | 54744.8 ms |
| Pair 2 | 56892.6 ms | 55608.7 ms |
| Pair 3 | 56142.1 ms | 54886.5 ms |
| Median | 56892.6 ms | 54886.5 ms |

Median complete opening improves by 2006.1 ms (3.5%). The first baseline also
has a substantial unrelated reconstruction delay; it remains in the raw table
and median calculation, rather than being silently discarded. Each later pair
improves by approximately 1.3 seconds. The directly affected sum of final Body
packet loading falls from median 10056.958 to 8618.684 ms (14.3%). These are
warm OS-cache, fresh-process results, not cold-disk or cross-machine promises.

The rebuilt cache-storage, Assembly and native-document suites all pass
(`build/packet-reservation-native-results.log`, 11.71 s), including malformed
data rejection, exact geometry/reference restoration and native round trips.
The preceding component-reservation GUI results do not independently test this
new loader change; its six full Assembly first-frame runs and native contracts
provide the current verification. Linux execution remains unverified.

## Verification matrix and remaining work

The rebuilt Windows native regression run passes all seven selected suites in
`build/sketch-native-regression-results.log`; detailed output is retained in
`build/sketch-native-regression-detail.log`. It includes the general Sketcher
contract, contour dragging, mechanisms, dimension commands, relation commands,
Assembly Sketch properties and Part/Assembly Sketch property commands. Specific
results include 862 contour cases (2562 gestures, 2016 point drags, 1512 dimension
edits), 324 mechanism cases with 4176 angle edits and native reopen/Undo/Redo,
432 tangent-slider cases, 384 external point/line dimension cases and 240
projected cylinder/cone boundary cases. These exercise actual equations and
successive native edits; they are separate from the presentation-only flag matrix.
The complete appearance suite and five-language catalog contract also pass in
`build/sketch-presentation-localization-results.log`.

Actual GUI mechanism manipulation and all Sketch/Holes/Flat/Bend creation/edit
return-frame scenarios pass in `build/sketch-layer-gui-regression-run.log`.
The external-constraint GUI suite now passes all 37 generated scenarios in
`build/external-constraints-verified-fixture-run.log` (`tab-c480f911`). Its first failure
also reproduces on the unchanged development executable. That fixture built
references from display strokes rather than `placement_reference_geometry()`;
normal source refresh added the exact linear splines and resampled the same arc
from 25 to 97 points. The corrected fixture uses native supports and checks that
preceding source Sketches remain byte-for-byte unchanged.
Scenario 6 then exposed a fixture setting: automatic Parallel took precedence
over its expected Horizontal. The H/V-specific scenario now disables both P and
parallel inference; separate direction scenarios retain their own coverage.
The tangent-contact drag cases frame the requested contact so nearby native
points do not share its screen pick radius. Exact picked identity, actual
movement and independent tangent equations remain asserted. Final Properties
Undo restores the whole pre-edit Sketch, including the two-tangent case; Redo
restores the complete confirmed Sketch. The two optional supplied-FORM scenarios
(23/24) were not exercised in this generated-fixture run.

| Scenario | Status |
| --- | --- |
| Direct Assembly Sketch, no component references, rectangle, private draft, final OK | Baseline and optimized runs pass; final OK remains slow |
| Incremental versus complete publication: image and candidate identity/order, repeated radius values, saved Sketch round trip, three display modes, driving/reference and locked/unlocked presentation | 144 comparisons pass, including local and passive annotations |
| Native dimension solving, repeated point dragging, full constraints, Undo/Redo | Seven native suites pass, covering the applicable locked/reference/support/edit/drag matrices; actual Assembly rectangle drags and driving length editors also pass. Further GUI paths listed separately below |
| Source generation change, active document/occurrence change, replacement publication | Replacement publication and tab round trip pass; nested active occurrence coverage pending |
| Actual selection and double-click inspection of a completed Assembly Sketch | Actual clicks, Tree owner, unchanged document, middle-click retirement, next-command Cancel and tab round trip pass; inspection 0.22 s |
| Existing Assembly Sketch Properties and rollback | Full established path retained; performance review pending |
| Direct offset Sketch versus Sketch on offset datum Plane, exact imported supports | Requested equivalence check pending |
| Standalone Part, component Part in another tab, Part activated in Assembly | Earlier standalone timing evidence exists; changed-code regression pending |
| All other Assembly and Part commands: opening, references, preview, changed/unchanged OK, Cancel, reopen | Expanded review pending; earlier Point/Axis/Plane/empty Curve/placement-only Pattern evidence is scoped separately |

The presentation flag matrix is not a substitute for solving and manipulating
real driving/reference dimensions. New UI text and persisted document fields
are not introduced. Localization review: no catalog changes required. Linux
build and runtime verification remain outstanding.
