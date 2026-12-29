# Fillet and Chamfer commands

## Crossing an existing ZIMA transition

A ZIMA variable fillet or chamfer can follow one open tangent path from
a straight edge across the end of a native G2, G3 or G4 outer blend and
onto the next straight edge. The cap must be perpendicular to the extrusion,
with an orthogonal turn in the cap. The transition must be the full symmetric
polynomial. This excludes general freeform corners, branching paths and
individually trimmed ends. The new fillet has circular cross sections with
a radius varying linearly in accumulated arc length. The previous blend
sets the path. The new fillet uses its own circular section law.

The kernel checks the two rows of extrusion poles and the exact boundary
curve against the polynomial law. It integrates speed by 16-point Gauss
quadrature over eight panels. It fits the rail offsets on twelve degree-12
polynomial spans joined with C1 continuity and checks 385 stations against
the analytic section with a maximum accepted residual of 1e-8 mm or 5% of
the input tolerance, whichever is smaller. This numerical test bounds
the residual only at sampled stations. Sections use rational circular arcs or straight lines.
The cap offset must stay below the minimum radius of curvature. The cut
must pass solid validity, edge incidence and complete support checks.

The command test uses an extruded 100 × 80 × 50 mm rectangle with a
12 mm midpoint radius. For each of G2 through G4 it checks 5 to 1 mm
in both directions, a 2 mm equal chamfer, and both reference choices
for 2 × 3 mm and 2 mm at 30 degrees. Integral removal volumes, Undo/Redo,
native persistence and cold regeneration are checked for all 21 cases.

The first stage exposed an operation's actual calculated input and tangent routes
through two read-only queries. Creation/editing followed in the later sections.

```json
{"command":"edge_treatment.edges","arguments":{}}
{"command":"edge_treatment.edges","arguments":{"container":"FILLET-ID","owner":"SOURCE-ID"}}
{"command":"edge_treatment.route","arguments":{"seed":{"owner":"SOURCE-ID","key":"EDGE-KEY"},"container":"FILLET-ID"}}
```

Without `container`, input is the active Body at its history cursor. With it, input
is the body before that Fillet/Chamfer, including edges removed by the operation.
Optional `document` identifies an open Part without requiring activation. Coordinates
are mm in `coordinate_system` (`body` or `document`); `body` identifies the exact
Body frame. This is not automatically the displayed top-level Assembly frame.

## Open sheets

For two planar faces that share a straight edge in one sewn shell, use
**Fillet → ZIMA → Constant** and select that edge. The two faces must
cover the entire contact rails. The new sheet keeps two trimmed support
faces and one circular G1 transition. A free edge, a gap between faces or
a radius extending past the available support does not define this case.
For disconnected patches, first construct the required surface and sew the
matching boundaries. The solid treatment and the OCCT method retain their
own construction paths.

For edge length L, included angle a between the inward directions and
radius R, each rail lies at distance R cot(a/2) from the edge. The area
removed from each plane is L R cot(a/2). The area added is L R (π − a)
with a measured in radians. A sheet has zero volume. On a Part with both
solid and sheet geometry, the solid retains its mass and classification.
Only the existing edge, radius and method are stored in the Part.

## Smooth contact on both faces

For a single straight edge between two planes on a solid or a sewn pair
of planar faces, with no explicit end treatments, choose **Surface
blend G2**, **G3** or **G4** under **Type** in Fillet. The command uses
ZIMA for these options. Enter the **midpoint radius** of the transverse
section. Inspect the wire on both faces before accepting. A higher order
can require more room on each face even when the midpoint radius stays
the same. Use **View → Zebra stripes** to inspect reflections.

The center of curvature belongs to the middle of the section. The strip
has zero normal curvature at both contact rails. For contact order p,
the section is a Bézier curve of degree 2p. At the middle the curvature
is k(p) cos(a/2) / (s sin²(a/2)), where s is the setback and a is the
included angle. The factors k(2), k(3) and k(4) are 1.5, 1.875 and
2.1875. At 90° and R5 the setbacks are approximately 10.607 mm,
13.258 mm and 15.468 mm respectively. Compare 5 mm for the circular
G1 option. The derivation is in [Surface continuity](SURFACE_CONTINUITY.md).

