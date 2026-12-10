# Spline history and preview follow-up

This follows published Windows 2026112904. The received `WEFFE.prtz` failed
when moving the Body insertion marker below its spline after an earlier edit.
An isolated copy has SHA-256
`ee3fcd9875b7de3cad8f68b44916b0815c29425f8118a1c793c7e2128602fbd4`.
The user's original is never edited by these checks.

## Cause and bounded changes

The Body-local cursor counted a compound parent as a kernel operation, although
the actual operation plan contains only its material children. Its requested
local boundary therefore exceeded the saved Body history. The cursor now uses
the same exclusions as the existing global history and operation-input paths:
Sketch, Sheet Profile and mechanics compound parents. Structural validation
remains active; calculation failures remain attached to their authored features.
The added multi-Body case exposed the same exception at the empty input of a
later Body: preceding Bodies contribute to the global count, but that Body has
no local material boundary yet. This empty input no longer requests one.

Ordinary spline selection now reuses the shared clipped creation preview.
Input geometry is passed through for finite Through All previews. Exact and
extended Up To cases retain the already calculated native operand path.
Selection does not calculate geometry or add result-Body fragments to the wire.

The separate construction-wire pass now respects excluded downstream owners.
A hidden rotation-axis segment is filtered from a transient Sketch presentation;
its authored geometry, reference identity and visibility in the Sketch editor
are unchanged. Other construction geometry follows the existing visibility rule.

These repairs do not change native formats, placement solving, material
algorithms or persisted topology identities. No library conversion is required.
No product labels, messages or translation keys are added or changed.

## Verification

The pre-fix published CLI reproduces `Known calculated Body history boundary is
missing` twice when advancing the received file's cursor from 2 to 5, including
after Regenerate. The fixed native path passes repeated movement, unchanged
cursor no-op, Undo/Redo and native save/reopen on that same private copy (1.007 s
for the complete fixture check).

The complete existing native spline suite passes (53.918 s), including generated
shaft/hub and straight/rotary variants, source loss/replacement, failed second-OK
confirmation, Up To limits, cylindrical tool clipping, independently checked
material differences, cold calculation and stable topology identities. Added
history cases cover all four generated combinations and a saved unresolved
catalogue definition. They compare retained calculation/reference errors,
final volume and the complete multiset of original face/edge/point/axis keys.
Axis visibility and downstream exclusion leave the native source unchanged.

Body command tests pass (0.949 s), including the added empty second-Body input
and real failed material operation, both final and followed by a valid cut.
Repeated cursor movement retains errors and material through Undo/Redo and
native save/reopen. Body physical-property/history tests also pass; the final
run is recorded with the publication evidence. Timings are observations on the
development host, not speedup claims.

Actual GUI tests pass on the received WEFFE copy, an unresolved catalogue
definition, shaft/hub Up To fixtures, a straight shaft and a rotary hub. Three
successive before/after mouse drags of the Tree marker, native Save, Undo/Redo,
retained errors and axis visibility pass. Ordinary Tree selection/inspection
matches the Properties preview point-for-point within 1e-8 mm and leaves the
document revision and body-calculation counter unchanged. The existing full
spline GUI matrix also passes. The captured WEFFE result was visually checked.

This changes ordinary 3D presentation, not Sketch solving or manipulation.
No Sketch constraints, dimensions or drag algorithms are edited. Existing spline
section equations and repeated parameter-edit coverage remain in the native and
GUI suites. Localization coverage and actual UI catalogs pass in all five
languages; this change adds no user-visible text.
Native Linux execution has not been performed on this Windows host.

## Publication acceptance

The final Body physical-property/history run passed in 118.438 s. Signed Windows
2026112905 subsequently passed the committed-source package gates and the 19-case
packaged GUI matrix. The [release acceptance record](20261129-release-2905.json)
contains timings, source/runtime integrity, public downloads, signature and
current/previous updater checks. No performance speedup is claimed.
