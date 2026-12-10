# ZE0064 interaction and reference audit

Status: investigation and implementation in progress. This is not a completed
performance acceptance record.

The requested limit is 1,000 ms from the user action to the ready View, Tree,
command state and reference feedback. Loading may take longer. Geometry,
occurrence identity, ownership, persistence and Undo/Redo must remain intact.

## Representative source

Use the private fixture at
`build/verification/assembly-performance/ZE-CAD-01/ZE0064-0000-0000.asmz`.
Its root native file matches the user's current root file byte for byte:
SHA-256 `EF07458EB329EEA5E6C4F9FCBB8507C409878B92643CD0BF115AB8C589F24D72`.
The complete dependency set has not yet been compared independently.
The displayed packet contains 1,228,282 triangles, 198,737 display edges and
207,094 original-reference edges. Experiments do not save the user's source.

## Confirmed causes and preliminary measurements

The first measurements include a concurrent compiler during some loading and
preparation phases. Repeat acceptance measurements without compilation.

| Operation | Baseline | Evidence |
| --- | ---: | --- |
| Root Sketch Properties | 1,180 ms | No base publication or GPU upload |
| Arm its first reference | 177 ms | No base publication |
| Offer a nested Part face from root Sketch | Failed | Raw picker found faces; placement candidate filter rejected nested paths |
| Activate a nested Part | 10,983 ms | Full Assembly replacement and publication |
| Open Sketch in the active Part | 12,145 ms | Two base publications and reference-index rebuilds |
| Confirm a Part face for that Sketch | 6,701 ms | One unnecessary base publication and reference rebuild |
| Cancel that draft | 6,282 ms | One base publication; camera restoration failed and was subsequently corrected |

Root construction/Feature/Pattern opening measured 1,028–1,340 ms. One Point
preparation spent 643 ms resolving/preparing reference data. The existing
placement index's first lookup measured approximately 216 ms over the complete
reference packet. These are separate costs from the actual spatial hit query.

## Design under verification

The View already has spatial picking indices. The architectural defect being
investigated is the coupling between command/context updates and complete scene
preparation/publication, plus repeated conversion of immutable analytic supports
from leaf-local frames into Assembly coordinates.

A stable hit must pass its occurrence path, owner and semantic key through the
command; tessellation must never replace the exact support. Prepare reusable
analytic references with the published scene. Validate reuse against source
runtime identity, generation and publication. Keep private draft feedback in
the existing transient presentation channel. Retain the full refresh path when
its real inputs change, or when rollback requires a different input boundary.

Implemented, with the partial verification below:

- A disposable per-View snapshot of exact root Assembly reference geometry,
  prepared during scene publication and shared by command preparation.
- Retention of an unchanged full-history scene during new Sketch Properties
  in an active Part or subassembly, with source/top-level generation guards.
- Reveal the active occurrence's Tree ancestors and editable child rows on
  an actual activation-context change.
- Extended actual-mouse reference and activation measurements.

## Measured progress (not full acceptance)

These runs use the Windows Release candidate in
`build/cpp-windows-release/command-audit-runtime/`, separately from the user's
running development executable. They run without a concurrent compiler.

| Scenario | Measured ready-frame time | Evidence and limits |
| --- | ---: | --- |
| Nested imported Part activation, twice | 353–412 ms | No base publication or OCCT; root remains displayed |
| Nested Assembly activation, twice | 286–343 ms | Same checks; plain imported component context |
| Deactivation | 275–337 ms | Same material triangle count, no publication/calculation |
| Tree context menu activation | Passed | Collapsed ancestors, active occurrence and editable Body/model group revealed; repeated occurrences included |
| Standalone Point/Axis/Plane opening | 148–187 ms | Two actual face picks and Cancels per command |
| Standalone 3D Curve opening | 277–305 ms | Same exact-plane/identity and Cancel checks |
| Standalone Pattern opening | 310–327 ms | Same checks; confirmation 370–380 ms |
| Standalone datum reference confirmation | 249–300 ms | Exact authored plane equation checked independently |
| Nested Assembly Point opening | 747–807 ms | Previously 5,154–5,235 ms even without publication |
| Nested Assembly Point face confirmation | 558–693 ms | No publication/upload, exact occurrence and plane equation retained |
| Nested Assembly Point Cancel | 360–421 ms | No publication; unchanged document and camera |

Logs are under `build/drawing-sheet-20261204/`. Completed runs:
`activation-root-1796408649050598200`,
`activation-menu-root-1796408709669063000`,
`reference-commands-standalone-1796408853107224200`.
The nested command run `reference-commands-assembly-1796410163678075700`
was deliberately stopped after initial Point/Axis/Plane/3D Curve observations
to add separate hover/cycling measurements. It is not a complete command pass.

The active-occurrence resolver previously accepted Parts only. An active
subassembly fell through to constructing a complete material scene, twice
while installing Point projection/wrapping controls (about 4.5 seconds).
The resolver now accepts the already known exact Assembly occurrence too.
Construction reference filtering is also being moved onto the existing exact
reference index, retaining the shared mathematical solver and row semantics.

Completed instrumented runs supersede those initial observations:

| Context and operation | Ready-frame time |
| --- | ---: |
| Active Part Point/Axis/Plane opening | 593–669 ms |
| Active Part 3D Curve / Pattern opening | 608–617 / 484–506 ms |
| Active Part reference confirmation, all five commands | 451–646 ms |
| Active Part reference hover / maximum individual cycle | 216–235 / 256 ms |
| Active Part Cancel | 393–480 ms |
| Active subassembly Point/Axis/Plane opening | 618–736 ms |
| Active subassembly 3D Curve / Pattern opening | 592–596 / 575–580 ms |
| Active subassembly reference confirmation, all five commands | 426–681 ms |
| Active subassembly reference hover / maximum individual cycle | 225–259 / 267 ms |
| Active subassembly Cancel | 314–342 ms |

Runs `reference-commands-part-1796411126510087500` and
`reference-commands-assembly-1796410622315394000` both passed. Each command
performed two real face-entry/Cancel sequences, including exact identity and
an independently evaluated plane equation. They published no replacement base
mesh, uploaded no material and invoked no OCCT calculation. The test deliberately
cycles through 154–165 candidates to reach the selected back-to-front offer;
its several-minute total runtime is not the latency of one user operation.
First/warm candidate queries were 23–299 ms in the Part and 107–374 ms in the
subassembly. Nonempty Curve/Pattern drafts and all edit paths remain unverified.

Root Sketch lifecycle run `sketch-lifecycle-root-1796409000061829400`
passed native point selection under all seven model filters, repeated dragging,
two driving-dimension edits, private Undo/Redo, ordinary View/Tree selection and
double-click inspection. It exposed a performance failure: toggling external
reference entry republished the whole Assembly and invalidated the retained
input, causing subsequent dimension edits and return to Properties to take
4–5 seconds. A separate transient analytical-reference layer is under test.
This rectangle case does not cover the full applicable Sketcher matrix or
native save/reopen.

The newer root run `sketch-lifecycle-root-1796412805135019000` passed the same
equations and interactions with the independent analytical-reference layer:
Properties opened in 892 ms; returning from Sketcher took 574–585 ms; two
drags took 883–906 ms including all mouse events and paints; dimension edits
took 249–267 ms; private Undo/Redo took 231–252 ms. Ordinary View selection
took 566 ms and double-click inspection 269 ms, with unchanged revision and
the owning Tree row selected. Opening another Sketch after inspection took
941 ms; returning to the retained Assembly tab took 555 ms. All these operations
performed zero OCCT calculations. **New Sketch OK still took 7,129 ms** because
it assembled and republished the complete scene; this fails the requested limit.
Nested private Sketch presentation now retains the base and transforms only its
small wire packet through exact occurrence frames. Run
`sketch-lifecycle-assembly-1796415415483891700` passed repeated private dragging,
driving-dimension edits, Undo/Redo, all seven global selection filters, explicit
reference entry, ordinary selection, inspection and tab retirement. Selecting
the Sketch took 468 ms, double-click inspection 354 ms, opening another Sketch
after inspection 746 ms and Cancel 503 ms. Tree synchronization now passes the
exact occurrence into confirmation for Sketch containers, child Sketches and
construction objects; the former root-only confirmation cleared nested selection.
The ordinary subassembly display reuses the already assembled root material and
adds only its authored Sketch annotations. The test compares every material
vertex, triangle and face identity before/after the new Sketch. New Sketch OK
improved from 16,123 ms (`sketch-lifecycle-assembly-1796414856078191300`) to
8,917 ms, still above the target. Returning from a nested context to the root
Assembly tab took 10,321 ms and remains a performance failure. The harness now
compares document content/revision independently of the active/displayed flags:
the existing tab contract activates the destination root.

Active Part run `sketch-lifecycle-part-1796415009153655300` passed selection
(452 ms), double-click inspection (464 ms), opening another Sketch (733 ms) and
Cancel (657 ms), without base publication, upload or OCCT. Its old final harness
assertion compared activation flags as document changes; the corrected complete
run remains required. New Sketch OK still took 18,038 ms. Root and nested private
Sketch cases remain a finite rectangle matrix, not exhaustive Sketcher coverage.

The Windows UI contract suite passed (39.85 seconds), including native
Sketch box selection under model filters, explicit reference filtering,
analytical auxiliary curve identity, switching face-selection mode while the
auxiliary layer exists, and removing that layer without stale picks. This is
not evidence of the full dimensions/dragging matrix for every curve type.

Private Sketch updates now restore the unchanged prefix's presentation metadata
and classify only the replaced wire/point/axis suffix. The small Sketch picker
also scans only that suffix, with passive annotation coverage retained for the
same immutable prefix. The extended rendering test compares full and incremental
publication, exact framebuffers and ordered picking identities through repeated
radius edits, native round trips, three display modes and dimension display
states. It includes a repeated source Sketch in another occurrence. That test
exposed an owner-only eligibility check in general and rectangle selection;
both now require the exact active occurrence as well. Changing the editing
occurrence refreshes the small picker. The final layer comparison passed in
16.99 s and the UI contract, including repeated-occurrence rectangle selection,
passed in 41.64 s. The state flags in this presentation matrix do not substitute
for native driving/reference and locked/unlocked editing regressions.

An opt-in scheduling experiment copied/transformed a large component's original
references on one worker while the caller processed its display packet. Complete
serialized-packet and exception comparisons passed. Serial/parallel lifecycle
measurements on the supplied Assembly gave 8,794/8,313 ms for nested Assembly
Sketch OK, but 18,450/18,486 ms for active Part Sketch OK. The Part lifecycle
totals were 95.99/96.03 s. The experiment was removed because it did not provide
a consistent improvement to the requested command path. No new native scene
scheduling policy remains in this change.

With the small private presentation update, the serial nested lifecycle passed
in 86.06 s (`sketch-lifecycle-assembly-1796417229911532300`): activation 282 ms,
Sketch open 645 ms, two corner drags 662/708 ms, selection 474 ms and inspection
353 ms. Sketch OK remained 8,794 ms and tab return 9,431 ms. The corrected Part
lifecycle passed in 95.99 s (`sketch-lifecycle-part-1796417419898481300`): open
547 ms, drags 646/696 ms and inspection 372 ms, while OK and tab return remained
18,450/12,919 ms. These timings include event processing and the rendered frame;
no concurrent compiler or regression suite was running.

Ordinary active imported-Part refresh now consumes the already current native
root material and replaces only that occurrence's idle Sketch presentation and
Body Origin context. The guarded path requires one visible, unsuppressed Body
at full history, Imported Step/Sketch history only and no construction,
rollback, Properties, inspection or alternate application preview. Other
contexts retain their existing override path. The extended Part lifecycle
passed in 85.16 s (`sketch-lifecycle-part-1796417767106499400`) and now compares
the complete displayed material vertices, triangle indices and face identities
before/after Sketch OK. OK fell from 18,450 to 9,275 ms with no GPU mesh upload;
tab return remained 9,883 ms. The <=1 s target is still unmet for these two
operations.

The first standalone Sketch lifecycle run reached Sketch OK in 334 ms, then
the selection harness incorrectly assumed that an overlapping Sketch must be
the first ordinary candidate. The actual picker offered the Sketch after its
Body/Origin. The harness now exercises the shared right-click candidate cycle
before left-click confirmation; this is a test correction, not a change to the
whole-before-details selection contract. The screen-space oracle now explicitly
checks this fixture's identity Body placement instead of silently assuming it.

The nonempty Curve lifecycle now opens actual nested Point dialogs, edits three
coordinates, confirms three private points, and changes the middle point twice.
Baseline `curve-draft-assembly-1796418346339265000` measured 12.38–14.88 s for
individual Point open/edit/return actions, each publishing the complete material
scene again. Its final endpoint assertion incorrectly expected one edge for a
two-segment polyline; that assertion has been replaced with both exact segment
identities, their joined endpoint, individual lengths and overall endpoint
distance. The baseline process was stopped after its final measured point return
while unwinding the failed draft; it is not a passed acceptance run.

New Curve previews retain the unchanged material across their nested Point
editors and consume the current native Assembly reference packet. Nonempty
Curves still run the complete ordinary child/reference resolver. A verification
oracle compares resolved construction objects with the previous complete
Assembly-input path; ordinary timings and oracle timings are separate. These
changes are under verification and have no native-format or localization change.

The first retained nonempty Curve run passed in 100.77 s
(`curve-draft-assembly-1796418715106658500`): nested Point interactions were
approximately 1.35–1.51 s and Cancel 326 ms, with no material publication,
GPU upload or reference-index rebuild. Selecting all actual parent/child
supports through the existing exact reference index then reduced new Point
open/edit/return to 727–958 ms. Later repeated edits were 1,005–1,181 ms;
the complete run passed in 107.99 s
(`curve-draft-assembly-1796418926949230800`). This is still not universal
<=1 s acceptance. The complete-native-resolver comparison passed separately
in 143.41 s (`curve-draft-oracle-assembly-1796419058943831200`); its deliberate
duplicate resolution is excluded from reported ordinary interaction timings.

Active-Part nonempty Curve editing passed in 87.00 s
(`curve-draft-part-1796419226324380100`): open 566 ms, reference confirmation
536 ms, nested Point open/edit/return 503–639 ms and Cancel 413 ms. Every
interaction retained material, reference indexes and GPU geometry and performed
zero body calculations. The same numeric/endpoint/identity/Cancel lifecycle
passed in the standalone source in 57.82 s
(`curve-draft-standalone-1796419313402694900`), retaining its established full
small-Part publication path. No document was saved by these large-fixture tests.

Activation retention currently covers unchanged plain imported contexts only.
Authored Sketch/construction context, multiple Bodies, hidden/suppressed Bodies,
rollback and Assembly result overrides still require explicit verification and
may take the existing full publication path. No universal <=1 second claim is
made for those cases.

## Other requested changes

File Manager already had an Up action, but used a nested-box selection icon.
It now uses a vertical arrow beside the matching Back/Forward arrows and can
ascend when the parent belongs to another enabled source. Source boundaries
remain enforced. The existing tooltip is translated in all five catalogs;
the File Manager controls suite passed (0.73 seconds), including actual Up,
Back and Forward button clicks and a disabled Up at the source boundary. The
captured control shows the Up arrow alongside Back/Forward. The isolated
offscreen test's fonts render as boxes, so that image is not evidence of full
localized text rendering. The complete translation contract passed (23.81 s).

## Sheet Drawing attachments and Show/Erase bend axes

The reproduced box intentionally contains five independent native solids.
The fix does not fuse branches. It describes coplanar parent/child attachment
intervals in the Drawing display packet, using exact straight curves, matching
thickness, opposite inward directions and identical occurrence paths. Unbend's
straight cubic splines are recognized by bounded monotone collinear poles and
positive weights. Partial free rims remain visible. Exact original references
are unchanged. Both display edges and coincident cap silhouettes consume this
Drawing-only classification; the serialized metadata already exists.

`zima_cpp_drawing_view_command_tests` passed (2.05 seconds), including a newly
authored four-wall box, partial intervals, unrelated occurrences, unequal
thickness and curved contacts, open/closed source identity, interactive and
precise projections, native Drawing reopen and zero material calculations.
PNG and DXF before/after-reopen pairs in
`sheet-display-1796411864237189600` were byte-identical; visual inspection
confirmed that the original inner Flat rectangle was gone. The extended Drawing
contract passed (2.53 s), including two translated/rotated repeated occurrences
inside an Assembly, open/closed native sources, exact original reference packets
and absence of projected attachment rims. Attachment pairs include the exact
occurrence path; repeated sources reuse their native definitions during one
Drawing preparation. The complete mandatory branch-label suite passed: 17/17
tests in 1,513.98 s, including the six-box boundary/source-edit matrix, all
contact arrangements, shared-parent branches, Line Bend, transformations and
the actual branch GUI contract (54.95 s).