The native Fillet mode and command argument use `blend_g2`, `blend_g3` or
`blend_g4`. The usual `radius_mm` is the midpoint radius. Specify
`calculation_method` as `zima`. Changing contact order invalidates the
calculation fingerprint. The modes `constant` and `linear` retain their
stored meaning. An older reader that lacks the new modes cannot rebuild
such a feature.

## Variable radius on one ZIMA path

Select **ZIMA** and **Variable R1 → R2**. Use one open outer path on
perpendicular walls. Straight segments may meet tangentially through a
circular turn on a convex cylindrical wall. Keep the same planar side
through the turn and leave the ends free of explicit treatments. Choose
the starting end and use **Reverse** to exchange R1 and R2. The command
rejects branches, closed contours, interrupted contacts and a radius that
reaches the axis of the cylinder.

ZIMA varies the normal-section radius linearly in the accumulated length
of the input edges. Each section is a rational quadratic with its control
point at the original edge. A turn uses the analytic arc length and a
bounded polynomial expansion of the rotating frame. Both contact rails
must survive the cut on their source supports. The profiles are tangent
to the walls. At a curvature jump from a line to a circle, the variable
sweep can have a change in tangent plane inside the strip. This mode does
not certify G1 across those junctions. The OCCT rolling-ball method and
existing automatic linear definitions retain their separate construction.

## Edges

`edge_treatment.edges` supports `owner`, `offset` (0–100000000) and `limit`
(1–5000, default 500). It returns `items`, `total`, `offset`, `limit`, `has_more`,
document/container/Body context and revision. Items contain original `owner`, `key`,
empty `instance_path`, `ambiguous`, and `segments`. Each segment reports display-point
count, saved `length_mm` (or `null`), parametric-seam flag and endpoints with their
own identities and `position_mm`. This reads saved data without geometry calculation.

Several segments sharing one identity form one selectable curve only when saved
vertex references prove one connected, unbranched chain. Disconnected, branching,
incomplete or inconsistent groups remain ambiguous; proximity never joins IDs.
Segments are never named by runtime order. Listing describes input geometry;
explicit operation calculation checks whether a treatment is geometrically feasible.
See the [connected-curve correction and finite checks](verification/20261022-connected-fillet-curves.md).

## Tangent routes

`edge_treatment.route` requires `seed` with string `owner`, `key`, optional empty
`instance_path`. It rejects OCCT edge numbers, `geometry_index` and angular
thresholds. Result includes `edges`, free `endpoints`, `endpoints_complete`, `closed`
and the same context as listing. Free ends have stable identities/positions. When
saved endpoint references are incomplete
(for example, standalone circles), the route is a valid edge but
`endpoints_complete:false`, empty `endpoints`, `closed:null`. The query never guesses
closure from point proximity. Otherwise `closed` is a boolean from saved connectivity.

GUI/query share `kernel::tangent_edge_route` over saved viewer data. Only identical
original points connect edges; spatial proximity is insufficient. Continuation uses
the exact native curve derivatives, not display chords or an authored angle
threshold. A real corner remains a route boundary however small its angle. Routes
may cross source containers within one occurrence. A T-junction or any other vertex
with more than two incident edges always stops traversal. A direction returning to
the same side of a point is not tangent continuation.

Symmetric/two-sided Features keep both authored half-edge identities. Their
shared operational junction uses the existing Boolean ancestry, so the route
crosses the profile plane and reports the two exterior ends. Variable Fillet
attaches R1/R2 to those complete-contour ends, including after reversal. Existing
files with incomplete endpoint caches need explicit Regenerate; read-only queries
do not silently calculate them. See the [finite endpoint and radius-law matrix](verification/20261022-symmetric-feature-endpoints.md).

GUI supplies image scale only to verify that the exact curve endpoint belongs to the
selected display edge; camera-free CLI uses 0.000001 mm. This tolerance never decides
tangency or joins distinct point IDs. Missing/ambiguous sources and edges without an
exact tangent are not extended automatically; incomplete endpoint references are
reported. GUI route restoration explicitly passes no valid selected-edge index, so
even the first array edge cannot bypass ambiguity checks.

