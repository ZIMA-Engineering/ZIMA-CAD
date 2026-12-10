# Ordinary material following a Bend

## Problem and scope

The requested ordinary tube -> Bend -> ordinary tube fixture was valid when
created but Unbend failed with `Reconstructed sheet state is not a valid solid.`
The sheet-state reconstruction retained the ordinary downstream operand without
its authored attachment frame, so it stayed at the folded position.

The candidate derives a rigid material carrier for ordinary additive Feature,
Extrusion and Revolution containers attached to a preceding material region in
the same Body. It consumes the resolved placement and its existing reference;
it does not change the placement solver, native definition or document format.
The carrier follows its parent through the existing material-frame transitions.
The kernel reuses the authored operand and applies an exact rigid transform.
It does not refit/deform that ordinary solid or turn it into an unfoldable sheet.

Rigid followers inherit their parent's branch and do not create an additional
fork. Their faces retain material attribution without receiving sheet skins or
thickness. Original references stay immutable; current-state centerlines and
endpoints use the existing state-owned reference publication.

The derived carriers are indexed while preparing history. Ordinary histories
without sheet regions do not acquire a reference/history scan. The existing
history fingerprint includes carrier type, parent, frame and branch, so changed
inputs invalidate reuse. There is one shared Windows/Linux implementation.

## Independent equations and native checks

The fixture uses 40 x 10 mm rectangular tubes with a 36 x 6 mm opening. The
upstream tube is 20 mm long and remains fixed. Bend width is 40 mm, inner radius
20 mm, thickness 2 mm. Three Bend angles (45, 90, 135 degrees) and successive
downstream lengths (20, 13, 31 mm) cover nine states.

For angle `a` in radians, length `L` and the authored K factor `k`:

- Tube section area: `40*10 - 36*6 = 184 mm^2`.
- Folded volume: `184*(20+L) + 40*(22^2-20^2)*a/2`.
- Actual development allowance: `s = a*(20+2*k)`.
- Unfolded volume: `184*(20+L) + 80*s`.
- Unfolded downstream bounds: `(0,0,s)` to `(40,10,s+L)`.
- Current origin-axis midpoint: `(0,0,s+L/2)`, direction `+Z`.

Checks include independent OCCT volume integration, valid B-Rep, overlap with an
independently authored expected tube, fixed upstream bounds, original and
current face identities, immutable authored placement, warm/cold regeneration,
native save/reopen, Undo/Redo and Bend Back. They passed on Windows in 8.52 s:
`build/verification/toyota-step-20261205/bend-downstream-native-v1.log` and the
corresponding `-detail.log`. This is a regression-suite duration, not a claimed
per-operation user-visible performance improvement.

## Additional release checks

The expanded native fixture adds K factors 0.5, 0.35 and 0.6 and independent branches with rigid followers at
60, 40, 20 and 0 mm lateral offsets: separation, face contact, partial overlap
and coincident material. It checks two retained solids, independent owners,
exact total material, actual parallel branch jobs, persistence and state changes.
That expansion passed in 11.74 s (`bend-downstream-final-v1.log`). The subsequent
GUI check exposed a real endpoint-identity defect: an embedded Feature Side
`end` was mistaken for the endpoint prefix, assigning both current endpoints
the same End identity. The candidate now classifies only the actual endpoint
kind, preserving source ancestry. The native regression additionally checks
unique current endpoints and their independent positions. One branch fixture
now uses ordinary Extrusion rather than the general Feature container. These
last additions pass in 10.95 s (`bend-downstream-final-v2.log`). A further
ordinary Revolution fixture compares the unfolded material with an independent
analytic box/cylinder Boolean oracle. It now passes within the expanded 11.50 s
native gate; the associated GUI gate also passes in 4.46 s
(`nested-section-focused-v1.log` and `-detail.log`). The first build of the added
test required correcting a const test-directory argument to the command host;
no production workaround was involved.

The GUI fixture exercises real Unbend/Cancel/OK, current downstream endpoint
mouse selection into Point properties, cancellation with no body calculation,
Undo/Redo, Bend Back and native saving. Its first run correctly failed at the
endpoint-position assertion. After the repair it passes in 4.79 s. The actual
mouse-selected current endpoint has the independently expected position;
Unbend and Point Cancel perform zero Body calculations. Undo/Redo, Bend Back and
native saving also pass. The unfolded screenshot was visually inspected.

Candidate Windows GUI SHA-256:
`3096dc58b1f2e704460c9c901330eefadf3de0a09d776ddd554988154a5eb0ee`.
Detailed output: `bend-downstream-final-v2-detail.log` in the same evidence
directory. These are suite durations, not performance improvement claims.

Both new gates are registered with the mandatory `sheet-branch` label. The
packager rejects a missing gate; its focused missing/failure test passed.
All 19 mandatory sheet gates passed against that candidate in 1425.88 s:
`bend-rigid-sheet-gates-final.log`. This includes the boundary-skeleton matrix,
branch contact/overlap/containment, GUI branch editing and both downstream gates.
The subsequent Revolution fixture and nested-Section changes are not covered by
that completed run; their new build and focused checks are separate.
No new user-visible text was introduced. Linux execution remains unverified.
The candidate has not been installed into the normal development runtime or
published as a Windows release.