Show/Erase previously reintroduced the original folded Bend rotation axes from
the immutable reference packet. It now takes Bend/Line Bend display axes from
the current calculated material packet, as already done for sheet Revolution.
The central development line remains offered and dimensionable; historical
rotation axes remain exact model references. `zima_cpp_sheet_state_command_tests`
passed (3.28 seconds), covering the single-axis development offer, box axis
identity against current geometry, Undo/Redo, Bend Back, cone state changes and
persistence. `sheet-axes-1796413320921062900` exercised the shared Show/Erase
command, selected all four current Bend centerlines, saved/reopened the Drawing
and compared their identities. Its inspected PNG shows only the four central
axes, without historical rotation/boundary axes. The actual Windows dialog also
passed (`sheet-axes-ui.log`): mouse selection of its four rows, Show, Erase,
Cancel, Undo/Redo, native persistence and zero material calculations. The GUI
capture `sheet-middle-axes-ui.png` was inspected and shows the clean outer
development profile with four middle axes. The first test failure on Erase was
a harness omission: Undo/Redo refreshes the selected View, so the test now
explicitly selects the intended View before opening each dialog. Nine branch gates, including their GUI test,
passed in 84.02 seconds before the complete label run.

Cross-Part references, including Sketcher, are authorized. Existing contextual
Sketch reference/dependency transactions and cycle rejection will be verified
before extending their scope. Ordinary active-Part selection remains restricted
to its exact occurrence; external geometry requires explicit reference entry.
The existing context transaction, refresh and exact geometry contracts passed
(three tests, 1.05 s). They cover one-way dependency transactions, repeated
occurrence rejection, native source changes/loss/repair, trim and offset
propagation, Undo/Redo and native persistence. General construction references
and the complete contextual Sketch GUI matrix remain separate work.

Commit, push and a Windows GitHub release are authorized only after all requested
work is complete and verified. Necessary format changes and removal of verified
obsolete ZC artifacts are also authorized. No native format change has been made.

The user explicitly approved changing the common placement candidate filter to
accept descendant reference paths on 2026-12-04. View, Tree and whole-Origin
construction entry now use the same path predicate. Part-local entry, the
placement solver, native format and component mate ownership are unchanged.

## Required remaining verification

The standalone Sketch lifecycle now passes through actual whole-to-detail
selection, repeated dragging and dimension edits, Undo/Redo, inspection,
opening/cancelling another Sketch, and switching away/back from the inspected
Part (`sketch-lifecycle-standalone-1796420555352954400`, 53.62 s total).
Returning to that tab measured 250.81 ms. Two inspector lifetime defects were
fixed: starting a new Sketch and leaving a standalone Part now retire the
previous read-only inspector. The command owns its next scene publication;
opening it does not first publish an unused intermediate scene. This finite
rectangle scenario is not the complete required Sketch dimension matrix.

A stricter private Curve Point test exposed a functional gap in the new retained
Assembly draft: visual-only context was not selectable. The first test assertion
also used the Point entity ID instead of its actual Origin owner ID; correcting
that harness identity confirmed that standalone Part picking works and the
retained Assembly path fails. Earlier Curve timings therefore remain preliminary,
not evidence of preserved reference functionality. A small command reference
layer is being verified against native full publication, with the exact native
Point/axis/plane/route data, occurrence paths and analytic spline poles. It must
pass actual mouse confirmation, source invalidation, camera scaling and draft
retirement before those speed measurements can be accepted.

That layer now passes the actual private Point hover/RMB/LMB confirmation,
child Cancel, reference clearing and parent Cancel in Part and Assembly, with
and without an existing upstream Point (5.19 s). The native full resolver oracle
remains enabled for that contract. `command-layer-curves.log` passes 36 native
full-publication comparisons: polyline, interpolating spline and arc, identity
and rotated/translated frames, local and nested occurrence paths, three camera
scales, exact spline definitions/poles, all four reference kinds and retirement
after a changed source publication. The comparison normalizes duplicate
Display/OriginalReference copies of the same identity; the small command layer
offers that support once. No material index rebuild occurs during its queries.

The subsequent large-fixture run
`curve-draft-assembly-1796421339869008700` passed in 88.49 s: nested Assembly
activation 281.74 ms, Curve opening 813.88 ms, face confirmation 948.76 ms,
private Point opening/edit/confirmation 680.16–780.26 ms, Cancel 324.50 ms.
First reference query was 213.89 ms, hover 247.89 ms, and the maximum of 154
actual RMB cycle steps was 230.54 ms. These operations performed no base scene
publication, material GPU upload, reference-index rebuild or OCCT calculation.
The private definition, endpoint equations, unchanged Cancel and camera checks
passed. This is one completed representative scenario, not acceptance of every
Assembly command or the remaining multi-second Sketch confirmation.

Existing Properties completed in
`existing-properties-root-1796421504812183400` (134.05 s including loading and
unsaved fixture construction). Four Cancel/unchanged-OK cycles per object
preserved definitions, revisions, dependencies, camera and material counts,
with zero implicit Body calculations. Point opening was 626–653 ms; Component
opening 226–280 ms; their closes were 184–204 ms. First Point Feature opening
was still 7,720 ms and first Pattern opening 9,091 ms, each with a full scene
publication/upload. Subsequent prepared openings were 376–385 ms and 723–757 ms,
respectively, with closes of 191–205 ms. These cold failures remain acceptance
blockers. Creating the fixture's Point/Point Feature/Pattern also took 6.1/7.3/
10.7 s, showing that native definition changes still trigger excessive complete
scene publication even when material calculation count is zero.

## Root Sketch annotation publication

The ordinary full-history root Assembly now keeps its component material and
publishes its own standalone Sketch annotations separately. Eligibility is
currently restricted to standalone Sketch history, no root constructions/cuts/
symbols/derived copies or component placement-reference rows. Other scenes keep
their existing complete publication path. Source snapshot replacement, exact
occurrence/frame/visibility changes, changed runtime document identity and a
different View publication invalidate reuse. This does not change file formats,
the placement solver or component ownership.

`scene_annotation_layer_ui.inc` compares nine successive radius edits/display
mode combinations against complete native viewer publication: exact pixels,
distinct candidate order, an overlapping private Sketch editor, rejected
material input and layer retirement. The first image comparison exposed a test
camera animation; the test now uses an immediate fixed quaternion. Ordinary
datum references use their existing visible-border rule and have no implicit
display copy. The native Curve/Point reference layer retains its separate
command semantics. `annotation-reservation-gates.log` passed all three gates:
the scene annotation layer, 36 command reference cases and actual private Point
mouse confirmation (9.74 s total).

Initial root confirmation fell from 7,129 ms to 3,323 ms. Phase measurements then
isolated 2,141–2,351 ms of redundant exact-reference preparation. Component
supports and immutable nested reference packets now survive a local annotation
edit. The root reference packet is disconnected from publication and transferred
only after proving exclusive ownership of both its snapshot and prepared data;
a retained reader forces a copy. Only its local annotation suffix changes. A
bounded spare vector capacity, prepared with the loaded scene, avoids relocating
all component tags on the first Sketch insertion. It is not a geometry limit.
Appearance path enumeration reuses the same validated component packet; style
updates still consume current source appearances.

`sketch-lifecycle-oracle-root-1796424000836270900` passed in 69.57 s with
alternating exclusive ownership and a deliberately retained reader. Its complete
native reference oracle checks coordinates, indices, occurrence identities,
analytic/exact surface supports, spline definitions, adjacent-face supports,
points and axes. Those duplicate oracle calculations are excluded from normal
latency claims. Actual document Undo/Redo, in addition to private Sketch edits,
now checks removal/restoration of the committed wire and Origin references.

The subsequent serial normal run
`sketch-lifecycle-root-1796424105777561700` passed in 65.20 s: opening 778.35 ms,
rectangle drags 647.27–655.28 ms, first OK 698.23 ms, document Undo 511.66 ms,
Redo 614.03 ms, first completed-Sketch query 175.59 ms, actual selection
470.44 ms, inspection 194.84 ms, and returning to the inspected tab 530.97 ms.
OK/Undo/Redo made zero material publications/uploads, reference-index rebuilds
or OCCT calculations. Exact material vertices, triangle indices and face/
occurrence identities stayed unchanged. The tab restores one retained scene
without an upload or index rebuild. This result applies to this unreferenced
root Sketch lifecycle; active nested Assembly/Part commits, referenced Sketch
commits and first historical Properties remain separate acceptance work.

`annotation-cache-contract.log` subsequently passed the native annotation
cache invalidation/reader-isolation gate (0.12 s) and the general viewer UI
contract (41.06 s). `private-sketch-layer-after-scene.log` passed all 144
private Sketch layer comparisons against the latest scene-layer implementation.

## Referenced root Sketch confirmation

The actual face-pick lifecycle was extended to include OK and document
Undo/Redo, with exact component material/identity comparisons and persisted
Sketch metadata checks. The first run,
`sketch-reference-commit-root-1796424717159409000`, passed its functional
checks: reference confirmation took 866.06 ms, while OK still took 8,867.64 ms.
Undo took 584.65 ms. Redo's 4,188.13 ms included 3,622.35 ms in Tree preparation;
a subsequent compiler launch overlapped the end of this run, so that Redo
number is diagnostic only and is not an acceptance measurement.

Two distinct unnecessary full-scene preparations were identified. The native
standalone Sketch placement resolver prepared every component even when only
one support was requested. The Tree independently rebuilt the scene merely to
check whether the same reference identity existed. The resolver now selects
the required immutable component supports before using the existing native
occurrence and exact-surface transformation. This narrow path excludes
construction/cut history and external Sketch supports. It does not change the
placement equations or native format.

`assembly_sketch_input_tests.inc` compares 12 direct, nested and repeated
face/point/axis/edge placements with the previous complete native solve. It
includes repeated source placement edits, exact plane-offset/point equations,
missing supports with last valid frames, hidden/suppressed sources, native
save/reopen and document Undo/Redo. The complete Assembly contract passed in
1.26 s (`selected-sketch-input-contract.log`). Tree direct-identity queries
passed in 0.31 s (`tree-reference-identity-contract.log`). The full native
midpoint/malformed-path extension then passed in 1.66 s. Midpoints are derived
after the normal occurrence transform, preserving the original numerical
path and ambiguous-fragment rejection.

The serial GUI run `sketch-reference-commit-root-1796425252995753200`
passed in 87.71 s: referenced Sketch OK 822.49 ms, Undo 512.15 ms and
Redo 509.14 ms, with zero material publications/uploads, reference-index
rebuilds or OCCT calculations. This establishes the root planar-face scenario;
it does not establish active Part/subassembly commit performance.

## Root construction confirmation and private Point references

The same native selected-input preparation now includes standalone
constructions, recursively collecting Curve child references and Axis end
targets. External Sketch inputs and cut history retain the complete path.
Four additional Point/Axis/Plane/Curve native cases compare full resolution,
source replacement/loss, persistence and Undo/Redo. Root Point, Axis and Curve
annotations reuse the existing scene layer; root Plane display and material
feature containers remain outside that layer. The base publication removes
these local annotations before stamping the component prefix.

The combined native/cache/scene UI gates passed 3/3 in 3.69 s
(`native-construction-input-contract.log`). The scene UI now includes native
Point, Axis and three-point Curve geometry in every exact framebuffer and
candidate-order comparison. Root Plane addition still invalidates the cache.

`curve-draft-commit-root-1796425593222843300` functionally passed the original
full lifecycle in 134.12 s: OK 9,886.08 ms, Undo 9,117.26 ms, Redo 5,538.30 ms.
After native input selection and annotation reuse,
`curve-draft-commit-root-1796425878671624400` passed in 105.62 s: OK 637.48 ms,
Undo 520.49 ms and Redo 519.73 ms. All three used zero material publications,
uploads, reference-index rebuilds or OCCT calls. Native endpoint equations,
stored Curve data and exact component vertices/indices/face identities passed.
Private Point edits in this root context still took approximately 1.1–1.3 s.

The next change keeps the child's transformed upstream reference prefix while
replacing only the private Curve suffix. Its frame, source publication and
storage ownership must remain unchanged. The parent packet moves aside during
child editing and returns before parent preview. A separate exact full-frame
oracle checks this reuse. The large root run
`curve-draft-oracle-root-1796426097006075900` passed in 158.44 s, comparing
complete transformed reference coordinates, topology identities, analytic and
exact supports, spline poles and Point/Axis data during repeated edits. Its
extra full conversions are excluded from latency measurements. Parent packet
retention is restricted to new Assembly Curves; Part/Sweep/Surface editors keep
their existing input ownership.

The latest scene layer also covers Polyline, interpolating spline and arc-chain
Curves. It passed in 2.34 s; curve placement passed in 2.01 s and actual private
Point entry in 6.88 s (`reference-input-regressions.log`). The first Assembly
Curve GUI attempt lacked its fixture executable in the isolated runtime, so it
did not run. After building that target, fixture generation and the actual
Assembly Curve GUI both passed (0.66 s and 7.10 s respectively,
`assembly-curve-fixture-gates.log`). The serial run
`curve-draft-commit-root-1796426440075555200` passed in 97.89 s: coordinate
changes 380.45–436.91 ms, child OK 568.23–594.77 ms, Curve OK 642.19 ms,
Undo 539.01 ms and Redo 537.18 ms. First face confirmation remained 1,604.51 ms
and child opening 973.31–1,023.89 ms, so the complete path did not meet 1 s.

Selected native inputs are now also used for an empty Curve's first reference
and its constraint widgets. A parent-owned disposable child packet retains the
converted prefix between successive child dialogs. Reuse requires the exact
source/runtime generation, occurrence, base publication and parent frame; only
the private annotation suffix is replaced. Cancel returns the untouched parent
packet. The extended private Point UI gate exercises parent translation and
rotation, repeated reentry, Cancel and base-publication invalidation against
the complete native-frame oracle (7.94 s, `curve-child-reentry-gate.log`).

`curve-draft-commit-root-1796427048821176600` passed in 95.80 s. Subsequent child
opening was 400.98–463.25 ms; Curve OK 638.81 ms, Undo 535.13 ms and Redo
563.35 ms. First child opening (1,073.37 ms) and first face confirmation
(1,235.55 ms) still exceeded 1 s. The next measurement isolates reference-label
refresh and removes immediate full-vector relocation on the first child input.

The final scoped input adapter also supplies the existing placement widgets
with the exact selected supports during synchronous Curve confirmation and
preview. Picking and display numbering retain the complete packet. The shared
placement solver and widget implementation are unchanged. The first child
packet reserves its complete upstream-plus-private suffix before copying.
The private Point gate now records a sticky oracle failure, so an exception
caught and displayed by the ordinary preview UI cannot produce a false pass.

`curve-widget-input-gates.log` passed 4/4 in 17.80 s: native Curve placement,
Assembly Curve fixture, private Point UI (including frame/publication
invalidation), and Assembly Curve UI. The serial large-model run
`curve-draft-commit-root-1796427667563258000` passed in 93.90 s:

| Complete root Curve operation | Time |
| --- | ---: |
| Open Curve | 674.15 ms |
| First face query / hover | 299.61 / 231.77 ms |
| Worst of 162 actual candidate cycles | 265.95 ms |
| Confirm face | 787.11 ms |
| First child opening | 980.77 ms |
| Subsequent child openings | 412.95–436.06 ms |
| Repeated child coordinates | 385.30–431.82 ms |
| Child OK | 429.69–456.92 ms |
| Curve OK / Undo / Redo | 683.13 / 514.54 / 549.29 ms |

These operations used zero material publications/uploads, reference-index
rebuilds and OCCT calculations. Exact native endpoints, identity and unchanged
component material passed. The first child has little margin below 1 s; this
single run is not a worst-case latency guarantee. The independent large exact
reference/frame oracle then passed in 152.81 s
(`curve-draft-oracle-root-1796427768905176600`), including sticky-failure checks,
repeated edits, child reentry and unchanged Curve Cancel. Its intentionally
duplicated complete calculations are excluded from acceptance timings.

