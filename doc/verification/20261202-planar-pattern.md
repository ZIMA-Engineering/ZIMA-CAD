# Planar Sketch Pattern — implementation and verification

Status: implementation in progress; not release acceptance.

## Scope and lifecycle

Inputs are a source Feature, Body or immediate Assembly component and a planar
Sketch route. The route is either an owned embedded Sketch with ordinary
container placement and an optional work plane/offset, or a read-only reference
to an existing Sketch. An open route supports the remaining full length or
explicit spacing; a closed route avoids a duplicate occurrence at its seam.
The source is occurrence zero and retains its current placement. Later copies
preserve its offset from the first station; optional tangent following rotates
that offset and the source geometry in the Sketch plane.

The command consumes exact native curve references and does not calculate solids
for previews. The normal comes from the authored Sketch frame. Shared Pattern
transforms drive preview, BRep, original references and volume integrals.
`copy-path-N` is a stable occurrence key; disabling another copy cannot renumber
survivors. Native documents store the authored route and last resolved station
frames. A missing route must mark the copy unresolved without resetting frames.
Opening Properties uses the existing copy rollback lifecycle. Explicit OK owns
calculation; unchanged OK and Cancel must preserve revision and calculated data.

## Exact route checks

The initial route-only Windows gate passed in 0.43 s. It covered rational circles
at three scales, forward/reversed closed paths, an inclined plane, open lines,
fixed spacing, offsets and corner tangents. Parabola stations were checked against
an independent analytic arc-length expression; ellipse stations against angular
numerical integration. Display samples were deliberately replaced by unrelated
coordinates to check that exact poles remain authoritative. Disconnected,
non-planar and degenerate routes and excessive spacing were rejected. A repeated
endpoint pole checks the exact limiting tangent. That run preceded subsequent
native API integration and must be repeated with the final code.

## Native integration checks

The first integrated Windows run passed all four selected gates in 7.60 s:
exact route (0.60 s), native path contract (0.76 s), existing derived-copy
commands (4.43 s), and shared modeling confirmation (1.76 s). The native path
gate covers rotated exact Sketch references, tangent-following and fixed
orientation in both directions, independently expected mass properties, stable
surviving face identities after exclusions, in-Body creation and three count
edits, cold regeneration, native save/reopen, Undo/Redo, unchanged OK, CLI
query-to-input round trips, and retained unresolved definitions after two OKs.
It also reloads Assembly sources from a real native Part file. Tests explicitly
request physical analysis when asserting volume; deferred production analysis
must not be mistaken for zero material. Log:
`build/verification/pattern-exclusion/native-planar.log`.

Whole-Body edits and Assembly failed-confirmation cases subsequently passed in
the extended native gate (0.84 s). They include three owned-route radius edits,
cold save/reopen, Undo/Redo, and unresolved Assembly definitions with both owned
and external Sketch routes. The first failed OK keeps the session unchanged;
the second unchanged OK retains an unresolved definition without another body
calculation. Undo restores the previous geometry; Redo and save/reopen retain
the unresolved state.

## First GUI integration checks

The first Windows GUI gate passed in 11.53 s across Czech, English, German,
French and Russian. It exercises owned and existing Sketch routes, work-plane
changes and offsets, the actual owned-Sketch editor round trip, Tree selection
of an existing Sketch, route options, exclusion persistence, exact copied
volume, Undo/Redo, Cancel and unchanged OK. Preview changes do not calculate a
Body. The same run passed translation coverage, Workspace contracts/publication,
Save properties, Family tables and appearance commands: eight gates in 38.57 s.
Log: `build/verification/pattern-exclusion/planar-gui-source-regressions.log`.

The extended GUI gate passed in 18.86 s, including actual View grip clicks in
whole-Body, nested Part, Assembly, nested Assembly and Fillet contexts. It also
checks whole-Origin placement, private failed confirmation, Cancel after failure,
changed-input acknowledgement invalidation and an unchanged second OK with no
additional body calculation. Native reopening checks the retained unresolved
definition and its calculated boundary error; Undo restores the valid Pattern.