## Query verification

Data-traversal tests cover branching, reversal, circular routes, different owners,
repeated occurrences, ambiguous/empty sources. Model queries check actual box edges/
ends, cylinder circles, rollback before Fillet, multiple Bodies, history cursors,
pagination and unchanged revision/cache. Real CLI/GUI console scenarios are included.
Native format/templates are unchanged; reads use no OCCT, regeneration or sidecars.

Initial targeted run passed **1/2**: traversal passed, while the model test incorrectly
expected two saved endpoints for a standalone circle. After verifying the data contract,
queries return that case without invented endpoints, with `endpoints_complete:false`
and `closed:null`. Targeted suites then passed **2/2** (0.16 s),
`build/edge-query-circular-build.log`, `build/edge-query-circular-tests.log`.
An actual-viewer regression distinguishes explicit selected edges from ambiguous
programmatic restoration. Geometry/native storage are unchanged.

Both programs/test targets built. Related suites passed **10/11** (74.43 s); the new
GUI test sent `null` instead of an empty object. Correcting the request made the
complete GUI scenario pass **1/1** (45.78 s). Production queries, CLI process, viewer,
model, history and translations passed initially. Logs:
`build/edge-query-related-tests.log`, `build/edge-query-final-build.log`,
`build/edge-query-gui-tests.log`.

## Fillet/Chamfer creation and editing

`fillet.create/get/set` and `chamfer.create/get/set` use
`workspace::commit_edge_treatment`, shared with GUI creation/Properties. Catalog
at this milestone: 195 commands. Earlier results above concern queries only.

```json
{"command":"fillet.create","arguments":{"calculation_method":"zima","radius_mm":2,"routes":[{"edges":[{"owner":"SOURCE-ID","key":"EDGE-KEY"}],"first_face":null,"last_face":{"owner":"FACE-OWNER","key":"FACE-KEY"}}]}}
{"command":"fillet.set","arguments":{"container":"FILLET-ID","calculation_method":"zima","mode":"linear","radius_mm":2,"radius_end_mm":5,"routes":[{"edges":[{"owner":"SOURCE-ID","key":"EDGE-KEY"}],"start":{"owner":"POINT-OWNER","key":"R1-POINT-KEY"},"first_face":null,"last_face":null}]}}
{"command":"chamfer.create","arguments":{"calculation_method":"occt","mode":"two_distances","distance_a_mm":2,"distance_b_mm":5,"flip":false,"routes":[{"edges":[{"owner":"SOURCE-ID","key":"EDGE-KEY"}],"first_face":null,"last_face":null}]}}
```