The active-Part Curve run after the selectable reference-layer fix,
`curve-draft-part-1796422429604266600`, also passed (86.42 s total): the final
private Point confirmation was 605.36 ms and Cancel 448.73 ms, with no material
publication, upload, reference rebuild or Body calculation.

## Active Part source propagation: current baseline and deferred-scene foundation

`sketch-lifecycle-part-1796428023785661400` passed functional checks in 92.74 s,
but Sketch OK still took 8,782.44 ms and tab return 10,932.60 ms. Source-refresh
instrumentation attributes 2,328.77 ms of OK to dependency publication:
59.00 ms for Part snapshots and 2,240.91 ms for two ancestor Assembly snapshots.
Appearance preparation then takes 2,086.00 ms; View publication 2,586.73 ms.
The final display-preparation phase includes additional work and totals
3,368.93 ms. These are nested phases, not additive independent timers.

A deferred immutable `BodySnapshot` scene foundation is under development.
Existing `get()`, pointer and conversion accessors must still return a complete
result. Only an explicit scene-independent accessor may read physical metadata
and immutable child snapshots without composing the flattened scene. A factory
captures already calculated immutable inputs and must not consult live state or
regenerate geometry. Concurrent readers prepare one result; a failed preparation
does not publish an incomplete result and may retry. The native container test
passed in 0.04 s (`deferred-snapshot-contract.log`), including retained readers,
replacement and nested sources.

Source refresh now opts into deferred native Assembly composition. Physical
metadata and immutable child traversal use the scene-independent accessor.
Native preflight retains occurrence, dependency, construction, target and
triangle validation. A deferred composition carries topology counts and index
validity derived from the exact immutable input packets; unproven packets still
read their complete geometry. This avoids flattening a child merely to validate
its already validated topology. Normal geometry access, native saving and
reopening retain the complete original representation.

`native-deferred-composition-gates.log` passed 6/6 in 3.06 s: immutable snapshot
concurrency/retry, native Assembly composition and persistence, component source
refresh, and all three context-reference contracts. The Assembly test compares
the complete serialized eager/deferred result, repeated rotated occurrences,
and immediate rejection of invalid display/reference indices. The component
source test additionally proves that creating a standalone Sketch and performing
Undo/Redo retains the identical immutable calculated Body outputs.

The next View integration is under verification. Its initial supported reuse
scope is an annotation-free published descendant baseline, ordinary reference
Assemblies and imported Parts with one complete visible Body. Changed source
identity, placement, suppression, Body scope, material fingerprint or immutable
Body output invalidates reuse. Native source composition and small annotation
updates share the extracted `append_occurrence_mesh` implementation, preserving
per-level transformation order. Root and nested exact-reference caches update
their annotation suffixes with reader isolation. Unsupported source definitions
retain the ordinary complete publication. No native format changed.

The serial large-model run `sketch-lifecycle-part-1796430568750580200`
passed the native rectangle equations, repeated dimension edits and dragging,
private Undo/Redo, actual View selection and Tree synchronization, double-click
inspection, Cancel and retained-tab checks in 68.26 s. Sketch OK decreased from
8,782.44 to 1,331.96 ms: source refresh took 88.52 ms, including 9.77 ms for the
two ancestor Assembly snapshots. No material publication/upload, reference-index
rebuild or OCCT calculation occurred. Exact-reference suffix maintenance still
took 316.58 ms and View update 198.71 ms. The 1 s requirement is therefore not
yet met for this operation. Tab return decreased from 10,932.60 to 856.23 ms,
with no material upload or reference-index rebuild. These are individual
observations, not worst-case guarantees or coverage of all source definitions.

Native selected-reference traversal exposed an important counterexample during
regression testing: an eager Assembly result can replace its complete geometry
while retaining old child metadata. Such metadata alone cannot authorize
recursive lookup. The fix adds an explicit, transient composition proof
owned by the immutable snapshot. Only native composition with captured child
inputs and local references qualifies; ordinary/replaced results resolve against
their authoritative complete packet. Copying a complete result into a new
snapshot drops that proof. Tests include source-geometry replacement and first
reference access without flattening unrelated component material.
`composition-reference-proof-gates.log` passed all three native snapshot,
Assembly and annotation-cache suites. `composition-dependent-gates.log` then
passed 11/11: Appearance commands/rendering, command and scene reference-layer
GUI checks, Drawing views, Sheet State, all three external-reference contracts,
component sources and Tree references. A separate serial large-model measurement
is pending. The GUI lifecycle runner can now immediately continue into actual
Sketch face entry in the same process, detecting work deferred until the next
reference command rather than hidden by reopening the source.

`sketch-lifecycle-reference-part-1796431809084307900` passed in 160.42 s,
including two actual face-entry cycles after the committed Part Sketch and a
retained-tab round trip in the same process. Reserving the small nested reference
tail during loading reduced exact-reference maintenance from 316.58 to 4.51 ms.

| Complete active-Part operation | Time |
| --- | ---: |
| Initial activation | 368.84 ms |
| Open Sketch / enter Sketcher | 410.42 / 197.89 ms |
| Repeated rectangle dragging | 531.24 / 571.90 ms |
| Sketch OK | 985.55 ms |
| Return to Assembly tab | 862.71 ms |
| Reactivate edited Part | 649.14 ms |
| Subsequent Sketch opening | 458.10 / 453.38 ms |
| Face query | 264.05 / 150.73 ms |
| Face hover | 296.37 / 277.80 ms |
| Worst actual candidate cycle (328 cycles) | 331.12 ms |
| Face confirmation | 474.82 / 468.54 ms |
| Cancel with entered face | 414.52 / 391.75 ms |

No material upload, reference-index rebuild or OCCT calculation occurred during
these measured operations. The tab round trip restored its retained publication;
Sketch OK and reference operations made no material publication. Native equations,
identity, dimensions, dragging, selection/inspection and unchanged Cancels passed.
The 14.45 ms margin for Sketch OK is too small to treat as a robust latency bound.
The remaining approximately 195 ms View annotation update is being profiled.

`sketch-lifecycle-assembly-1796432041501372100` passed in 72.20 s: nested
Assembly activation 350.22 ms, Sketch opening 629.42 ms, Sketch OK 821.59 ms,
and tab return 718.41 ms. Native equations, repeated dimension edits/dragging,
private Undo/Redo, actual View/Tree selection and inspection passed. Material
uploads, reference-index rebuilds and OCCT calculations remained zero.
Profiling isolates 244.47 ms in annotation index preparation/presentation restore
on OK. The generic index constructor still computes and compares every unchanged
triangle/edge box before reusing its trees.

The View now uses an explicit append-only index operation when its scene layer
has already proved unchanged triangles, face identities and prefix edges. It
shares the immutable spatial trees and adds only uncullable annotation edge
indices. Exact hit tests still read current geometry, and any material publication
uses the ordinary constructor. `annotation-index-gates.log` passed all three
Viewer, command-reference-layer GUI and scene-annotation-layer GUI suites.
The Viewer test includes 2,880 complete candidate comparisons for repeated wire
replacement, changed coordinates/identities, sparse/infinite inputs, dynamic
baseline tails, nonfinite rays and retained readers.

After the index change, `sketch-lifecycle-part-1796432627557070200` passed in
68.34 s. Initial Part activation was 358.60 ms, Sketch opening 391.97 ms,
repeated rectangle dragging 540.19/548.45 ms, Sketch OK 842.90 ms, actual View
selection 447.14 ms, dimension inspection 229.77 ms and tab return 666.88 ms.
The View update decreased to 28.06 ms (index/presentation restoration 24.02 ms).
Material publications/uploads, reference-index rebuilds and OCCT calculations
on Sketch OK remained zero. The isolated large-model exact-reference oracle
`sketch-lifecycle-oracle-part-1796432712272212800` then passed in 75.94 s,
including an intentionally retained reader and copied packet on OK. Its complete
oracle calculations and forced-copy timings are excluded from normal latency
observations; reader isolation remains a correctness requirement.

`sketch-lifecycle-reference-assembly-1796432805809359700` passed in 158.97 s
after the index change. Nested Sketch OK was 489.70 ms and tab return 508.34 ms.
Reactivation took 422.02 ms; subsequent Sketch opening 589.02/592.02 ms, first
face query 340.65 ms, worst of 308 actual candidate cycles 340.12 ms, and face
confirmation 610.65/671.26 ms. There were no material uploads, reference-index
rebuilds or OCCT calculations in these interactions.

Review found a separate preexisting-Sketch case: native Part wires already inside
the material base cannot be replaced by appending an active Sketch layer. The
active-Part path now requires a separate annotation baseline before taking that
replacement path; otherwise it uses the complete native publication. A regression
checks newly authored versus preexisting baseline classification. A large-model
GUI fixture forces a new complete publication and verifies exactly one stroke
per native Sketch segment after activation. `preexisting-sketch-guard-gate.log`
passed, and `sketch-preexisting-part-1796433096961288100` passed the actual
activation/wire-count check in 86.40 s. Its complete-publication fallback still
took 5,654.81 ms, so the latency requirement remained unmet in this case.

The next integration separates eligible existing annotations during ordinary
root publication. It removes their exact owner/occurrence entries from the
disposable base and reuses the established native reference-vertex remapper.
Native source packets remain untouched. Existing/current annotation suffixes are
published separately; nested reference caches retain a material prefix and are
initialized with all current annotations before commands consume them. The
initial scope remains ordinary reference Assemblies and single-Body imported
Parts. `existing-annotation-split-gate.log` and
`existing-annotation-selection-gate.log` passed native material/reference
equivalence, existing Sketch edits, Undo/Redo, display stroke counts and candidate
comparison. `existing-annotation-positive-hit-gate.log` also passed explicit
positive-hit assertions before comparing complete semantic candidate lists.
`sketch-preexisting-part-1796433775972601100` then passed the large GUI rerun
in 86.91 s: activating the Part whose Sketch was already present in the new
publication took 645.10 ms, with exactly one display stroke per native segment,
zero material publications/uploads, reference-index rebuilds and OCCT calculations.
The preceding Sketch OK was 963.81 ms and tab return 735.09 ms. That OK sample
still has limited margin below 1 s. `existing-part-assembly-annotations-gate.log`
passed the extended native fixture with an existing Assembly-owned Sketch and
Point alongside the Part Sketch (0.34 s total).

`sketch-lifecycle-root-1796434199201879700` passed the root GUI rerun in
67.70 s after this integration: open 780.74 ms, OK 618.21 ms, Undo 411.84 ms,
Redo 498.65 ms, ordinary selection 451.16 ms, dimension inspection 206.48 ms,
and tab return 591.78 ms. All measured operations remained below 1 s with zero
body calculations. The first attempted invocation passed an unsupported
literal `root` context and was rejected by the harness; it is not acceptance
evidence. Root mode uses an empty context argument.

Active Assembly publication now consumes the same supported wire/datum
eligibility predicate as the annotation layer. A Point, Axis or 3D Curve no
longer unconditionally forces unchanged component material through a complete
scene rebuild. The ordinary activation shortcut still requires its original
empty-annotation condition; it cannot bypass publication of these datums.
`existing-assembly-activation-gate.log` passed (0.22 s), including rejection of
unsupported Plane presentation and a rolled-back history boundary. The first
large GUI fixture for existing Point/Axis annotations failed its own presence
assertion because it searched by history row ID rather than geometric entity
ID. The assertion was corrected to use the command's returned `entity` identity;
the actual activation and following reference-entry run remain pending.

`sketch-preexisting-assembly-1796434529875241200` subsequently passed actual
activation in 538.96 ms, with one stroke per Sketch segment, unchanged native
datum/reference counts, zero material publications/uploads, reference rebuilds
and body calculations. Its following reference test exposed a second harness
precondition: `component.list` used the already active subassembly, so its relative
paths could not index the top-level occurrence frame map. The oracle now requests
the displayed root explicitly. The complete combined run is still pending.

The property-opening inventory now enumerates 29 known actions and records
disabled actions explicitly for root, nested Assembly, active Part and standalone
Part contexts. It checks Cancel against the exact material vertices, triangle
indices, face identities and unchanged document state, as well as calculation
counts and fully presented frame timing. This is opening/Cancel coverage only;
it does not establish completion of every command's authoring/reference matrix.

The first root inventory (`all-commands-root-1796434641095168900`) reached all
12 applicable modeling/reference property actions. Ten opened below 1 s; the
Feature menu's Sketch shortcut took 1,553.68 ms, and the first Mirror took
1,640.98 ms. The latter's measured in-handler phases totalled about 687 ms;
action/event/presentation timing is being separated before assigning a cause.
The inventory then incorrectly attempted Body Scale in an Assembly, where that
Part Body operation has no dialog; its context applicability has been corrected.
This run was not an overall pass. The empty Feature Sketch work-plane carrier
now uses the same exact selected-support resolution as Point/Axis/Plane, only
when its private Sketch has no own plane attachment or authored geometry.

Point Features are now eligible for the ordinary Assembly annotation layer.
Their current native markers/Origins are emitted separately from component
material; other cut types still invalidate this path. The root material baseline
omits these Point definitions, and descendant deltas include their native packet.
`point-annotation-gate.log` passed (0.25 s): full native reference equivalence by
semantic identity and exact coordinates, repeated rotated descendants, Point
Undo/Redo, and rejection when the definition becomes material. The new synthetic
fixture first omitted the required subtractive Assembly definition flag, then
incorrectly compared private packet order; both test issues were corrected.
Packet layout may differ, but authored geometry, occurrence identities and
complete picker candidates remain the required contract. Large-model Point OK
and Feature Sketch reference-entry measurements remain pending.

`datum-confirmation-root-1796435001179748500` passed in 79.36 s. Point Feature OK
took 999.82 ms versus the earlier 7.3 s example, with unchanged material,
face/occurrence identities and component metadata, and zero body calculations.
That sample has essentially no margin. Its 529.11 ms source-preparation phase
still copies a complete transaction Workspace, including distinct calculated
Part publication allocations. Reference-only preparation is being moved to a
private current-state snapshot using the existing immutable session-sharing
contract. It retains native source caches and live unsaved source authority,
without copying Undo history or replacing live sessions. Extended native tests
check source/publication isolation and current unsaved/cached inputs; this new
path has not yet been built or measured.

`feature-sketch-reference-root-1796435080617313800` passed geometry/reference and
Cancel checks in 126.30 s, but failed the speed target: opening was
717.86/683.32 ms while reference confirmation was 3,188.82/3,119.45 ms. The
Feature Sketch subtype also needed the established selected-support path for
the assignment callbacks and placement preview. Those additional two guards
have been extended; the full solver remains unchanged. Remeasurement is pending.

`sketch-preexisting-assembly-1796435206990193800` passed the complete combined
run in 185.61 s: existing Sketch/Point/Axis activation 521.65 ms, repeated
activation 383.99 ms, following Sketch openings 575.02/625.80 ms and exact face
confirmations 610.53/648.03 ms. All 308 right-click cycles completed below
387.95 ms. Each segment remained present once, native datum/reference counts
were unchanged, and the measured paths used zero material publications/uploads,
reference rebuilds or body calculations.

`annotation-index-sketch-layer-gate.log` also passed 144 repeated radius edits,
native round trips, display states, exact framebuffers and picking orders.
`all-selected-supports-gates.log` passed the updated native Assembly and
annotation-cache suites: the first exact solve now explicitly checks all five
support kinds (plane, point, axis, edge and synthetic midpoint) across three
direct/repeated rotated occurrences, before the full-scene oracle can materialize
any deferred input. None flattened unrelated intermediate material.

`reference-source-snapshot-gates.log` passed all three native suites in 5.15 s:
Assembly annotation caching, component sources and Assembly profile commands.
The new private reference-input preparation preserves live current calculated
publication storage, unsaved Part authority, native cached sources, revisions,
dirty flags and Undo/Redo state. Returned occurrence metadata is independent.
`datum-confirmation-root-1796435976388350100` then passed the large GUI fixture
in 77.48 s. Point Feature OK took 507.44 ms, with source preparation reduced
from 529.11 to 39.34 ms. Component material, coordinates, face/occurrence
identities and all component fields remained unchanged; no body calculation ran.
The opening preview still fell back to the full packet when the input contained
a preceding construction (963.47 ms in its context-resolution phase). That
distinct remaining opening cost is not covered by the improved OK timing.