The same run passed exact curve placement, nested-copy references, owned-reference
refresh, context-reference refresh/geometry and two Sketch reference GUI gates.
The latter fixtures were corrected to count the already-supported exact edge
midpoint and to confirm the private owned-Sketch draft before saving. No Sketch
product behavior was changed. Log:
`build/verification/pattern-exclusion/planar-contexts-placement-2.log`.

The further native source-edit gate passed in 1.00 s. Three successive external
circle radius edits retain the selected source identity and independently
expected volume and centroid. Removing the source retains the last valid Pattern
frame and an unresolved definition through native save/reopen; Undo and explicit
regeneration restore the geometry. Log:
`build/verification/pattern-exclusion/source-edits.log`.

Actual mouse authoring subsequently passed in the five-language GUI gate
(22.16 s). It starts with an empty owned Sketch, creates a circle through its
ordinary center/rim mouse command, checks the authored center and radius within
1e-4 mm, and exercises private Undo/Redo before returning to Pattern Properties.
Circle identity and geometry survive that return. The existing-route inspection
eye also toggles independently without a document transaction or body calculation.
This verifies the new command's Sketch integration, not an exhaustive regression
of every existing Sketcher dimension/drag combination. Log:
`build/verification/pattern-exclusion/planar-drawing-gui.log`.

Plane selection and replacement also passed through actual Tree clicks in all
five languages, selecting the Body Origin XZ plane and then replacing it with
XY before confirmation. The complete GUI gate passed in 24.02 s, retaining
the authored circle, native round trip, independent eye, failed confirmation,
Cancel, unchanged OK and Undo/Redo checks. Two test-fixture errors were corrected:
Body Origin Tree rows store ownership in `UserRole`, and the ordinary Sketch
camera animation lasts 850 ms, longer than the old 750 ms mouse-input wait.
The test now completes that transition before deriving click coordinates.
No Sketcher or Tree product behavior was changed for these fixture corrections.
Log: `build/verification/assembly-performance/point-categories-gates.log`.

## Factory conversion

The explicit offline converter backed up and regenerated all 64 affected factory
Parts (63 fasteners and the fan example). It adds only the empty `path` and
`excluded_copies` fields to authored Pattern definitions. The old retained native
geometry supplies the independent comparison oracle. Deferred mass and area are
measured from those saved BReps, never from the newly regenerated model.
Intermediate compact reference packets may acquire additional references during
complete-history calculation; every retained reference and its geometry is still
compared, and the final packet remains a strict complete comparison. Negative
checker fixtures reject moved curves/points, missing references, changed final
geometry and changed intermediate mass.

All 64 passed authored-history and Sketch preservation, geometry/reference
comparison and native readback before installation. Source SHA-256 hashes were
checked against the backups immediately before replacement. The fan took 130.896 s
in this conversion run; it is not an interactive-performance measurement. Evidence:
`build/verification/pattern-factory-v3/verification.json` and
`build/verification/pattern-exclusion/factory-install.log`.
The six Part/Skeleton/Assembly start templates were rewritten and reopened with
the current native serializer. The New-document GUI gates subsequently passed
both millimetre and inch templates in all five languages, including the active
editable context and normal command availability (62.38 s and 59.01 s).
The same run passed the Path Pattern dialog (25.42 s) and browser/settings gate
(6.08 s). Log: `build/verification/pattern-exclusion/final-dialog-template-gates.log`.
Path and plane fields now show localized human-readable labels while retaining
their persistent identities. Five unaltered native dialog captures were visually
reviewed and copied into the shared command guides.

## Pending acceptance

- Retain the completed command input/query round trips and five-language checks
  while completing the remaining interactions.
- Retain the completed ordinary placement-consumer gates for published Sketch
  axes when extending the remaining interaction coverage.
- Run packaged-runtime checks against the regenerated factory assets and start
  templates; the development New-document GUI checks have passed.
- Linux execution remains unverified.

Complete packaged feature acceptance is not claimed by this record yet.
