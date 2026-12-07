# Assembly editing and analysis verification

Date: 2026-12-06. Windows C++ Release; Linux is not executed.
No protected project originals are changed. This record does not authorize a
release or claim completion of the shared Assembly renderer or Save work.

## Show all

The shared context action restores the immediate children of the selected
Assembly, in that source document. A Part occurrence scopes the action to its
owning Assembly. Nested hidden children of another Assembly remain owned by that
Assembly; suppression, placement and mates are not modified. Repeating the action
when all children are visible creates no transaction. Label and scope tooltip
are translated into cs/en/de/fr/ru.

Native commit/no-op, Undo/Redo, save/reopen, immutable source sharing and zero
OCCT checks pass. The real root/subassembly menu and camera test passes (5.43 s).
The unopened-source context path and an explicit suppressed-component GUI fixture
are not separately covered by this run.

## Pattern grips

Production behavior has not been changed. The actual click matrix passes in all
five languages for linear and circular Patterns, plus whole-body, nested Part,
root/nested Assembly and Fillet contexts (119.55 s). The planar matrix also passes
(26.28 s). Checks cover purple/white state, repeated exclusion/inclusion after
reopening Properties, Cancel, unchanged OK, native persistence and Undo/Redo.

A narrow test window put the first grip behind the German dialog. Enlarging the
fixture exposes it without changing production hit testing. The user's original
failure is not reproduced and must not be reported as a fixed product defect.
Evidence: `build/verification/visible-sketch-pattern-matrix.log`.

## Sketch reference entry

Ordinary external references now consume visible reference candidates in both
standalone Parts and active Parts in Assemblies. Profile and Intersection retain
their distinct policies. The first seven-test matrix passed six gates: the full
external-constraint matrix, finite line, direction order, midpoint, Pattern and
planar Pattern. The cap-edge test failed because ordinary Sketch admission
rejected Display edges even though the visible picker correctly offered them.
Changing only the test camera did not repair that defect.

The new admission path verifies the current display edge/point's native identity
and occurrence at its existing index. It does not scan all geometry during each
hover. Native reference preparation still resolves the authored exact support;
no display chord or triangle becomes the mathematical constraint. Invalid sources
must fail before document commit. Native tests cover actual fragment identity,
wrong occurrence, absent fragment and unchanged Intersection semantics. The cap
mouse test independently checks the exact authored segment on both caps of solid
and thin extrusion: 30 mm on the outer contour and 26 mm on the inner contour
with the authored 2 mm inward offset. Identities, endpoints, midpoint, Undo/Redo
and save/reopen pass (29.20 s), as do the native viewer/workspace gates. Evidence:
`build/verification/fem-visible-reference-gates-v2.log`.

The prior external-constraint run covers dimension/edit/drag combinations recorded
by that existing matrix; it is not evidence that every Sketcher command or every
new visible-fragment context has been exercised. The full relevant matrix must
be rerun after this eligibility fix, including Profile/Intersection guards.

## Active Part FEM in Assembly

A real integration gap was identified: local result triangle/node indices,
displacement vectors and markers were used against a complete Assembly scene.
The repair introduces a transient result range, reported by the existing exact
Part-override publication. Only the active occurrence's triangles receive scalar
colors and animation. Passive materials and depth remain ordinary. Probe results
return local FEM indices and opaque context surfaces occlude the analysis.
Displacements and marker positions are transformed by the active occurrence;
source values and calculations remain unchanged. Animation still changes a
uniform, without geometry calculation or GPU mesh upload. Generated-grid display
uses only the scoped analysis triangles in Shaded mode.

The added tests cover independent 90-degree nested transforms, a repeated passive
source, scoped material pixels, local probe indices, two projections, both
winding orders (existing probe matrix), repeated animation factors, actual click,
marker frames, generated mesh restoration and zero CAD/document mutation.
The build, independent scoped renderer/probe checks and the rotated nested
occurrence GUI fixture pass. The complete Body FEM GUI gate passes in 106.68 s,
including pressure edits, Undo/Redo, thermal and thermal-expansion checks; Shaft
FEM passes in 5.26 s. Evidence: `build/verification/fem-source-identity-gates.log`.

This matrix exposed a separate cache-identity defect: background completion of
physical integrals replaces an immutable BodyResult while retaining its exact
geometry. FEM previously treated the new allocation as a geometry change and
discarded a valid solve. The new equivalence proof requires shared immutable
solid archives and topology bindings, equal placement/fingerprint, sheet
thickness and recursively equivalent compound sources. A forced cache-only
publication in the actual GUI verifies result reuse without a calculation or
document revision; changed geometric inputs remain rejected. No approximate
display comparison is used. Transparent-context probe policy, software-only
rendering and Linux remain unverified; do not infer them from the opaque
OpenGL fixture.

No new user-visible strings or native format changes are introduced by these
FEM/reference repairs. Existing translated validation errors are reused.