`feature-sketch-reference-root-1796436064502300800` passed in 121.59 s. Feature
Sketch openings took 692.18/666.19 ms and actual face confirmations took
664.81/738.00 ms, versus the previous 3.19/3.12 s. Both independent plane
equations, exact occurrence identities and unchanged Cancels passed. All
324 right-click cycles completed within 273.74 ms; material publication,
GPU upload, reference rebuild and body-calculation counts remained zero.

The isolated Mirror inventory `all-commands-root-1796436280681828200` passed
functional checks for three open/Cancel cycles but failed the speed target:
1,796.47/1,531.98/1,627.23 ms. Action handling took 637–827 ms and event
processing added 802–874 ms. The paint diagnostic rerun
`all-commands-root-1796436368754628000` attributed 684–713 ms to preparing
inspected reference faces in the first frame. Its original implementation
copied face identity strings for every displayed and original triangle,
including unrelated occurrences. The lookup now borrows the requested
identities, rejects irrelevant occurrence paths before decoding ancestry and
validates each confirmed fragment once. A frozen pre-change oracle covers
native and nested Boolean identities, repeated triangles, multiple occurrences,
plane exclusions, original-only faces, incomplete triangle tails and stale or
reordered confirmations. Build, native comparison and GUI remeasurement are
pending; no speedup is claimed for this last change yet.

The activation fixture now also has a separate ordinary-selection mode that
uses actual mouse hover, right-click cycling and left-click confirmation on
native faces, edges and points of the active Part occurrence. It checks every
offered occurrence, Tree synchronization, unchanged document state and absence
of material calculation/publication. This new GUI check is awaiting its build.

`inspection-reference-dependent-gates.log` passed all nine suites in 98.30 s:
viewer contracts (including 84 frozen-oracle inspection comparisons), context
reference transactions/refresh/geometry, Sketch context conversion, Feature
prototype and Axis GUI contracts, Feature draft geometry and reference Tree.
The root inventory rerun `all-commands-root-1796436853383227000` passed in
61.51 s. All 12 applicable property actions opened in 669.22–966.73 ms;
Mirror took 966.73 ms and Pattern 763.11 ms. Cancel preserved exact material
coordinates, triangles, face identities and document state. No material
publication, upload, reference rebuild or body calculation occurred. The other
17 actions were unavailable in this Assembly context. This is opening/Cancel
coverage, not a complete authoring test for each command.

Ordinary mouse verification exposed a separate gap: the confirmation callback
handled whole Containers, but a Faces/Curves/Points filter offers individual
geometry. Those clicks did not synchronize the owning feature in the Tree.
The callback now reuses the ordinary face/edge/point ownership rules to select
the owning row while blocking the reverse Tree notification. The exact
confirmed support remains available to command preselection; it must not be
replaced by the whole feature. Reference-entry and active Sketch callbacks
retain their earlier priority. The first run failed Tree synchronization;
the next reached Face/Edge confirmation in 114.50/96.56 ms but its point probe
targeted a non-topological helper from the reference packet. The fixture now
requires an actual imported STEP vertex and verifies exact preselection
identity as well as the inherited Tree occurrence path. This final corrected
test and implementation passed in `ordinary-selection-root-1796437495811420800`
(49.97 s). Face, Edge and real STEP Vertex confirmations took 175.14, 162.16
and 168.48 ms. Queries took 32–136 ms, hovers 168–186 ms and filter changes
44–47 ms. Exact preselection identity, owning Tree row, unchanged documents
and no calculation/publication passed. A subsequent fixture amendment forces
at least one actual right click even when the desired native candidate is
offered first; that amendment still needs a rerun.

The empty reference Feature work-plane path now gathers the pending placement
and every preceding construction's references, including nested Curve Points
and Axis up-to endpoints. It reuses the existing construction-input collector
and the unchanged resolver. Its previous one-construction guard forced a full
Assembly reference copy even for an unrelated preceding Point. An optional
full-input oracle compares all private construction definitions, Feature
history, reference errors and the resolved Sketch. The large oracle fixture
attaches its preceding Point to a real native source vertex. Both the oracle
and acceptance timing are pending after this extension.

## Active Part material-command inventory

`all-commands-part-1796437571418944800` passed its functional open/Cancel
inventory in 258.09 s: 28 applicable actions and one unavailable action.
The first 12 reference/Feature actions opened in 369–564 ms. However, the
legacy material-property routes rebuilt the complete displayed Assembly:
Extrusion 12,267.70 ms, Revolution 9,472.50 ms, Sweep2D 9,377.29 ms,
Sweep3D 9,296.90 ms, Helical Curve 9,783.12 ms, Helical Sweep 9,422.67 ms,
Loft 9,266.53 ms, Hole 9,557.42 ms, Holes 9,228.10 ms and Shaft Thread
9,151.70 ms. These openings each published/uploaded the Assembly once without
calculating any material. Their Cancels generally took 7.5–7.6 s. Fillet,
Chamfer, Shell and Drill Point opened quickly, but their unchanged Cancel
still republished the large scene and took about 4.5 s. All Cancels preserved
exact material coordinates, triangle indices, face identities and documents.

New Sweep2D, Sweep3D, Helical Curve/Sweep and Loft creation now retain the
validated input material using the existing source-generation/publication
guard. Tree and reference preparation still run. The private command wire
and Origin use the existing transient presentation, and a real source change,
Sketch editor transition or committed result invalidates reuse. Sheet
Transition is excluded. Editing existing history keeps its actual rollback
input. The repeat `all-commands-part-1796438067136590500` passed in 179.55 s:
Sweep2D 577.93 ms, Sweep3D 494.12 ms, Helical Curve 433.16 ms, Helical Sweep
558.60 ms and Loft 455.53 ms, with no material publication/upload/reference
rebuild/calculation on these openings or Cancels. This run covers empty
creation and Cancel only; authored preview/editing coverage remains pending.

The first Extrusion/Revolution change did not improve their opening: the
empty owned Sketch raises the established incomplete-profile exception,
which publishes through a different callback branch. The next revision
handles that branch with the same validated creation input. Further pending
changes cover Hole/Holes/Shaft Thread and the unnecessary Cancel rebuilds.
Retained material commands must also publish their current dimensions: the
common scene annotation generator is reused explicitly, rather than omitting
dimensions or duplicating the placement mathematics. A GUI oracle will force
the original complete scene and compare dimension definitions after successive
numeric preview edits; oracle overhead is excluded from acceptance timings.
These last changes are being built and are not yet verified. No UI strings or
native file formats have been changed by this extension.

The build now includes the above creation/Cancel changes and explicit reuse of
the common parameter-dimension generator. The first large dimension oracle
(`all-commands-oracle-part-1796438802622592500`) stopped at Extrusion because
bitwise comparison distinguished a normal component of `-6.12e-17` from zero.
Transient directions subtract two transformed points, whereas the complete
Assembly publisher transforms the direction directly. The oracle now compares
positions/vectors within `1e-9` and values/angles within `1e-10`, retaining exact
comparison of all other dimension state and owner/key identity. It checks that
references remain local or use the exact active occurrence. No production
precision was changed.

`all-commands-oracle-part-1796438984412418100` then passed in 366.14 s. It opens
all 28 applicable actions, performs three successive coordinate edits where
available, invalidates the retained publication, rebuilds the original full
scene and regenerates the same preview before comparing dimensions. Counts
matched for Extrusion (2), Revolution (1), Sweep2D (1), Helical Curve/Sweep (1
each), Loft (1) and Hole (8). Empty Sweep3D, Holes and Shaft Thread drafts have
zero dimensions in both paths; this does not verify their later authored
profiles or selected supports. All commands preserved exact material and
document state after Cancel and made no body calculation. The oracle's forced
full publications/Cancel timings are deliberately excluded from acceptance.
Ordinary end-to-end inventory timing, real face-reference entry for the nine
material placement commands and the dependent GUI regression suites are next.

The normal run `all-commands-part-1796439429180301500` passed in 79.48 s,
including loading. All 83 measured interactions (28 command openings, 28
Cancels and 27 numeric edits) stayed below 1 s. The maximum was Hole opening
at 653.60 ms. Material publication, GPU upload and body-calculation counts
were zero throughout. Each Cancel preserved the exact material coordinates,
triangles, face identities, camera and document state. This is measured
creation/preview/Cancel coverage, not an assertion that authored history
editing or all nested Sketch transitions now meet the target.

| Creation action | Before (ms) | After (ms) |
| --- | ---: | ---: |
| Extrusion | 12,267.70 | 442.82 |
| Revolution | 9,472.50 | 458.94 |
| Sweep2D | 9,377.29 | 519.66 |
| Sweep3D | 9,296.90 | 422.87 |
| Helical Curve | 9,783.12 | 432.24 |
| Helical Sweep | 9,422.67 | 500.00 |
| Loft | 9,266.53 | 405.91 |
| Hole | 9,557.42 | 653.60 |
| Holes | 9,228.10 | 389.65 |
| Shaft Thread | 9,151.70 | 237.19 |

### Dependent material commands and persistent Sketch references

`material-preview-dependent-gates.log` records 12 passes out of 13 GUI suites
in 278.26 s: Sweep2D, Sweep Sketch frame, Helical Sweep, profile frame, profile
opening limits, feature selection, Holes, edge-treatment creation, drill
opening, missing-profile scene, Loft and General Surface. The remaining
`owned_profile_reference` test failed after confirming a new reference to
another ordinary Part in an Extrusion-owned Sketch. The circle survived but
the four external bindings did not. The original 2026-12-04 Windows executable
fails identically (`owned-ref-baseline-1796439962919499300`); this was not
introduced by retained command previews.

Tracing found the deliberately implemented older policy that detached every
new ordinary-Part reference at Sketch finish. The user's current authorization
supersedes that policy. The pending fix removes automatic detachment in GUI and
CLI Sketch batches and the direct-command rejection. It reuses existing exact
context bindings and atomic Part/Assembly dependency publication, with the
existing cycle checks at preparation and commit. Explicit detachment remains
available; native fields, templates and placement mathematics are unchanged.
Tests now require persistence for ordinary and Skeleton source Parts, including
direct creation/replacement, native round trips, repeated edits, exact curve
equations, dependent solid volumes and unchanged sources. The GUI matrix also
requires both projected source types to remain constrained during dragging.
The build succeeded. `persistent-sketch-reference-gates.log` records passing
owned-profile GUI (17.05 s), ordinary/Skeleton standalone and Feature-owned GUI
(10.71 s), native reference refresh/geometry and all-five-language validation
(23.52 s). Both GUI suites preserve references through final confirmation,
Cancel, native reopen and Undo/Redo; the latter also checks three successive
constrained drags for both source types. The expanded native transaction test
initially failed because its new create/Undo/new-edit sequence assumed that
revision numbers are reused after Undo. Revisions are unique; the assertion
now compares against the previously allocated revision. The test also replaces
a compatible independent point reference rather than attempting to turn the
support of a projected curve into a point. This test correction and dependent
native gates are being rebuilt. The changed CLI description is translated into
all five catalogues and obsolete temporary-reference messages are removed.

The corrected native matrix and four dependent suites all passed in 3.82 s
(`persistent-reference-dependent-gates.log`): context reference transactions,
document dependencies, Sketch references, profile Sketch batches and Section
Sketch batches. The transaction matrix now covers ordinary and Skeleton source
Parts for all supported external reference kinds. The existing dimension/edit
matrix in the Sketch reference suite also passes. Combined with the preceding
GUI, refresh, geometry and localization checks, this completes this policy
increment's targeted gates. It does not complete the broader speed acceptance,
all embedded-owner mouse interactions or general cross-Part placement.

### Material placement references in the active Part

`material-references-part-1796440909572330500` passed in 622.44 s, including
36.54 s loading. It performs two real planar-face picks per command in the
large Assembly's exact active nested Part: Extrusion, Revolution, Sweep2D,
Helical Curve, Helical Sweep, Loft, Hole, Sweep3D and Holes. All 109 measured
interactions, including activation and first/repeated candidate queries, stayed
under 1 s; the maximum was Hole opening at 663.323 ms. The 2,952 actual right-click
cycles reached a maximum of 282.710 ms. No material publication, GPU upload,
reference-mesh rebuild or body calculation occurred. All 18 Cancels preserved
document state, camera and material counts; each confirmed binding retained its
exact owner/key/relative occurrence and satisfied the native plane equation
within `1e-6` mm. This covers planar placement entry with the ordinary All
selection filter, not every curved support or embedded editing path.

| Command | Maximum opening (ms) | Maximum face confirmation (ms) |
| --- | ---: | ---: |
| Extrusion | 461.755 | 513.647 |
| Revolution | 487.899 | 522.496 |
| Sweep2D | 544.787 | 521.742 |
| Helical Curve | 469.948 | 408.723 |
| Helical Sweep | 530.889 | 477.319 |
| Loft | 449.070 | 459.551 |
| Hole | 663.323 | 459.912 |
| Sweep3D | 431.558 | 474.502 |
| Holes | 412.137 | 400.149 |

The run's final summary line used the older datum-command labels; the individual
action names and all measurements are correct. That diagnostic label is fixed
in the next build. A separate five-command owned-Sketch transition matrix is
prepared and not yet run. It measures entry, Finish, re-entry and Sketch Cancel
after three parent coordinate edits, checks draft identity and native document
immutability, and verifies exact material after parent Cancel. Intentional
camera alignment is completed outside the interaction samples and reset by the
fixture before ordinary parent Cancel; these samples do not measure animation
duration. No production Sketch transition optimization is claimed yet.

`owned-sketch-part-1796441608114770600` established the transition baseline and
passed the functional checks in 308.86 s. First entry took 18,627.70 ms for
Extrusion, 15,365.20 ms for Revolution, 9,290.33 ms for Sweep2D, 10,385.20 ms for
Helical Curve and 9,605.47 ms for Helical Sweep. Extrusion/Revolution entry
published the complete scene twice. Returning from the Sweep/Helical editors
took 11,926–13,302 ms and also published twice. Exact material and document
state survived all parent Cancels; no body calculation occurred.

The next build reuses the established validated creation input and editable
Sketch layer for these transitions. Extrusion/Revolution's closing Properties
handler owns the initial complete Sketch UI refresh; the unused earlier full
publication is omitted only while the generation guard remains valid. Return
retires the private Sketch layer before the ordinary parent preview. Sweep and
Helical return similarly let their existing preview callback own the refresh
when its unchanged input is valid. Existing rollback and changed-source paths
retain their normal full publication. A needless copy of the active Part's
calculated boundary vector during frame preparation is replaced by a const
borrow, without changing resolution. This build is not yet verified.

The first retained-transition run `owned-sketch-part-1796441969024032900`
passed its functional checks in 168.37 s. Extrusion entries took 336.91/331.45 ms
and Finish/Sketch Cancel 569.83/542.50 ms; Revolution 315.84/337.11 ms and
595.84/574.18 ms; Sweep2D 340.45/338.59 ms and 428.70/415.78 ms. These paths made
no full publication. Both Helical commands still fell back to full publication:
their context contains parent-owned axis/endpoint objects, while the existing
Sketch layer accepts only the edited Sketch's owner. This is a conservative
rejection, not evidence that the context can be omitted.

The next layer API accepts an explicit, fixed set of additional private context
owners in the same occurrence. It rejects unknown owners, occurrence changes,
material and existing base-owner replacement, retaining each item's actual
identity. The framebuffer/picking matrix is extended to 288 successive radius
edit cases with/without private context, persisted Sketches, driving/reference,
locked/unlocked and three display modes. The Windows build and all 288 cases
passed (`private-sketch-context-gates.log`, 32.40 s).

This increment deliberately still rejects non-overlay model wires: those require
the ordinary GPU edge publication, and accepting them without uploading their
small edge packet would omit visible context. Therefore authored Helical guide
profiles with such wires still need the complete path and further optimization;
the empty-profile timing matrix must not be reported as coverage of that case.

The resulting empty-profile run `owned-sketch-part-1796442778152100300`
passed in 67.85 s including file loading. All five commands retained the exact
material publication, with zero material GPU uploads and zero body calculations:

| Command | First/repeated entry, ms | Finish / Sketch Cancel, ms |
| --- | ---: | ---: |
| Extrusion | 331.477 / 344.235 | 580.800 / 540.901 |
| Revolution | 312.461 / 343.518 | 603.756 / 572.962 |
| Sweep 2D | 336.785 / 321.914 | 433.642 / 419.378 |
| Helical Curve | 356.833 / 360.725 | 331.410 / 317.784 |
| Helical Sweep | 353.133 / 359.180 | 320.375 / 311.727 |