- Fillet accepts `constant` and `linear`. The first radius is `radius_mm` and
  the second is `radius_end_mm`. Use `reverse` to swap endpoint assignments.
  For two sewn planar faces or planar walls of a solid, `blend_g2`,
  `blend_g3` and `blend_g4` use the
  [midpoint radius](#smooth-contact-on-both-faces).
- Chamfer `mode`: `equal_distance`, `two_distances`, `distance_angle`.
  `distance_a_mm`/`distance_b_mm` are A/B, `angle_degrees` the angle. `flip` selects
  the other support face using existing stable original-face identity ordering.
- Dimensions match Properties ranges: 0.001–1000000 mm, angle 0.1–89.9 degrees.
  Arguments are JSON numbers in mm regardless of display units; defaults 1 mm/45°.
- `calculation_method` is `zima` or `occt`. Explicit ZIMA Fillet reports unsupported
  geometry without switching to an OCCT fillet. OCCT rejects nonempty end-face fields. The former command value
  `automatic` and the former strict experimental ZIMA mode are no longer
  exposed; legacy persisted values still load without changing the native
  document format.
- `routes` completely replaces 1–10000 nonempty routes, at most 10000 edges total.
  Each has `edges`, optional `start`, and optional `first_face`/`last_face`
  references (or `null`). An end face must be local, planar and contain the exact
  corresponding endpoint of the open route. References contain string `owner`,
  `key`, optional empty `instance_path`. Each edge may be selected once.
- Variable Fillet requires an explicit original R1 endpoint for every connected
  open route. CLI never guesses direction; retrieve ends through queries. Closed
  circles without two endpoints permit constant Fillet.
- Optional `name` and active-document `document`. `.get` can read another open Part.
  Mutations require the active owning Body and cannot edit derived copies.

`.get` returns container/feature/Body IDs, parameters, calculation method, original
routes, saved starts, both end-face slots, `value_locks` and revision.
`.create/.set` add `changed`. Identical patches do not recalculate. GUI lock keys
are shared: `primary`, `secondary`, `treatment_angle`.
Missing/ambiguous edges, wrong R1, foreign-Body edges and invalid dimensions leave
no partial mutation. Kernel checks feasibility at explicit commit.

GUI preview preserves saved R1 despite edge reordering. Splitting routes after member
removal uses the original shared rule, moved into
`document/edge_treatment_selection.hpp`: original points define ends/direction.
General container placement is unaffected.

The first model test assumed an incorrect variable-Fillet volume formula: integrating
planar quarter-circles along Z is not generally valid. It now checks actual endpoint
radii, volume bounded by analytical constant-R1/R2 cases, and reversal volume symmetry
on a symmetric box. A later run found missing dimensions in a helper-box test request;
that request was completed. Production geometry was not changed for these assumptions.

Targeted model tests then passed **1/1** (0.66 s), including actual circular cylinder-
Fillet volume. Both programs built; related suites passed **12/12** (82.26 s),
`build/edge-treatment-related-tests.log`. GUI covers both feature types, OK/Cancel,
native results and saved R1 opposite the viewer's default ordering.

Final review retained dependency refresh for tree edits: shared commit calls existing
`calculate_part_with_resolved_references`, preserving geometry and dependent sketches/
references. The general placement solver is unchanged. Extra GUI coverage removes
the first of two routes, checks the remaining start and rejects empty Fillet. A full
101-test run followed.

That run passed **100/101** (471.33 s). The new two-route GUI case exposed an R1 bug:
expanding one original edge into multiple runtime uses shifted an index into the
original endpoint list and could read out of bounds. An independent four-route model
test reproduced rejection.

The fix carries saved R1 with each runtime occurrence of its original edge. Original
ZIMA references still define identity. A Fillet calculation-fingerprint version
invalidates old derived results without changing document structure or empty templates.
Regression measures all eight endpoint radii, direction reversal, route reordering
and native-file recalculation. The fix passed **1/1** (1.66 s). Both programs/all tests
rebuilt; full regression passed **101/101** (470.10 s), including real CLI, GUI
OK/Cancel, multiple opposite-R1 routes, tree edge/route removal and translations.
Logs: `build/fillet-multiple-routes-fixed-tests.log`,
`build/fillet-multiple-routes-all-build.log`,
`build/fillet-multiple-routes-full-tests.log`.

## Removing members or routes

`edge_treatment.remove` is shared by tree/CLI for Fillet and Chamfer. It requires
`container` and nonnegative integer `route`: a zero-based position in saved user
`routes` returned by `.get`, not an OCCT edge index. Optional `edge` is the exact
original member reference; omission removes the whole route. Optional `document`
checks active Part identity.

```json
{"command":"edge_treatment.remove","arguments":{"container":"FEATURE-ID","route":0,"edge":{"owner":"SOURCE-ID","key":"EDGE-KEY"}}}
{"command":"edge_treatment.remove","arguments":{"container":"FEATURE-ID","route":1}}
```

Remaining groups use the same original-endpoint splitting as Properties. Variable-R1
starts are preserved or selected on split routes by original topology direction.
Calculation rechecks feasibility; impossible partial edits do not commit. OCCT's
automatic continuation along tangent edges is unchanged.

If no route remains, the entire container is removed with the same history command
as the tree. Result contains `changed`, `removed`, `revision`, `calculation_errors`;
surviving features also return `.get` details. Every operation, including removing
the last route, has one Undo step. No invalid empty container is created.

As with `history.delete`, deleting the feature may leave downstream missing references.
Then result reports `ok:false`, code `calculation_errors`, and simultaneously
**`data.changed:true`, `data.removed:true`**: deletion occurred and is undoable.
Clients must not treat this as an unchanged document. Invalid arguments, foreign
references and inactive Bodies instead leave the document unchanged.

Model tests passed **1/1** (2.16 s), `build/edge-remove-model-tests.log`: exact volumes
for both types, member/route removal, R1, argument errors, ownership, native save,
last route, actual downstream Fillet and Undo/Redo. Both programs/tests built; related
suites passed **38/38** (250.10 s), including original tree member/route/last-route
cases for both types and real CLI/GUI console scenarios. Translations passed separately
**1/1** (1.43 s). Logs: `build/edge-remove-all-build.log`,
`build/edge-remove-related-tests.log`, `build/edge-remove-translations-tests.log`.
Catalog: **196 commands**; formats/templates unchanged.

## ZIMA nodes and direct edge items (2026-11-07)

Fillet and Chamfer Properties now expose exactly two calculation engines,
**ZIMA** and **OCCT**. Every selected authored segment is one top-level item
with its own remove control. Calculation routes remain internal ordering data;
they are no longer shown as expandable branches. Manual end-face columns and
route-level restore/remove controls are not presented. Clicking an already
selected segment in the View removes that exact logical item. Current split
descendants remain inspection data for the stable authored item instead of
becoming duplicate rows.

The View publishes the complete analytical treatment preview together with every
unique source node of each connected selected path as azure node markers. This display
does not calculate the result Body or create a transaction. The same stable
authored edge identities are retained when an upstream feature changes; current
Boolean descendants are resolved during explicit regeneration.

Properties numbers every distinct source node in traversal order. The first
connected path uses `1.1`, `1.2`, `1.3`, and so on; the next disconnected path
starts at `2.1`. A closed loop uses its first node as the closing node and shows
that node only once as `1.1`. Display samples inside a curve and generated
Fillet/Chamfer contacts are not source nodes and receive no number. The labels
are view-only data, not a second Properties table or persisted model data, and
are cleared by OK, Cancel and dialog close. Final treatment contacts remain
separate, unlabelled verification data used to prove that each preview rail is
properly trimmed. Open, disconnected and closed-loop coverage verifies both
concepts without conflating them; ordinary and symmetric Fillet/Chamfer GUI
contracts verify creation, display and cleanup. Numeric identifiers require no
localization catalog entries.

The exact ZIMA builders now accept symmetric constant-radius Fillet and A x A
Chamfer at deterministic inner and outer two- and three-branch nodes. Ordinary
two-branch corners are completed by their signed swept bands. Orthogonal
three-branch Chamfer adds the exact tetrahedral connector of volume `A^3/12`;
the Fillet counterpart adds the exact radius cube outside the trihedral sphere.
A staggered two-box shoulder is classified from the material octants and uses
an oblique Chamfer pyramid of volume `A^3/3`, or the corresponding Fillet cube
minus both perpendicular rolling cylinders. Connectors are applied after the
segment bands as signed CUT/FUSE operations, so authored selection order cannot
change the result.

Asymmetric Chamfer (`A x B` and `A + angle`) is intentionally limited to one
connected, unbranched open route. The route may contain multiple straight
segments and may turn across adjacent support faces. The first segment authors
the A-side; subsequent segments transport the same A/B support roles through
the connected route. Reversing member order therefore preserves the calculated
shape. Multiple routes, disconnected members, branches and ambiguous support
continuations are rejected before calculation without changing the document.
Unsupported or ambiguous node configurations stay outside the exact ZIMA
boundary and therefore use the ordinary OCCT fallback when the user selected
ZIMA.

Direct builder regressions compare volume, area, validity and source-face
ancestry against OCCT for outer and inner two-/three-branch nodes in both edge
orders. Fixtures include two staggered boxes, a blind box-minus-box pocket, a
through notch and a side-reaching pocket. Command-level verification covers
native save/reopen, a cold kernel calculation, upstream source resizing,
Undo/Redo and unchanged stable treatment definitions. On the Windows Release
build, the complete direct Fillet fixture set ran in 1.27 seconds and the
complete direct Chamfer set in 0.84 seconds; each set contains many operations,
while the individual representative treatment remains below the one-second
interaction target. No native format, start template or factory asset changed.

## Route boundaries, authored wire and edit rollback (2026-11-08)

Automatic tangent traversal now preserves the material-side pair at every
continuation. Curve tangency and an equal opening angle are insufficient when a
Boolean vertex turns the same 90-degree wedge onto another pair of faces. Both
unordered inward side directions must continue within the existing numerical
tolerance. This stops selection at the visible material break while retaining
true line/arc and split-edge continuation. Missing exact side metadata retains
the previous conservative traversal behavior. A current edge generated by an
earlier Fillet or Chamfer is not a boundary by identity alone. Automatic
selection follows it only when its exact endpoint tangent continues forward and
its material-side pair remains compatible. It stops on a tangent curve which
returns along the incoming side, on a real corner, on a changed material pair or
at an ambiguous branch.

That selection boundary is distinct from calculation at an explicitly authored
route junction. An additive Fillet on a standalone current straight edge stops
exactly where it reaches an unselected earlier Fillet arc; it never extends to a
remote face. If the user explicitly selects both that straight edge and its
tangent current arc, the two persisted items are joined into one continuous
rolling path. The shared tangent vertex is then internal to one tool rather than
being trimmed as two route ends. A standalone subtractive Fillet may pass an
earlier arc and terminate on its next planar cap only when a material probe shows
that the removal wedge continues through the arc. Otherwise that arc remains the
exact terminal. This decision uses current Body geometry only.

Automatic traversal boundaries are finalized before a route is persisted.
Preview and calculation therefore consume every persisted current-Body member
without a later semantic filter. In particular, a three-member route containing
a source edge, an intermediate `fillet:edge:from:` or `chamfer:edge:from:` arc
and a Boolean split descendant keeps all three members. The Properties list,
azure route wire and calculated treatment cannot silently disagree by dropping
the intermediate treatment arc.

Ordinary Fillet and Chamfer selection reconstructs its authored azure wire from
every persisted route against the already calculated Body immediately before
the treatment. It no longer relies on later Boolean result fragments, which may
retain only one contribution or split an authored edge. The displayed shape is
the same analytical cage used by creation and Properties: two longitudinal
boundary rails closed by a Fillet arc or Chamfer line at each route end. The
source/control edge is not presented as the treatment shape. The presentation
path is read-only, fills no faces, extracts no calculated result edges and
invokes no OCCT calculation. Opening Properties uses that same history boundary
as its rollback input; Cancel restores the full history without changing the
document revision.

Deleting an earlier Fillet or Chamfer initially retains a later dependent
treatment as a broken authored definition and never binds it to a merely similar
edge. When that treatment is presented or committed, its pending definition
automatically omits missing members, empty routes and their stale explicit
ends. Exact descendants, counterparts and unique reconnections survive; spatial
proximity is not a repair rule. Remaining valid routes are recalculated, so a
missing edge does not block an otherwise valid treatment. Cancel retains the
unchanged authored definition; OK persists the pruned definition. The surviving
current Body is still a valid command input: if an optimized shortened-history
packet has display edges but has lost all of their stable owners, deletion
republishes that Body from its calculated source once. New Fillet/Chamfer hover
and selection therefore remain available. Ordinary deletion continues to use
the warm incremental path.

The exact current `10.prtz` reproduction verifies analytical cages for all eight
Fillets and both Chamfers. Fillet 07 publishes three independent four-stroke
cages for its three persisted routes. The current `11.prtz` input boundary was
also used to reconstruct the demonstrated two-member tangent route. Separately
persisted tangent line and arc selections produce the same single-tool result as
one joined route, including at the larger tested radius. Standalone additive
routes stop at the earlier arc, while the subtractive continuation decision is
covered independently. The direct kernel regression also checks both small and
large automatically detected angled planar ends. Actual
View clicks select the correct Tree feature, double-click exposes its radius,
Properties retains a nonempty rollback Body and Cancel is transaction-free.
The native format, factory assets, geometry precision and Qt/OCCT pins are
unchanged.

Automatic terminal discovery also recognizes one analytical curved support
even when Boolean topology presents it as several trimmed faces. Cylinder,
cone, sphere and torus terminals are rebuilt as complete analytical surfaces
for half-space clipping instead of clipping against one finite face patch. The
tool is extended only far enough to cross the local terminal profile, then the
result is clipped on the material side. A preceding Fillet surface which alone
meets both route supports remains a distinct exact-stop case; its arc is not
mistaken for a split cylinder terminal. This distinction preserves the proven
additive stop behavior in `11.prtz` while allowing `12.prtz` Fillet 01 to end
cleanly on its circular/cylindrical terminal.

## Boolean edge fragments (2026-09-15)

A through Extrusion across a hollow Part can leave multiple disconnected pieces
of each longitudinal edge. Previously, Boolean history copied the original edge
reference to every piece. A real 6 mm front-wall edge and a separate 6 mm rear-wall
edge consequently shared one ID, and both Fillet and Chamfer correctly rejected
the ambiguous selection before attempting geometry calculation. The same defect
occurred with a subtractive Box instead of Shell and with unequal wall thicknesses.

Boolean topology completion now distinguishes a surviving single edge from a
parent with several distinct surviving edge shapes. Repeated uses of the same
runtime shape are counted once; discarded intermediate shapes do not count.
Each split child belongs to the dividing feature and carries the semantic role
`boolean:<operation>:split-edge:from:` followed by its length-delimited original
parent reference, adjacent source-face ancestry and endpoint supporting-face
ancestry. Coordinates, lengths and OCCT enumeration positions do not define IDs.
An unchanged single survivor retains its original reference.

New Boolean vertices also receive persisted references derived from their source
faces and incident edges. This supplies the real endpoints needed by tangent-route
queries and explicit R1 selection for variable Fillet. A second cut can split a
child again: its new children retain the complete parent relation, and the consumed
parent cannot silently select either child. Query and GUI ambiguity guards remain
in place; unresolved ancestry is never replaced by an arbitrary edge number.

The shared completion runs during explicit Add/Subtract and composite opening
calculations. It changes neither the placement solver nor ordinary original-object
selection rules. Assembly result topology remains outside the general reference
contract; occurrence paths continue to distinguish repeated source Parts.

Existing calculated documents need **Regenerate** once to replace their saved
edge data. Opening a document, inspecting properties or hovering does not calculate
geometry. Native structure, file extensions and empty factory templates are
unchanged; no migration branch or sidecar is introduced.

The regression `zima_cpp_boolean_split_edge_tests` constructs open/closed Box
cavities, an offset cavity with 4/8 mm walls, Shell, three disconnected solids and
a solid control. It independently checks volumes, unique edges and endpoints,
individual Fillet/Chamfer results, untouched sibling fragments, explicit variable
R1, native save/reload, cold calculation, regeneration and cavity dimension changes.
It also reverses independent solid construction order, splits an existing child
again and checks a through Assembly cut across two separated hollow Part occurrences.

The Windows Release build succeeded. The model suite covered 144 tests: 143
passed on the first run, and the translation contract passed after completing
the missing updater messages in Czech, German, French and Russian. The five
selected GUI contracts also passed. Logs: `build/split-edges-all-build.log`,
`build/split-edges-model-regressions.log`,
`build/split-edges-translations-recheck.log` and
`build/split-edges-ui-regressions.log`.

Native CLI probes on the unchanged `Projects/11.prtz` resolved all 48 physical
edges to 48 distinct identities, including 16 split children; all edges had
persisted endpoints. Each child independently accepted Fillet and Chamfer
(32/32 operations). Saved copies with either treatment also reopened and
regenerated in a new CLI process. Evidence: `build/11-edges-fixed.json`,
`build/split-treatment-probes.json` and `build/split-edge-11-verification/report.json`.

## Fillet and Chamfer annotation grips (2026-09-15)

LMB confirms a parameter annotation and keeps it selected while the pointer
travels to its purple grips. The edge-selection filter no longer advances that
confirmation on hover. An empty View click clears it; subsequent edge clicks
still use the same command picker. Completing a model annotation drag restores
the exact selected dimension after the scene refresh.

Both creation and editing in `PrimitivePropertiesDialog` now stage treatment
dimension layouts. The existing viewer grip renderer and mouse gestures handle
radius R/R1/R2, Chamfer distances and the Chamfer angle. RMB during a drag cycles
the shared presentation, and Escape restores the previous layout. The pending
layout resolver and edit filter are restricted to the current feature and active
occurrence. Chamfer distance dimensions explicitly carry their section plane,
including for edges that are not parallel to the Z axis.

OK passes pending layouts into the shared `commit_edge_treatment` transaction,
so geometry and annotation placement form one Undo step. A layout-only OK reuses
the calculated body; Cancel discards the pending layouts. Native document
`dimension_layouts` remains the only persistence store. No new file structure,
placement solver behavior or reference ownership rule is introduced.

The GUI regression `zima_cpp_edge_treatment_ui_contract` uses actual common-picker
clicks, pointer travel and every available grip in Properties and ordinary View.
It covers constant/linear Fillet, equal-distance/two-distance/distance-angle
Chamfer, creation and editing, Escape, empty selection, Cancel/OK, Undo/Redo,
native persistence, annotation-only OK and direct numeric double-click editing.
It passed in 58.52 s (`build/edge-grips-modes-test.log`). The command regression
also passed with added invalid-layout ownership checks and atomic geometry/layout
Undo (`build/edge-grips-followup-test.log`). Captures
`Projects/test/fillet-purple-grips.png` and
`Projects/test/chamfer-purple-grips.png` were visually inspected.

The final full Windows Release build passed (`build/edge-grips-all-build.log`).
All 12 related contracts passed in 264.02 s (`build/edge-grips-related-tests.log`),
including Boolean fragments, edge treatments, dimension editing and layout,
the console, Holes, work planes, shared properties and translations. The focused
treatment-grip GUI regression passed separately as recorded above. The root
`zima-cad.bat` launches this local build; no portable release was produced.

## Safe route-end decisions (2026-11-16)

Each open Fillet or Chamfer route now persists the physical identity of both
end vertices and an independent decision for each end. `No cut` is the safe
default: the treatment stops at the authored route end and no generated tool
may continue through material to a remote face. `Cut` enables the established
automatic local-boundary solution. Closed routes have no independent end
decision.

The View identifies source nodes with purple route/node labels. Double-clicking
an open end label offers the localized `Cut` and `No cut` choices; the pending
choice updates the analytical preview and is committed only by OK. The labels
remain transient presentation data and do not create calculated geometry or an
Undo transaction. A changed physical endpoint deliberately receives `No cut`
instead of inheriting a decision from a different vertex.

Automatic cutting now classifies the retained material side at each endpoint
independently. It uses the complete local boundary assembled from the adjacent
planar and curved supports, and rejects a candidate which crosses material to
an unrelated later surface. Opposite route ends may consequently use different
trim directions. An asymmetric pocket or a route meeting an existing Fillet or
Chamfer is bounded at the first real local contact; the solver does not invent
a continuation merely because an analytical support is unbounded.

Fillet and all three Chamfer modes (equal distance, A x B and A + angle) share
the same endpoint decision and containment gates. A complete circular A x B
Chamfer remains supported. Shell creation also retains the existing inner-offset
fallback if OCCT throws while attempting the direct open-face thickening path;
the fallback is reached without changing geometry tolerances or identity rules.

Part native format 53 / JSON 77 stores the two endpoint vertices and modes
explicitly. The format is current-only. The repository migration tool converted,
calculated, saved and reopened all 1,058 Part-based templates, FORM definitions,
symbols, title blocks and native test fixtures with the changed implementation.
No legacy loader, external sidecar or compatibility path was introduced.