The intentional camera-alignment animation was completed outside the measured
entry/return intervals. These figures measure synchronous command work and the
presented frame; they do not include animation duration. The six dependent GUI
gates passed in 187.77 s (`owned-sketch-dependent-gates.log`): Sweep 2D, Sweep
Sketch frames, Helical Sweep, profile frames (all three planes and eight Origin
orientations), owned-profile references, and persistent external Sketch references.

The next increment uploads private non-overlay context wires to a separate small
GL buffer, retaining the ordinary edge display modes, depth tests, identity and
selection colour functions. It does not reclassify them as overlays or alter
the material buffer. Unknown owners, another occurrence, active-Sketch model
wires, camera-dependent annotations and display helpers remain rejected.
The expanded five-display-mode framebuffer/picking/confirmation matrix passed
all 720 repeated-edit cases in 81.97 s (`private-sketch-wire-gates.log`). It
compares exact framebuffers and all candidate identities/order against ordinary
publication, includes actual mouse confirmation of the context edge, axis/point
confirmation, unchanged-buffer reuse and source invalidation. An initial fixture
attempt incorrectly called `confirm_reference` with `Edge`, which that API does
not implement; the corrected fixture uses the actual mouse picking path. No
production selection contract was changed to accommodate that test.
The large-Assembly mouse-authored profile fixture
`owned-sketch-drawn-part-1796443464264924400` passed functional checks in
168.12 s. Each command creates its actual private profile by mouse, finishes,
reopens the unchanged profile and cancels. Sweep 2D and both Helical commands
kept all these interactions below one second with zero material publications,
GPU material uploads and body calculations. Entering the Helical guide with its
authored base circle visible took 376.603 / 353.865 ms (Curve / Sweep), and
returning took 342.274 / 336.773 ms. Exact private definitions and unchanged
document/material state after final Cancel were checked.

This run exposed the remaining conservative creation fallback for newly drawn
Extrusion/Revolution profiles: Finish took 12173.2 / 9532.98 ms, reentry
12505.0 / 12782.5 ms, and Sketch Cancel 13675.5 / 14086.4 ms. Those paths still
republished the complete Assembly although only the already-prepared private
operation wire, plane and dimensions changed. The next increment retains this
input only for a newly authored profile absent from the source document; adopted
existing Sketches and changed sources retain the established complete path.
The resulting `owned-sketch-drawn-part-1796443695802116600` passed in 75.42 s,
including loading. All 69 measured interactions were below one second (maximum
604.587 ms), with zero material publications/uploads/calculations. Extrusion
Finish/reentry/Sketch Cancel became 564.827 / 440.310 / 554.956 ms; Revolution
became 604.587 / 392.180 / 572.432 ms. This Revolution fixture deliberately had
only a circle and was still missing its required native construction axis; it
therefore exercises an incomplete draft, not a valid Revolution preview. The
next fixture adds that axis by mouse and requires a nonempty operation wire.
The separate dimension/preview-wire oracle
`owned-sketch-drawn-oracle-part-1796443782869530400` passed in 234.08 s. The
five dimension counts were 2/1/1/1/1; preview-edge counts were 3/0/3/1/1.
The zero Revolution preview is the missing-axis case described above.
It compares dimension equations within 1e-9 mm / 1e-10 numeric tolerance,
preview coordinates within 1e-9 mm, and exact serialized wire identity/style.
Forced complete publications and their later restoration are oracle overhead,
not acceptance timings.

The entry timings above exclude the intentional 850 ms camera orientation
animation. A separate `owned-sketch-ready` run now waits for that animation to
finish naturally inside each entry interval, before drawing its final frame.
This must be measured before reporting complete stable-view readiness below
one second; forcibly ending an animation is not evidence for that claim.
The baseline `owned-sketch-ready-part-1796444087451509200` passed functional
checks in 86.76 s, including the newly drawn Revolution construction axis and
nonempty operation preview. Its 72 interactions still had zero material
publications/uploads/calculations, but complete entry took 1188.48–1528.33 ms.
The next build shortens orientation animation only while a Sketch is active
from 850 to 250 ms, retaining its exact target/interpolation and the established
duration for ordinary model navigation. Complete stable-view timing is running.
The first attempt inferred the shorter duration from the View's active Sketch
owner. `owned-sketch-ready-part-1796444282679057100` passed functional checks
in 81.94 s but showed that this inference is too late for Extrusion/Revolution:
their deferred dialog teardown publishes the active owner after requesting
alignment. The corrected API accepts an explicit duration, and the shared
Sketch-alignment caller supplies 250 ms. Ordinary view callers keep 850 ms.
The corrected Windows header rebuild passed. The complete-readiness run
`owned-sketch-ready-part-1796444754503803400` passed in 78.51 s including loading:
all 72 measured interactions were below one second, maximum **867.518 ms**,
with zero material publications, material GPU uploads and body calculations.
Unlike earlier entry numbers, these wait for the real camera animation to finish
naturally and present the final frame. Native private definitions and exact
material/face identities after final Cancel were preserved.

| Command | First/repeated complete entry, ms | Finish / Sketch Cancel, ms |
| --- | ---: | ---: |
| Extrusion | 662.242 / 725.066 | 551.992 / 542.262 |
| Revolution with authored axis | 611.533 / 738.037 | 584.194 / 560.339 |
| Sweep 2D | 760.520 / 823.356 | 423.153 / 425.618 |
| Helical Curve | 767.583 / 818.113 | 327.477 / 318.313 |
| Helical Sweep | 749.299 / 867.518 | 374.996 / 311.502 |

Complete Helical guide entry with the authored base circle visible took
685.772 / 687.229 ms; Cancel took 334.032 / 312.240 ms. The expanded dependent
GUI gates passed: 10/10 in 460.23 s in
`settled-owned-sketch-dependent-gates.log`, including profile and return frames,
external constraints, ordinary feature selection and persistent owned references.
The valid-axis Revolution oracle
`owned-sketch-drawn-oracle-part-1796445766806635700` passed in 92.64 s: one
parameter dimension and all four operation preview edges match the ordinary
complete publication, including exact identity/style and coordinates within
1e-9 mm. Its forced full publication/Cancel is oracle overhead. The standalone
Part complete-readiness run `owned-sketch-ready-standalone-1796445859513871300`
passed in 74.51 s including fixture loading: 72 interactions, maximum
692.740 ms, with naturally completed camera animation and no body calculation.
Unlike retained Assembly material, the existing standalone path still publishes
its small input scenes during these transitions; no zero-publication claim is
made for that path.

A subsequent review found an additional GPU lifecycle boundary: the first base
paint or a forced GL rebuild can occur while the private Sketch wire already
exists. The base upload must use only its immutable edge prefix, including the
silhouette-topology input; otherwise a context wire could also enter the base
buffer and survive layer removal. The focused matrix now exercises first paint,
forced base upload and removal against the exact normal framebuffer. This small
follow-up passed the Windows build and all 720 focused cases in 82.75 s
(`sketch-wire-first-paint-gates.log`). This includes exact framebuffers and
picking order, private context edge/axis/point confirmation, first base paint,
forced GPU rebuild, layer removal and rejection of changed ownership/path.
The preceding ten dependent GUI gates used the complete-readiness binary before
this narrow base-upload-prefix correction. Neither change adds user-visible
text; the localization review found no new catalogue entries.

The command inventory now has separate application groups for additional
Modeling actions, Assembly projection/wrapping, Mechanical, Surface and Sheet
commands. Their baseline measurements are pending; the prior 29-action inventory
must not be described as exhaustive coverage of the application.

The preceding-construction work-plane oracle passed in
`datum-confirmation-oracle-root-1796445934097366300` (90.77 s including setup).
The separate acceptance run `datum-confirmation-root-1796446024926443400`
passed in 77.02 s: Point Feature opening 715.805 ms and confirmation 528.891 ms,
one intended document transaction, zero body calculations and unchanged exact
component material, face/occurrence identities and placement. Oracle rebuilding
is excluded from those acceptance timings. A new optional Curve-parent matrix
will measure switching spline/polyline, enabling/disabling a tangent and cycling
all three signed local axes; it independently checks incoming/outgoing native
cubic derivatives and stable authored points. Its completed result is recorded below.

The forced ordinary-candidate-cycle run
`ordinary-selection-root-1796446102022987700` passed in 54.68 s including load:
32 timed filter/query/hover/cycle/confirmation actions, maximum 207.554 ms.
Faces, edges and points retained the exact active Part occurrence and synchronized
the owning Tree feature without calculation or document mutation.

The additional Mechanical group confirms unnecessary complete Assembly
publication in new Keyway/Groove/Spline/Gear dialogs. Their existing callback
already owns the analytical preview wire, Origin and parameter dimensions; it
does not change the calculated material before OK. The pending fix extends the
same creation-only input-generation/publication guard to these four native
feature kinds, including the five Gear variants. Existing Properties rollback,
preview mathematics and explicit material commit are unchanged. The expanded
fixture also exercises three coordinate changes and can compare all parameter
dimensions and preview wires with the ordinary complete publication. Build and
post-change timings for this extension follow below; no new UI text is added.

The Windows build passed. Acceptance run
`mechanical-commands-part-1796446462124802200` passed functional checks in
73.38 s including loading. All eight openings and Cancels are below one second;
all 40 interactions have zero material publications/uploads/body calculations.
Two Worm Wheel coordinate edits exceed the target (1010.40 and 1104.88 ms).

| Mechanical command | Open, ms | Maximum coordinate edit, ms | Cancel, ms |
| --- | ---: | ---: | ---: |
| Keyway | 467.608 | 515.829 | 288.752 |
| Groove | 414.807 | 502.818 | 289.172 |
| Straight-sided spline | 452.906 | 492.783 | 327.876 |
| Cylindrical gear | 551.080 | 723.918 | 295.378 |
| Internal gear | 768.060 | 963.721 | 328.678 |
| Bevel gear | 554.041 | 818.684 | 342.055 |
| Worm | 514.672 | 644.878 | 303.465 |
| Worm wheel | 651.081 | 1104.880 | 362.573 |

The separate complete-publication oracle
`mechanical-commands-part-1796446679881145800` passed in 414.23 s. Dimension
counts are 1/1/1/7/7/6/7/7; preview-edge counts are
0/0/0/420/1202/340/20/880. Exact metadata/identity and 1e-9 mm preview-coordinate
equivalence passed for every variant. The first three are incomplete drafts
without their required support; zero edges must not be interpreted as verified
complete machining previews. A further fixture adds a calculated native shaft
to the unsaved private large Assembly and exercises actual cylinder picking for
these three commands. Its first run
`mechanical-commands-part-1796447227727911900` failed because the no-calculation
guard included the explicit source-fixture construction. The guard now starts
after setup, and setup waits for the imported source's queued publications to
settle before command timing. This is not command prewarming; the measured
first command must still satisfy the same functional and performance checks.
The corrected Windows build and acceptance run
`mechanical-commands-part-1796447690392312300` passed in 181.27 s including
private shaft construction/import. The 21 timed interactions all remain below
one second: Keyway/Groove/Spline open 424.230/367.892/429.924 ms, actual cylinder
confirmation 732.972/482.524/654.286 ms, and Cancel 281.654/289.048/290.947 ms.
All have zero material publication/upload, reference-index rebuild and body
calculation. Actual hover/candidate cycling/LMB retained exact support identity
in the active Part frame, produced a nonempty machining preview, and Cancel
preserved material, documents and camera. Placement coordinates are constrained
by the selected support, so this run does not claim coordinate-edit coverage.
The separate complete-publication oracle
`mechanical-commands-part-1796447889532427900` passed its dimension/wire and
Cancel checks with the valid supports: Keyway/Groove/Spline have 3/3/6 dimensions
and 16/20/144 preview edges. Identity and style match exactly; coordinates match
within 1e-9 mm. Its forced complete publication invalidates retention, so its
6-second Cancel timings are oracle overhead, not acceptance measurements.

`curve-parent-tangents-root-1796446535575544200` passed in 101.94 s. Its 13
parent operations (spline/polyline, tangent enable/disable, all signed X/Y/Z
axes) took 421.172–481.194 ms, with zero material publication/upload. Incoming
and outgoing native cubic derivatives agree with the requested directions to
1e-10, and all authored point positions/IDs remain unchanged. The larger
35-action workflow still has a first-child-opening outlier of 1131.23 ms;
remaining measured actions are below one second. This supersedes the older
unverified concern about full publication on parent tangent edits, not the
remaining first-child latency concern.

Mechanical baseline `mechanical-commands-part-1796446209227115400` passed the
functional checks in 196.58 s. Opening Keyway/Groove/Spline/Cylindrical Gear/
Internal Gear/Bevel Gear/Worm/Worm Wheel took respectively
12877/9236/9828/9608/9507/9822/9292/10349 ms. Cancel took 7539–8222 ms.
Each open and close published/uploaded a complete Assembly, with no native
material calculation and unchanged geometry/identity after Cancel. This is
scene preparation overhead, not a slow solid algorithm.

The remaining cold history-rollback case has a related but distinct cause.
Its material really changes: the representative Point Feature precedes a later
Pattern occurrence, which must disappear from both display and reference entry
while editing the Point Feature. Keeping the final scene unchanged is therefore
incorrect. The current flattened View packet makes that small history change
rebuild world-space component arrays, reference packets, presentation metadata
and GPU preparation for the whole Assembly. Warm whole-scene caching avoids
the second opening but does not solve the first.

A possible next design is immutable occurrence material chunks with shared
source buffers and a history-specific instance/index set. Exact references must
still use authored native geometry and the full occurrence path; source snapshot,
placement, visibility, cut output and presentation changes must invalidate the
affected chunks. Such a change would need equivalent rollback picking, silhouettes,
styles, source invalidation and Cancel/Undo tests, plus measured cold latency and
memory use. This paragraph records the architectural cause and a candidate, not
an implemented chunk renderer or a guaranteed subsecond rollback result. No
format change or historical-scene prewarming has been introduced.

A narrower implementation candidate for the measured append-only Pattern case
is an exact material prefix with its small suffix parked for Cancel. Existing
SurfaceBatch ranges are contiguous in triangle order, and PickingIndex already
supports verified shorter prefixes. This would still need a native proof that
only complete unchanged occurrences were removed, actual CPU/reference-packet
truncation, prefix-aware GPU line/silhouette state, source invalidation and exact
restoration. Reference midpoints are appended separately, so a display prefix
does not automatically prove a reference-point prefix. No such prefix lifecycle
has been implemented or measured yet; it must not use a hidden final-result
solid as rollback input or prewarm all historical scenes.

The Surface group baseline `surface-commands-part-1796448124029417500` passed
functional checks in 142.33 s. Boundary/Sewing/Intersection/Trim/Thicken openings
took 11921/9118/9501/9625/9117 ms; Cancel took 7439–8518 ms. Each published and
uploaded a complete Assembly, with no material calculation. General Surface
and Surface from Solid already reused valid material and took 507/68 ms to open.
The targeted fix reuses the established source-generation/publication guard
for the five remaining creation dialogs, retaining ordinary Tree, reference
filter, inspection and history-rollback initialization. A changed source or
committed operation invalidates reuse. Existing feature editing still displays
its actual rollback input. No placement solver, native format or UI text changes.
The Windows build passed. Post-change acceptance
`surface-commands-part-1796448349483206400` passed in 53.17 s including load.
Boundary/Sewing/Intersection/Trim/Thicken openings took
211.658/217.708/206.083/221.980/250.363 ms; Cancel 199.952–211.157 ms.
All 14 open/Cancel actions across the seven Surface commands have zero material
publications/uploads, reference-index rebuilds and body calculations, with exact
material/face identity, document and camera equivalence. General Surface and
Surface from Solid also remain below one second (450.166/71.030 ms).
A private native two-surface fixture also exercises actual row clicks, View
query/hover/cycling, confirmation and inspection toggles without committing a
modeling operation. Its first run `surface-commands-part-1796448402731515200`
passed all five commands: 66 interactions, maximum 412.719 ms, with zero material
publications/uploads, reference-index rebuilds and body calculations. Confirmed
edge/face identities remain exact and occurrence-local; Cancel preserves exact
material, documents and camera. Explicit fixture area and inspection-button-state
assertions are being added; their rebuild/re-run and dependent GUI gates remain
pending. The generic Sketch lifecycle timer is also being extended to include
naturally completed camera motion instead of a separate fixed settling delay.

`build-surface-inspection-and-sketch-ready.log` passed. The ten dependent
Mechanical and Surface GUI gates passed in 446.70 s
(`mechanical-surface-dependent-gates.log`): Spline 28.22, Groove 66.73,
Cylindrical Gear 90.73, Worm 5.15, Worm Wheel 153.19, Bevel Gear 23.27,
Internal Gear 48.24, Boundary/Fill/Sewing/Thicken 16.68, Surface Trim 9.89 and
Surface Intersection 4.55 s. These include the applicable actual creation,
references, Properties, Cancel/unchanged OK, native persistence and Undo/Redo
paths; Gear tests also exercise regeneration and failed confirmation.
The separate full-application Keyway gate
`mechanical-keyway-gate-root-1796449241108757100` passed in 15.69 s. Its optional
saved user-hub fixture is conditional on a private copied file and is not
claimed solely from this pass. These are functional gate durations including
explicit material calculations, not interactive-latency samples. Surface
assertion and complete Sketch-readiness performance re-runs remain pending.

Generic Sketch complete-readiness now waits for the real View animations to
stop and presents the settled frame inside the measured operation; it no longer
uses the old separate 950 ms fixture delay. Root run
`sketch-lifecycle-root-1796449280979625900` passed functional checks in 88.29 s:
38 measured actions, first/repeated complete Sketch entry 633.966/722.585 ms,
confirmation 886.340 ms. Four samples exceed one second: Properties opening
1062.890 ms, opening after inspection 1193.180 ms, and two dimension-editor
gesture sequences 1040.870/1052.280 ms. Those dimension sequences include hover,
press, release, double-click and final release with intervening presented frames;
they are composite interactions, not isolated double-click dispatch times.
Active-Part run `sketch-lifecycle-part-1796449369366613700` passed in 80.15 s:
37 actions, complete entry 476.215/602.306 ms, with one outlier at Sketch
confirmation (1076.620 ms). Both retain exact material/face identity and verify
the existing finite rectangle equations, repeated drags/dimension edits,
private/committed Undo/Redo, ordinary View/Tree selection and inspection with no
body calculation. They do not establish exhaustive Sketcher geometry coverage
or a universal subsecond workflow. Active-Assembly run
`sketch-lifecycle-assembly-1796449449595274300` passed in 70.21 s: 37 actions,
maximum 705.428 ms, complete first/repeated entry 511.967/647.266 ms and
confirmation 694.626 ms. Standalone run
`sketch-lifecycle-standalone-1796449519885602000` passed in 57.34 s: 38 actions,
maximum 465.569 ms, entry 465.569/446.783 ms and confirmation 349.156 ms.
Standalone continues to publish its small scenes normally; it does not share
the Assembly zero-material-publication contract. All four workflows passed
with zero body calculation. The optional saved user-hub Keyway trial was not
run: `build/cpp-windows-release/OTVOR-source.prtz` is absent.

The strengthened Surface fixture run
`surface-commands-part-1796449596388869700` failed during setup after 50.47 s:
the new area assertion read intentionally deferred physical properties. The
previous saved native fixture independently confirms `surface_area=null` and
`volume.pending=true`; it is not evidence of a zero-area surface. Setup now
requests explicit physical-property analysis before checking current area against
two 100 x 80 mm rectangles (16000 mm2, absolute tolerance 1e-6 mm2). This stays
outside command timing and its no-calculation guard. The rebuilt fixture re-run
is pending; no production calculation policy was changed.

`build-surface-fixture-analysis.log` and the corrected run
`surface-commands-part-1796449837942005000` passed (164.17 s including setup).
Explicit native analysis reports current area 16000 mm2. All 66 measured
interactions passed, maximum 418.361 ms, including asserted inspection off/on
states, exact source identities and unchanged material/documents/camera after
Cancel. Every measured action has zero material publication/upload,
reference-index rebuild and body calculation. This completes the targeted
Surface creation optimization and its native-support/GUI checks; it does not
claim all histories, source-invalidation variants or command families are done.

Additional Modeling inventory `modeling-commands-part-1796450062444434200`
passed in 59.18 s. Twist, projection, projection relief, wrapping, wrapping relief
and planar Surface opened/cancelled in 12 timed actions, maximum 543.713 ms,
with zero material publication/upload, reference-index rebuild and body
calculation; exact material/documents/camera were preserved. Straighten and
Restore Shape are disabled for this imported source and remain separate
fixture checks. This inventory establishes opening/Cancel, not every authored
projection/wrapping preview or confirmation path.

### Targetless Assembly Projection/Wrap creation

Baselines `assembly-commands-root-1796450154616591500` (63.59 s) and
`assembly-commands-assembly-1796450218285740100` (58.72 s) passed functionally.
Root Projection/Wrap opening took 4124.82/3231.54 ms; active Assembly took
1791.41/1394.70 ms. No material publication/upload or body calculation occurred,
but opening still built an unused complete Assembly preview input and resolved
the empty owned frame against the full reference packet. Root context resolution
took 900/882 ms; input/wire preparation took 2479/1554 ms.

Targetless Projection (without a reference direction) and Wrap now omit that
unused material preparation. Empty internal profiles can use the established
selected-placement/preceding-construction support resolver under the existing
generation/publication guard. Authored profiles, selected targets, reference
directions and existing history retain their required full paths. The callback
also reacquires its Sketch iterator after resolution, because Body resolution can
replace the Sketch vector. No placement mathematics, persistence or UI text changed.

`build-targetless-projection-wrap.log` passed. Root acceptance
`assembly-commands-root-1796450603465674300` passed in 66.92 s: opening
931.252/805.075 ms, six coordinate edits 370.951–416.045 ms, Cancel
244.641/256.380 ms. Active Assembly
`assembly-commands-assembly-1796450670470444200` passed in 66.81 s: opening
777.705/686.082 ms, coordinate edits 399.478–467.523 ms, Cancel
263.603/290.366 ms. All twenty measured actions had zero material publications,
GPU uploads, reference-index rebuilds and body calculations, with exact
material/document/camera restoration. The user's ordinary ZC process was also
open during these runs; these are observed timings, not controlled idle-machine
claims. Target picking, native full-input equivalence and complete-scene oracles
are separate follow-up checks, not established by this opening inventory.

### Boolean-created Up To point and feature icons (2026-12-05)

The user's POKUS.prtz was copied read-only from ZE-CAD into
`build/drawing-sheet-20261204/pokus-up-to-20261205/POKUS.prtz` (SHA-256
`c0666f5661caf207c0810bdeb756c8cfe6bcecde0d1885c2e9a464f91336bec8`).
Its third Extrusion selected a native intersection vertex authored by the second
Extrusion's subtraction. Preview succeeded but explicit regeneration reported
`The original extrusion target is unavailable.` The exact Boolean vertex was
present in calculated topology but absent from retained original-source vertices.

`remember_live_boundary` now retains newly owned vertices with their existing
semantic ancestry before capturing the native history delta. The added layer has
only vertices: no faces, edges or parent solid. It does not introduce another
complete body per point or change the file format. Existing incremental solid
snapshots are separate and have not been removed. On request, their retained
size remains an explicit follow-up check.

The native six-case matrix covers forward/reverse, same/cross-Body and Add/Cut,
successive source changes, warm/cold/archive regeneration and missing-reference
rejection. The POKUS copy passed cold regeneration/save/reopen (volume 95975).
`pokus-up-to-gate-root-1796451817628812500` passed actual Properties in 3.33 s:
first/repeated open 198/148 ms, draft updates 24/31 ms, commits 215/109 ms,
Undo/Redo 36/37 ms and save 232 ms, with persisted values and no calculation error.
The user's original file and running application were untouched.

The new Result/side Type/Termination/Swap sides icons use shared palette-aware
resources and preserve existing labels and values. The native extrusion limits,
Assembly curve features, Wrapping and Projection document tests and Feature Type
UI contract all passed (`native-point-and-feature-icon-gates.log`, 116.75 s).
The UI gate includes five languages and light/dark transitions; Czech light/dark
captures were visually inspected. The follow-up `feature-opening-icons.log`
passes real Result, side Type/Termination, Swap sides, Hole/Thread termination
and Direction controls in all five languages and both themes. Actual popup
captures are under `feature-opening-icons`; Czech Light and Russian Dark were
visually inspected. The dependent Feature Type and Drill opening lifecycle
gates passed 2/2 in 33.63 s (`feature-opening-dependent-gui.log`).

Actual Assembly Projection/Wrap target entry exposed an overwritten change
callback: assembly target visibility had replaced preview notification. One
combined callback now preserves both behaviors. The initial new test also kept
an inspection-eye pointer across a table rebuild; the fixture now reacquires it.
The failed run `assembly-commands-root-1796450798491236800` is not acceptance.
Target-entry timings after both corrections remain under investigation.

### Component insertion reference entry and Cancel

The December 5 candidate restores the complete pre-insertion native packet and
its GPU buffers only after ordinary dependency refresh validates the unchanged
owner identity, generation and revision. It rebinds the matching immutable exact
reference preparation to the restored publication. The displaced, large native
reference packet contains no UI objects and is retired in the worker pool;
existing readers keep their own shared ownership. No placement equation,
precision, document format or user-visible text changed.

On the representative ZE0064 Assembly (1,228,282 triangles, RTX PRO 5000,
861 by 742 logical viewport, DPR 1.5), the final serial run measured 406.84 ms
from actual Cancel to the presented frame, one publication and zero GPU uploads.
Its complete independent material, exact-reference/midpoint, camera and history
oracles passed. The six actual reference picks took 99–169 ms without a material
publication, GPU upload or Body calculation. Opening still took 14.44 s and
remains above target (`component-insertion-retirement-final.log`).

The preceding profiled run separated 6.66 ms for native/GPU restoration from
1,233.22 ms for synchronous reference-packet destruction. Moving only that
destruction off the UI thread addresses the measured cost. The unprofiled
retention candidate before this cleanup had taken 3,919.29 ms with the full
geometry oracle (`component-insertion-final.log`); profile timings and full
oracle runs have different memory workloads and are not interchangeable.

A separate actual-GUI variant explicitly recalculates an unsaved source Part
while insertion is pending. Cancel rejects the retained old packet, displays
the independent current-geometry oracle, keeps root history and camera, and
does not save or recalculate the source. It passed in the final build (Cancel
45.99 ms; `component-insertion-source-change-final.log`). The actual component
reference lifecycle gate passed again in 20.99 s after the cleanup change
(`component-reference-retirement-final.log`). Windows-only verification; Linux
has not run. Earlier full five-language catalog validation also passed; this
cleanup introduces no text.

### Purple-handle translation: exact ownership and mixed material

The serial whole-occurrence run `purple-drag-uncontended-final.log` measured
486.86 ms press, 2,587.47 ms first movement, 337.92/370.95 ms later movements,
895.24 ms release, and a 4,678.59 ms complete gesture. Undo/Redo/Undo took
840.87/849.10/835.85 ms. Complete ordinary-scene and analytic-reference-frame
oracles passed, with exact identities and 1e-8 mm coordinate tolerance, without
Body calculations. This supersedes the earlier concurrent-run timing, not its
correctness checks.

The mixed-material extension requires disjoint material owner domains because
ordinary silhouette adjacency keys include those owners. Only topology wires
queried by a material owner participate in that check; standalone datum and
curve wires cannot join unrelated material faces. Ambiguous repeated-source
material retains the ordinary rebuild. Moving triangle/line ranges alone are
uploaded, preserving fixed material buffers. Unused native vertex ownership is
currently known for the last appended occurrence; unsupported layouts retain
the established complete-scene path.

`rigid-translation-gpu-final.log` passed the dependent source-wire GPU contract
and the new translation contract (2/2, 11.37 s). The latter compares 40 actual
frames/native packets/picking grids against independently translated ordinary
input in five display modes, including overlapping independent smooth parts,
repeated offsets and return, exact spline data, stationary standalone wires,
20 retained Undo/Redo frame comparisons and ambiguous-ownership rejection.
Upload counts prove that stationary material was not uploaded again.

Actual native two-Part fixtures passed the purple handle, three movements,
Undo/Redo/Undo and complete ordinary-scene/reference-frame oracles. The distinct
Part case used three incremental uploads; the repeated Part case used none,
as required by the ownership guard (`purple-mixed-independent.log`,
`purple-mixed-repeated.log`). These small fixtures establish correctness, not a
large mixed-Assembly performance claim.

The separate large-scene profile `purple-drag-phases.log` measured 703.60 ms
initial preparation and 1,775.46 ms retained-scene copying. The first coordinate
update took 132.99 ms, GPU writes 22.64 ms and index/bounds invalidation 52.17 ms.
The actual first movement was 2,888.42 ms. Later samples were 420–427 ms. The
measured bottleneck is initial preparation/retention, not repeated solid
calculation. This remains above the first-interaction target; repeated-source
and general mixed-occurrence performance also remain open. No native format,
placement equation or localized UI text changed. Windows verification only.

### Purple-handle translation: compact reversible retention

The December 5 follow-up removes the duplicate full CPU/GPU scene copy at the
first movement. Prepared translation already records every changed double
coordinate and its original value. A small retention token records its serial,
publication and absolute displacement; restoration reapplies the saved absolute
displacement, rather than accumulating inverse deltas. Replacement geometry and
changed owner/source generation invalidate reuse. Screen-sized origin helpers
are rescaled from the current exact source after translation, including after
camera zoom. Ordinary retained-scene ownership and fallback remain available.

The serial large-scene run `purple-drag-retention-final.log` passed complete
ordinary-scene and analytic-reference-frame oracles (1e-8 mm, exact identities),
exact placement/history and zero Body calculations. The same 1,228,282-triangle
scene on the RTX PRO 5000 used an 861 by 742 logical viewport at DPR 1.5.

| Actual interaction | Previous serial run | Compact retention run |
| --- | ---: | ---: |
| Press | 486.86 ms | 423.436 ms |
| First movement | 2,587.47 ms | 1,081.45 ms |
| Second movement | 337.92 ms | 391.608 ms |
| Return movement | 370.95 ms | 390.648 ms |
| Release | 895.24 ms | 981.567 ms |
| Complete gesture | 4,678.59 ms | 3,268.83 ms |
| Undo / Redo / Undo | 840.87 / 849.10 / 835.85 ms | 1,118.99 / 1,123.89 / 1,141.83 ms |

These are individual observed runs, not a statistical guarantee. The reduction
is concentrated in the first movement; coordinate restoration makes Undo/Redo
slower than the earlier full-buffer swap. The measured first-sample phases were
564.539 ms preparation, 0.001 ms retention, 153.270 ms coordinate updates,
21.854 ms GPU writes and 118.642 ms index/bounds work. Three movements produced
three incremental uploads. Continuous movement is still above an interactive
frame budget; general mixed/repeated source layouts remain follow-up work.

`rigid-translation-retention-contracts.log` passed four CTests in 17.79 s:
source-wire GPU, rigid translation GPU, independent-Part GUI and repeated-Part
GUI. The GPU contract additionally covers screen-sized helpers, zoom before
Undo/Redo, a second gesture from a nonzero displacement, and rejection of an old
token after replacement geometry. Five actual GUI history guards passed on the
final build: Cancel, no-motion release, metadata, visibility and camera changes
(`purple-retention-guard-*.log`). Changed closed-Part geometry passed the exact
two-occurrence source-invalidation oracle in
`purple-retention-source-change-local.log`. The earlier similarly named run
without `-local` supplied a larger top-level fixture to that fixed two-occurrence
oracle and failed its count assertion; it is not acceptance evidence. Private
source bytes and timestamps are restored by the verification scope guard.

No native format, placement mathematics or user-visible text changed. Windows
candidate verification only; the candidate is not yet installed as the normal
development executable and Linux has not been run.

### Visible component staging and moving placement references

New normal component insertion now places its ordinary pending native frame to
the left of the existing projected Assembly envelope. The screen-space gap is
at least 24 pixels and grows with the model envelope. The exact owning
occurrence transform converts the presentation choice into local placement;
source orientation and the existing placement solver are unchanged. Display
bounds choose a visible initial position, never a mathematical CAD reference.
The first component of an empty owner and Skeleton insertion stay at Origin.
Fly navigation keeps its existing camera and Origin insertion. Orthographic and
perspective framing is reversible; perspective aims at the separation gap so
depth cannot project the two sets of material onto the same screen region.
Cancel restores the automatic camera change only if the user has not navigated.

`component-staging-matrix-accepted.log` passed twelve actual GUI combinations:
root/rotated nested owner, empty/populated owner, orthographic/perspective/Fly,
initial Cancel and Cancel after explicit user navigation. The root insertion
also passed actual OK, one Undo/Redo transaction and native save/reopen.
`component-staging-source-change.log` passed changed unsaved-source invalidation
with the complete current-material/reference oracle and no source-file write.
Material comparisons use 1e-8 mm and exact reference identities. Camera slots
are exact; the display-ray oracle allows one screen pixel when changing model
extent changes near/far clipping and float inverse projection. The independent
unchanged-volume camera test checks restored rays at 1e-8.

An immutable prepared input now supplies reference labels after preview motion.
The exact native placement solve still runs for every changed reference. A
translation with unchanged material, other occurrence frames and annotation
requirements uses the existing verified rigid translation presentation. Other
changes retain ordinary publication. No format, protected placement equation
or user-visible text changed.

The first serial staged run, `component-staging-large.log`, exposed a cost that
the earlier origin-coincident insertion benchmark did not exercise: a target
reference now really moves the staged component. On the same large ZE0064
fixture, source picks took 160.647/192.606/229.959 ms, but moving target picks
took 7,070.39/6,767.24/7,044.82 ms. Every target took the full-publication fallback
because the old rigid ownership check rejected composite stationary face
owners. Opening took 13,185.5 ms and Cancel 479.305 ms; complete native material,
reference, camera and history oracles passed with zero Body calculations.
Appearance preparation reused its exact same-generation material packet once,
avoiding a second complete scene assembly. These are individual observed runs,
not statistical guarantees or completion of the performance target.

The subsequent ownership proof follows the renderer's actual silhouette keys:
face ownership uses the prefix before the first `|`; participating topological
edges use their complete owner. Stationary composite/unreferenced display faces
are permitted only when those domains cannot connect to moving material.
Unreferenced moving faces, repeated-source domain collisions and cross-domain
topology still reject reuse without changing the packet. No silhouette
connectivity algorithm was changed. The extended GPU contract passed 80
independent ordinary-image/native-packet/picking comparisons across five display
modes, with zoom, retained history, replacement geometry and deliberate
domain collisions. Its unreferenced-display fixture keeps native original
references valid; the first fixture version incorrectly cleared those too and
was rejected by native validation before the rendering check.

`component-staging-corrected-gates.log` passed rigid translation GPU and the full
component Properties GUI contract (2/2, 31.72 s). The changed-source case now
expects one current-material publication instead of the former two: source
refresh invalidates old material, then the unchanged initial preview reuses the
current publication. Current bounds, zero Body calculations and Cancel retaining
the new source are still checked. The earlier dependent-gate run passed the
other six tests: source-wire GPU, independent/repeated component dragging,
origin/camera, Assembly annotation cache and translations.

The next large run identified unnamed moving outline wires sharing the empty
owner with stationary unreferenced display faces. Owner identity alone could
not prove separation. The final candidate retains every opposite-side triangle
segment in only the crossing owner domains, using the ordinary renderer's exact
1e-7 rounding and endpoint ordering. It permits reuse only when no moving wire
or triangle segment coincides with a stationary opposing segment both initially
and at the proposed absolute displacement. An initial coincidence also rejects
reuse: moving away could expose a previously suppressed silhouette candidate.
This changes no reference precision or ordinary connectivity algorithm.

The final GPU gate additionally checks both directions (moving wire/stationary
faces and stationary wire/moving faces), ordinary-image/native-packet equivalence
while separated, entering a coincidence, and leaving an initial coincidence.
Rejected requests preserve the entire packet and image. Source-wire, translation
GPU and actual independent/repeated drag GUI tests passed 4/4 in 22.82 s
(`component-topology-segment-gates.log`).

`component-staging-large-accepted.log` passed the full large-scene insertion
oracle with zero Body calculations. Each moving target used one partial GPU
update and no complete GPU upload. On the same fixture and viewport:

| Actual action | Staged full-publication baseline | Verified segment-proof candidate |
| --- | ---: | ---: |
| First moving target | 7,070.39 ms | 540.974 ms |
| Second moving target | 6,767.24 ms | 248.594 ms |
| Third moving target | 7,044.82 ms | 238.305 ms |
| Cancel | 479.305 ms | 488.235 ms |
| Open insertion | 13,185.5 ms | 12,368.8 ms |

These are individual serial observations. Opening remains unfinished. The
preceding `component-staging-large-segment-proof.log` failed a bitwise coordinate
comparison, not the material-coordinate oracle. A small independent fixture
isolated direct-versus-staged double roundoff. Verification now checks every
reference vertex, edge sample, spline pole, point and axis origin at the same
1e-8 mm tolerance as material; after those independent checks, serialized
identities, analytic supports, topology, normals and metadata must still match
exactly. Only the oracle copy is normalized, never application data. Maximum
reference-coordinate differences were 1.25607e-15 mm in the small fixture and
3.9968e-14 mm in the large accepted run. No arithmetic precision was reduced.
`component-staging-rigid-history.log` additionally passed actual OK, one
Undo/Redo transaction and native reopen after incremental reference previews.
The candidate is not installed yet; Linux verification has not run. Localization
review found no new or changed user-visible text.

### Nested exact-reference reuse across insertion publication

The subsequent serial opening profile (`component-opening-reference-profile.log`)
measured 12,699.7 ms to open insertion, including 519.466 ms for exact root
references and 1,840.088 ms for nested exact references. Ordinary publication
cleared the View's prepared reference snapshot before the existing nested-input
equality proof could inspect it. Independent insertion therefore prepared every
unchanged nested packet again.

The ordinary publication now passes its previous immutable reference snapshot
explicitly into preparation. It still immediately clears the published root
cache and always prepares the new root geometry. Only nested data can be shared,
after comparing root runtime identity, document identity and every nested source
snapshot and internal occurrence frame. The previous packet cannot certify the
new root publication. Annotation separation retains its copy-on-write behavior.
No placement solver, native format or geometry precision changed.

`component-nested-reference-large.log` passed the full large-scene native
material/reference and Cancel oracles, with zero Body calculations. Opening
measured 11,516.1 ms; root reference preparation was 507.443 ms, nested enumeration
2.856 ms and proven nested reuse 0.171 ms. Moving target picks measured
556.402/290.945/261.561 ms, each with one incremental GPU update and no full upload.
Cancel measured 627.048 ms, restoring the retained packet. Maximum reference
coordinate error remained 3.9968e-14 mm with exact serialized identities,
analytic supports and metadata. These are individual observations, not a
statistical speed guarantee; whole-command opening remains unfinished.

The native publication test covers independent insertion, repeated source
instances, Undo/Redo, changed root frames, internal-frame changes with unchanged
source packet identity, replaced source packets, changed source geometry,
reopened runtime identity, removal and immutable retained readers. An additional
annotation oracle republishes a rotated three-level assembly after Part and
Assembly Sketch edits, preserving exact references without duplicate annotation
markers. These annotation/publication checks, full component Properties GUI and
the five-language catalog contract passed 3/3 in 40.39 s
(`component-nested-reference-gates.log`). Actual OK, one Undo/Redo transaction and
native reopen passed (`component-nested-reference-history.log`). Changing an
unsaved source invalidated retention and restored current native geometry on
Cancel (`component-nested-reference-source-change.log`). Candidate installation
and Linux checks remain outstanding.

### Disconnected silhouette prefix during insertion

The next candidate addresses the measured complete silhouette-adjacency rebuild
when an independent component is appended. It proves an exact prefix of vertex
coordinate classes, triangle indices and face runs. Suffix face keys must be
disjoint from every prefix face key, using the ordinary renderer's exact key
definition. Otherwise it keeps the complete rebuild. The previous current,
previous cached or command-retained connectivity can supply the proven prefix.

Connectivity retains all exactly paired triangle sides, including pairs currently
excluded by topological edges. Every upload recomputes topology exclusions,
positions, normals and output ordering from its current packet. Thus a new or
removed topology edge can hide or reveal a prefix silhouette correctly; no old
edge exclusion or geometric coordinates are assumed to remain valid. Only suffix
triangle incidence requires rebuilding. This changes neither authored geometry
nor picking/persistence and introduces no user-visible strings.

`prefix-adjacency-connectivity-accepted.log` passed 55 actual GPU/framebuffer
comparisons against forced complete rebuilding, with zero channel differences.
All 22 original cases retain their exact prior GPU hashes. Added cases cover all
five display modes, moved prefix coordinates, topological exclusion/removal,
face-key collision rejection, rounded-class and triangle changes, command-retained
input and restoration. The first run's new-coordinate assertion expected prefix
reuse while the already cached complete connectivity could be reused; changing
the new face identity isolated the intended prefix path without changing the
renderer. `prefix-adjacency-connectivity.log` is that fixture-development run.

`component-prefix-adjacency-large.log` passed the complete large-scene insertion
material/reference and Cancel oracles. Opening measured 9,890.08 ms, compared
with the preceding nested-reference candidate's 11,516.1 ms. Adjacency preparation
measured 1,269.172 ms; initial Assembly adjacency (without a reusable prefix)
measured 2,779.101 ms and initial loading 34,104.9 ms. Moving reference targets
took 565.748/228.513/254.081 ms and Cancel 425.338 ms, with zero Body calculations,
no complete GPU uploads on the moves and maximum reference coordinate error
3.9968e-14 mm. These individual measurements do not establish a general speedup
or completion of the one-second opening target. The full renderer preserves all
242 pre-change ordered GPU/framebuffer hashes (`prefix-adjacency-full-renderer.log`),
and six normal-bound, annotation, source-wire, rigid-translation and actual
independent/repeated component drag gates passed in 23.15 s
(`prefix-adjacency-dependent-gates.log`). Not installed.

The following extension also accepts a removed suffix and repeated face keys
when no suffix triangle shares any rounded vertex class with the prefix. This
conservative proof excludes every cross-boundary incident side, including
non-manifold triples. Current topology exclusions and positions are still
recomputed. Shared-vertex append/removal rejects reuse. The extended connectivity
suite and all 242 original framebuffer/GPU records pass again
(`prefix-rollback-{connectivity,full-renderer}.log`).

`prefix-rollback-point-feature-large.log` passed actual Point Feature Properties
Cancel/unchanged OK without calculation or document mutation. Initial opening
measured 7,646.74 ms; the existing complete previous-connectivity cache already
qualified in this fixture, so this is not evidence that the new removed-prefix
path speeds up that opening. Fixture insertion and Pattern construction did
exercise extension of 1,228,282 and 1,228,406 cached triangles respectively, with
only 124 appended triangles rebuilt each time. Initial opening after loading
an already authored history remains a distinct measurement. The next candidate
adds a bounded supplemental picking tree for new geometry. Native tests passed
1/1 in 1.35 s, including 1,920 candidate comparisons across twelve append, shrink,
sparse, invalid, clear and rebase transitions. Six dependent GPU, actual drag,
component Properties and translation gates passed in 70.88 s. On ZE0064,
`component-incremental-picking-large.log` retained 1,228,282 display triangles
and 198,737 edges, with supplements of 20 and 23 respectively. The reference
index retained 1,226,182 triangles and 207,094 edges, adding 24 and 28.
Index preparation measured 183.749/159.637 ms (display/reference). Full insertion
opening was 10,237.1 ms, so this run does not establish an end-to-end gain over
the preceding 9,890.08 ms observation. Exact geometry/reference and Cancel
oracles passed; source geometry and normal source refresh remain authoritative.

### Reusing the nested annotation/material split

An unchanged nested reference packet was still copied and split again while
marking the new root publication. Its immutable preparation now retains the six
material-prefix counts established by native annotation separation. Proven
unchanged packets reuse both geometry and that split. Changed source snapshots
or internal frames still rebuild; later annotation edits replace their normal
suffix under the existing copy-on-write rules. There is no persisted change.

`nested-annotation-reuse-native.log` passed, including repeated three-level
annotations, exact native comparison, further edits after republication,
Undo/Redo and retained-reader immutability. `component-nested-annotation-reuse-large.log`
passed the full insertion geometry/reference/Cancel oracle: opening 9,505.02 ms,
moving reference picks 587.657/247.483/288.06 ms, Cancel 573.299 ms. These are
serial observations, not a statistical guarantee; opening remains too slow.
No new user-visible strings. Windows verified; Linux has not been run.

### Coarse face regions before precise picking

The candidate groups consecutive triangles with the same current face and
occurrence identity into invisible conservative boxes, initially capped at 64
triangles per region. A query first finds regions, then checks their original
triangle boxes and runs the unchanged intersection tests in original order.
The display mesh, exact native references, holes, curved faces, candidate
cycling and authored outline highlights are unchanged. Reused spatial trees
never retain old region membership, triangle boxes or reference metadata.
Invalid and view-scaled dynamic tails remain conservative fallbacks.

On ZE0064 the display index contains 84,904 regions for 1,228,282 triangles;
the benchmark reference packet contains 93,031 regions for 1,242,490 triangles.
The exact query returned the same 5,569 ordered candidates over 49 rays, with
1,090 surviving triangle slots, as independent exhaustive picking
(`picking-face-regions-large.log`). Native regression checks include 1,152 new
exact comparisons for holes, curved/repeated faces, overlapping depth and
changed membership, geometry, invalid inputs and dynamic tails. The eight
annotation, localization, source-wire GPU, rigid-translation GPU, viewer,
component Properties and actual independent/repeated drag gates passed in
66.14 s (`face-region-picking-dependent-gates.log`).

Paired serial cache-aware measurements used the same loaded fixture, 49 rays
and three repetitions. They are observations, not universal speedup promises:

| Query/index measurement | Previous triangle BVH | Face regions, limit 64 |
| --- | ---: | ---: |
| Display + reference index build median | 1,032.42 ms | 858.854 ms |
| Cached complete candidate query median | 7.4375 ms | 6.5691 ms |
| Cached complete candidate query p95 | 10.2902 ms | 9.0925 ms |
| Actual View query median | 8.0834 ms | 8.1201 ms |
| Actual View query p95 | 26.4649 ms | 24.0836 ms |

Logs: `picking-cached-triangle-baseline.log` and
`picking-cached-face-regions.log`. Actual View query timings exclude painting;
the median is effectively unchanged in this pair. The earlier approximately
150–175 ms query measurements constructed metadata on every call and must not
be represented as ordinary cached View interaction. Metadata preparation is
reported separately and its timing variation is not attributed to this change.

The user authorized testing substantially coarser regions and subsequently
asked for cache granularity to adapt to geometry size. The verification sweep
compares face limits 64, 256 and unbounded, followed by occurrence limits 256,
4096 and unbounded, on one loaded scene and a fixed exhaustive candidate oracle.
All six targeted native policies and the large-scene oracle passed. Only its
first policy measures the View-owned index; other policies measure private
indices. Face/1 and occurrence/64 were added for smaller-scene comparisons.

| ZE0064 policy | Display regions | Display + reference build median | Cached query median / p95 |
| --- | ---: | ---: | ---: |
| Face, limit 64 | 84,904 | 554.498 ms | 6.2247 / 8.6405 ms |
| Face, limit 256 | 81,399 | 561.184 ms | 6.1828 / 9.0535 ms |
| Whole face | 81,041 | 553.979 ms | 6.0142 / 8.6808 ms |
| Occurrence, limit 256 | 5,233 | 457.490 ms | 5.9618 / 8.6921 ms |
| Occurrence, limit 4096 | 1,011 | 449.450 ms | 6.2099 / 11.8508 ms |
| Whole occurrence | 893 | 427.983 ms | 5.9626 / 13.4531 ms |

`picking-policy-sweep-large.log`: all policies preserve the same 5,569 complete
ordered candidates and 1,090 exact triangle slots over 49 rays. Large unbounded
occurrences reduce index construction further but regress query p95; they are
not selected. Serial ordering and machine state limit statistical conclusions.

Eight-policy sweeps on smaller scenes also passed their fixed exhaustive
oracles. Selected comparisons below show why the large-scene policy is not
applied indiscriminately:

| Scene | Triangles | Face/64 build, query p95 | Occurrence/256 build, query p95 |
| --- | ---: | ---: | ---: |
| Two simple independent components | 40 | 0.0744 / 0.0131 ms | 0.0402 / 0.0160 ms |
| ZE0064 leaf Assembly 4 | 2,297 | 0.7407 / 0.0435 ms | 0.4549 / 0.0857 ms |
| ZE0064 leaf Assembly 11 | 46,160 | 18.1319 / 0.4253 ms | 11.8139 / 0.5918 ms |
| ZE0064 leaf Assembly 14 | 47,360 | 14.5850 / 0.1866 ms | 10.8297 / 0.3368 ms |

Logs: `picking-policy-sweep-{tiny,small-leaf,medium-leaf,larger-leaf}.log`.
The first attempted `small` fixture, Assembly 19, has seven immediate components
but contains almost the entire large nested model; its redundant run was
deliberately stopped. Do not treat it as a failed small-scene correctness test
or a small-scene performance result. Triangle/edge/reference complexity matters
more than immediate component count.

The bounded occurrence/256 candidate passed complete large insertion native
geometry/reference and Cancel checks (`component-occurrence-regions-large.log`):
opening 8,899.7 ms, moving reference targets 580.428/232.352/251.525 ms, Cancel
450.739 ms. Reference error is at most 3.9968e-14 mm; identities, supports and
metadata match exactly. Moves calculate no Body and use one partial GPU upload
each. The remaining multi-second opening cost is not solved by this index.

Current adaptive implementation uses face/64 for smaller scenes and
occurrence/256 above 131,072 triangles on a fresh index. An existing policy is
retained between 65,536 and 262,144 triangles to avoid full repartitioning when
small append/removal operations cross the fresh-index threshold. These are
conservative operating bands between measured workloads, not claimed optimal
thresholds for every model. Exact old/new/fresh candidate comparison tests cover
both directions and clearing. The native viewer gate passed, including 48
comparisons across eight size transitions. The complete default-policy insertion
check now passes on ZE0064 (`build/verification/toyota-step-20261205/component-default-cache-large.log`):
three reference pairs, source orientation and staging separation, exact native
geometry/reference/support/metadata equality (maximum coordinate error
3.9968e-14 mm), zero Body calculations, partial GPU translation updates, and
Cancel restoration with rebound prepared references. No region-policy override
was set. The actual index selected occurrence/256, retaining 5,233 display
regions and appending one. Opening was 7,990.05 ms; target picks were
545.666/223.844/258.201 ms; Cancel was 410.701 ms. This was instrumented with
command profiling (including its GPU-upload digest); do not claim these are
uninstrumented production timings. The complete first Assembly load was
35,326.1 ms. The multi-second preparation remains unresolved.
The subsequent serial run with command/drag profiling and GPU-upload digests
disabled also passed every reference/scene/Cancel oracle
(`component-default-cache-large-unprofiled.log`). Assembly open/first frame took
32,771.1 ms, insertion open 7,146.24 ms, target picks
510.438/227.878/244.803 ms, Cancel 456.659 ms. This is a separate warmed-input
sample, not a new optimization or a paired speedup claim. Heavy acceptance
digests outside the measured actions still run. Do not mix their time into
normal GUI latency.
The follow-up adjacency breakdown also passes the complete insertion oracle
(`component-adjacency-phases-large.log`, open 7,868.49 ms). During insertion,
coordinate-class construction took 127.904 ms, topology segments 273.097 ms,
topology/face signatures 181.787 ms, reuse validation 18.421 ms, candidate
ordering/preparation 195.279 ms and candidate coordinates/normals 376.027 ms.
The phase ending at candidate ordering includes preparation performed before
that lambda; it is not an isolated sort benchmark.

A local owner-interning experiment replaced repeated owner-string hashing with
operation-local integer keys. All 66 connectivity GPU digests and framebuffer
comparisons matched the independent pre-change baseline, including five new
long-owner, distinct-owner, empty-owner and reversed-duplicate topology cases.
Source-wire, rigid-translation and normal-bounds gates passed 3/3 in 17.92 s.
The real large insertion/reference/Cancel oracle also passed, with exact
identities/supports/metadata and maximum coordinate error 3.9968e-14 mm.
However, complete opening remained 7,866.93 ms versus 7,868.49 ms; only candidate
coordinates/normals improved (259.253 versus 376.027 ms). The experiment was
reverted because no complete-operation gain was established. Keep the extra
diagnostic phases and regression cases, without adding the lookup optimization
to the release candidate. Logs: `topology-owner-baseline.log`,
`topology-owner-index.log`, `topology-owner-dependent-gates.log`,
`component-topology-owner-index-large.log` in the Toyota verification directory.
The final reverted build passed (`build-final-adjacency.log`); all 66 GPU/frame
comparisons again match the independent baseline (`topology-final-connectivity.log`).
Source-wire, rigid-translation and normal-bounds gates passed 3/3 in 17.80 s
(`topology-final-dependent-gates.log`). This graphics follow-up adds no
localization strings and has only Windows execution evidence.
No new UI strings, native format or protected placement change in
the picking work. The candidate is not installed; Linux verification has not run.

| Area | Remaining checks |
| --- | --- |
| Activation | First/repeated Part and Assembly activation, repeated instances, Tree expansion, exact material equivalence, no calculation, <=1 s |
| References | Root/active Part/active Assembly; field entry, first hover, cycling, click, replacement, inspection, clear, Cancel; source invalidation |
| Commands | Inventory all applicable command paths; open, preview, Cancel and unchanged OK; no unnecessary transaction or calculation |
| Sketch View selection | Hover/click/whole-profile highlight, owning Tree row, double-click dimensions, unchanged revision in all three contexts |
| Sketch edits | Applicable repeated dimension edits and dragging, locked/reference states, native/external supports, Undo/Redo and native reopen |
| Sheet drawing | Part and repeated Assembly sources, actual Show/Erase UI and complete mandatory branch gates passed |
| Localization/platforms | Five-language catalogue/UI validation passed, including the revised CLI description; targeted Windows gates above passed. Linux verification has not run. |

The sheet reproduction is under `build/drawing-sheet-20261204/` and contains
independent folded/flat Parts, a Drawing, raster output and DXF. It confirms the
four solid internal edges of the original rectangular Flat in the flat Drawing.

## Shared command-window layout audit, 2026-12-05

The user approved default-collapsed numeric placement and automatic content
height, then requested its disclosure button in the existing Rotation/Origin
action row. Coordinates, absolute rotation and correction retain their original
editors and callbacks. Merely toggling visibility must not change authored
values, calculate a preview, alter reference-entry state or commit a transaction.
View dimension entry must remain available while the numeric panel is collapsed.

The source inventory follows inheritance through 90 dialog classes using
`PropertiesSubWindow`, including indirect descendants of `SweepPlacementDialog`.
It covers modeling, construction, sheets, mechanical features, component
placement, drawings, symbols, CAM, FEM, file management and settings. The private
inventories are `command-dialog-inventory.json` and
`command-dialog-inheritance.json` under `build/drawing-sheet-20261204`.
This source review is distinct from exhaustive GUI execution of every command.

The shared implementation retains three existing layout policies:

| Layout | Height behavior |
| --- | --- |
| Ordinary form | Natural current content height, including wrapped labels and errors; grow and shrink after content changes |
| Lower editable tables/lists | Preserve the useful initial viewport and manual growth; fixed row heights, stable upper controls |
| Inner parameter viewport | Preserve command-owned Feature/Sheet Profile fitting and scrolling; recalculate it after numeric disclosure |

All windows remain bounded by the owning application; scrolling is available
when the content cannot fit. Manual resizing is preserved while the natural
content height is unchanged. The shared fitter temporarily removes an obsolete
vertical scrollbar before sizing, preventing its reduced width from adding a
wrapped line that unnecessarily keeps the scrollbar visible.

`dialog-height-expanded-matrix.log` passed 720 combinations (48 form variants,
five languages, three available window sizes) and localization: 2/2 gates,
144.59 s. Cases include repeated disclosure, table growth, wrapped submission
errors, component Properties, Body measurement and Sketch/Drawing dimensions.
The final action-row adjustment and narrow collapsed-editor visibility fix
pass the full UI contract (40.99 s), followed by all 720 layout cases and the
translation gate (155.69 s). Logs are `numeric-placement-ui-contract-final.log`
and `numeric-placement-layout-localization-final.log`. Five-language actual
dialog captures and widget bounds are in `numeric-placement-row-capture/`.
The wider UI gate originally identified a real collapsed-editor View-dimension
regression; the fix retains disabled/read-only and command-hidden field guards.
Do not treat the earlier failing `dialog-height-ui-behavior.log` as acceptance.
The application-dependent run passed ten gates and exposed the same numeric
visibility guard in FEM, plus a stale dark-logo color assertion. The FEM, CAM
and Render editors now use the same presentation-aware guard; the logo test
matches its supplied SVG (#00C8EE). No branding asset was changed.

The user's final Component-specific adjustment moves both Numeric placement
and Default Origin below the reference table. Its 15 language/window layout
cases, translations and Component/CAM/FEM/Render/compact-window application
gates pass: `component-controls-below-references-final.log`, 7/7, 229.85 s.
The earlier broader run also passed inline units, surface placement, Origin
dragging, symbols, Drawing properties/view controls/balloons and settings.
No native format or placement equation changed. Linux GUI verification has
not run. Nothing is published or installed.

## Complex Toyota STEP follow-up, 2026-12-05

The user explicitly requested a current-system check using the large Toyota
STEP. The protected source was copied to
`build/verification/toyota-step-20261205/G92K1.stp`; its 175,494,212 bytes match
SHA-256 `B6C52C167676BC282B9A6A5D0FF11F6FCEF98DEF0BE72850C65A7992B1077411`.
All native outputs and GUI edits use that isolated verification directory.
Copying and hashing warmed the source: these are not cold-disk measurements.

The serial backend run (`import-current.log`) completed with full physical
analysis, 205,818 vertices, 284,803 triangles and 17,216 original edges:

| Stage | Elapsed time |
| --- | ---: |
| STEP read | 4,753 ms |
| OCCT transfer | 10,419 ms |
| Exact topology and native archive capture | 22,634 ms |
| Display meshing within calculation | 1,971 ms |
| Volume and inertia within calculation | 368,735 ms |
| Complete import | 459,138 ms |
| Native save | 178,666 ms |

The 355,868,032-byte native output contains approximately 143 MB of imported
history definition and 209 MB of encoded calculated cache. The numbers above
do not establish a speedup over earlier Toyota evidence. They show that display
tessellation alone cannot address exact-analysis and native-I/O costs. A sample
during Save observed 18,297,769,984 bytes peak working set; the final peak was
not captured in this run.

The new optional imported-cut GUI probe first passed both generated rotated-Body
checks (`small-drawn-cut-gates-v3.log`, 2/2, 9.44 s). Historical October assertions
were updated to the November-approved one-plane Body-Origin projection; the
probe independently checks its equation and explicitly edits a 2.5 mm reference
offset instead of assuming the first click creates a nonzero dimension.

The first real Toyota GUI run opened the native document in 25,242 ms, opened
Feature Properties in 476.974/404.954 ms and confirmed the selected planar face
in 1,336.38 ms. It then failed the displayed placement-dimension comparison after
a reference-offset edit. This is not a passed cut result. Detailed value/witness
diagnostics are recorded below. Candidate hunting and GPU-upload verification are
instrumentation and are not an ordinary mouse-interaction benchmark.

Native I/O investigation is separate. The backend now accepts
`--native-save-performance INPUT OUTPUT` to measure a load and a fresh save
without recalculating the STEP; an existing output is rejected. Compare complete
before/after output bytes when removing unnecessary serialization copies.
An initial direct-assignment experiment was discarded: the bundled nlohmann
3.12.0 already moves initializer-list temporaries, and the changed ordering
did not reduce peak memory or save time. Its output remained byte-identical.
The current candidate reuses an already encoded complete Body packet within
one write. The history fingerprint is only a lookup hint; every field is
compared against the expanded existing DAG before reuse. No persisted schema
changes. The six native/cache/transaction/save/small-cut gates pass in
`native-reuse-functional-gates.log`; the ordinary STEP model gate also passes
in `native-reuse-step-contract.log`. New negative checks cover different
geometry and branch metadata under the same history fingerprint, signed zero,
invalid UTF-8, reserved keys and a reused packet exceeding the nesting limit.

The serial load/save baseline (`native-save-baseline.log`) loaded in 19,926 ms
and saved in 176,736 ms: serialization 19,358 ms, cache packing 155,296 ms,
including writer traversal 146,716 ms, compression 3,127 ms, and disk write
607 ms. A process sample observed peak working set 20,890,685,440 bytes. The
machine had about 128 GiB physical memory with about 86 GiB available during
the run; this was not a low-memory swapping experiment. The saved file is
byte-identical to the imported native source, SHA-256
`70F11F7E02F9A9C352F7DF6F449CFA0523A50E7AEB0439B0303F832E4AF22151`.

The serial Body-packet reuse sample (`native-save-reuse.log`) saved in
172,620 ms, with 150,732 ms cache packing. One complete-packet reuse removed
223,725 block encodings (920,596 to 696,871); comparing that packet took
3,343 ms. Peak working set remained about 20.89 GB. The complete file hash
above still matches. This single pair shows only a small elapsed-time difference,
not a substantial user-visible speedup; native serialization/packing remains
unresolved. Do not claim that triangle simplification fixed this I/O bottleneck.

The detailed Toyota dimension diagnostic found a 4.86555e-7 mm Y difference,
exactly the Y component of the newly requested 2.5 mm normal offset. The probe
had compared pending numeric solver inputs with resolved preview coordinates.
Its candidate correction predicts the solution from the input before editing
using the independent signed plane projection equation, including the authored
face's reversed side (the next Toyota run exposed that omitted sign). The
original 1e-7 mm comparison tolerance remains. No placement solver/presentation
code is changed. The revised small drawn-wire and cut gates pass. The complete
large-fixture run passed with exit 0 in `toyota-gui-cut-oriented-plane.log`.

That run has now passed the placement/offset checks and committed the actual
drawn cut on its first OK. Native open took 26,881.3 ms, Feature openings
468.292/386.183 ms, face confirmation 1,266.23 ms and complete cut OK 38,540.2 ms.
Within OK, the Boolean took 4.229697 s; final packet preparation took 26.611941 s,
including exact edge packets 17.344948 s, native BRep persistence 5.902587 s and
display meshing 2.001695 s. Do not report the Boolean time as complete operation
latency. First Save completed exact volume/inertia integration in 422.644325 s,
then native serialization/save in 322,914.605 ms; the complete console Save took
757,357 ms. This remains a serious bottleneck. Observed peak working set was
31,883,472,896 bytes. Undo took 1,875.45 ms and Redo 1,561.46 ms; their subsequent
saves reused current calculated data and took 5,639.64/7,421.1 ms. GUI reopen
took 76,571.6 ms. Definitions, exact references and full calculated geometry
after Redo passed; volume decreased from 1.94486e6 to 1.94483e6. The final
analysis inspection reused the first Save's current analysis, rather than
integrating again. Original STEP SHA-256 was rechecked unchanged afterward.
The private `toyota-cut.png` was visually inspected. Candidate hunting and
complete JSON digest comparisons are instrumentation outside ordinary action
timings. No user source documents were changed.

A second bounded writer optimization reuses nlohmann's serializer and scratch
output within one Writer when measuring scalar text length. Previously every
numeric leaf constructed its own serializer, indentation buffer and locale
state. The exact serializer/options and file format remain unchanged. The
extended cache test compares the independent previous writer's complete bytes
and pooling thresholds with special/extreme values and 4,096 seeded double bit
patterns. That gate and six dependent native/STEP/save/transaction/small-GUI
gates pass (`leaf-serializer-cache-contract.log` and
`leaf-serializer-dependent-contracts.log`). The cache gate ran during compilation,
so its duration is functional evidence only.

Serial Toyota save (`native-save-leaf-serializer.log`) took 133,469 ms: document
serialization 18,833 ms, writer traversal 104,314 ms, cache packing 112,456 ms,
compression 3,176 ms, disk write 702 ms. Load took 20,296 ms. The 355,868,032-byte
result retains the complete SHA-256 above. Observed peak working set remained
20,886,261,760 bytes. The single warmed-input pair is about 24.5% faster than the
176,736 ms baseline; memory and the remaining multi-minute save are unresolved.

A follow-up owned-JSON destruction experiment passed the cache contract and
produced the same complete file hash, but was reverted. Explicitly clearing
duplicate Body descendants before their containers did not improve the complete
save: 136,892 ms, peak 20,886,376,448 bytes (`native-save-owned-release.log`).
Keep the simpler library destruction path; the retained optimization is the
Body equality reuse and scalar serializer described above. No new UI text or
localization keys, geometry equations or persisted formats changed in these
writer optimizations. Linux execution remains unverified.
