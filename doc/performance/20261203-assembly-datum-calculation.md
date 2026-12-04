# Reference-only Assembly feature confirmation

Status: implementation built; the affected native and GUI checks passed.
The corrected large-fixture confirmation check passed with the immutable
Assembly-input change included. The earlier measured `729e7469...` executable
does not include these two changes.

## Observed work and required boundary

The large-Assembly Properties fixture takes several minutes to confirm its new
Point Feature. `commit_assembly_profile` calls `prepare_assembly_calculation`
even for a Point. That recursively prepares every source Assembly, solves its
component placements and calculates its Assembly-owned operations before the
new datum is evaluated. This is separate from the dialog-opening cost.

The explicit-regeneration contract requires current calculated source data for
display/reference use, with component mates and Assembly body operations
recalculated at their explicit regeneration boundary. A datum does not require
recalculating its entire dependency hierarchy.

## Prepared change

For Point, Axis and Plane features in an Assembly whose existing feature
history also contains only these reference types, preparation uses a private
Workspace copy and the established `refresh_source_geometry` path. Open unsaved
sources remain authoritative. Current native sources are loaded through the
existing identity/path checks. Source refresh does not solve component mates or
calculate body geometry. The owning construction/Sketch carrier is resolved
when present, using the existing implementation.

The existing feature validation, history checks, cut/reference calculation,
standalone Sketch intersections, derived copies, Sections and transaction
publication remain in place. Histories containing material cuts, Sketch features,
projection or wrapping retain the established complete preparation path; converting an old
material cut to a datum therefore still restores its uncut inputs correctly.
Rejected changes remain private. Unchanged OK returns before preparation.

Feature end-reference geometry is prepared lazily when an actual Up To side
needs it. The same complete reference packet and target resolver are used; a
Point with no end targets no longer builds and discards this packet.

## Verification

The focused native addition covers Point, Axis and Plane with saved closed and
unsaved open Part sources. It changes source height from 10 to 14 and checks
independent volume 1,400, exact datum coordinates and shared current rollback
inputs. A deliberately stale component mate must keep its authored placement
while creating/editing the datum, and remain solvable by explicit regeneration.
Further assertions cover a real source-Origin attachment, missing-reference
rejection without partial publication, unchanged confirmation, source ownership,
no material calculations, Undo/Redo and native definition/placement round-trip.

The focused profile-command gate passed in 3.27 s. Six dependent native gates
passed: derived copies, Sketch intersections, Section references, Assembly
curves, cut history and Sketch properties. The complete ordered-limit native
gate subsequently passed in 64.44 s. Logs: `build/assembly-datum-native-first.log`,
`build/assembly-datum-dependent-native.log` and
`build/assembly-datum-ordered-native.log`.

That last gate needed two test-only updates: its reference-text tuple now
explicitly uses exact string views after the earlier ReferencePath ownership
change, and its Assembly fixture seeds an existing authored material cut.
Production authoring correctly rejects new material cuts in Assemblies. The
test now verifies that rejection without mutation/calculation, then preserves
the existing exact volume, finite target ancestry, correction, relief,
save/reopen, Undo/Redo and cold regeneration assertions for the authored cut.

GUI history-cursor, feature-type transition and reference-curve checks passed.
The Axis-end check contained an obsolete assertion that hid the entire group,
including the current direction selector. It now checks the same contract as
the existing feature-type UI matrix: direction shown, inactive work-plane
selectors hidden. Axis endpoints, exact Up To preview, owned Sketch transition,
native persistence and Cancel/unchanged OK checks remain unchanged. The updated
gate passed in 6.68 s, including actual Axis Up To confirmation in Part and
Assembly. The additional reference-tools GUI run passed in 6.31 s: each of
Point, Axis and Plane is entered through its real dialog, translated and rotated,
compared against the full-reference preview path, confirmed, saved, undone,
redone, reopened, edited then cancelled, and confirmed unchanged. No body
calculation occurs. The Sketch entry and restored Part command availability
checks remain. Logs: `build/assembly-datum-axis-ends-gui.log` and
`build/assembly-datum-confirmation-gui.log`.

Verified executable SHA-256:
`cecb8e5de401cdc03dd8c781dba707d37d111730dd0525afcd0e9519047fcb4c`.

## First timing attempt

The focused large-fixture run recorded Point Feature confirmation at 24,483.8 ms,
but its final component-query comparison failed. The benchmark incorrectly
compared the command result's document `revision` field for equality across a
successful feature creation. That field must increase by one. The corrected
check requires exactly one new revision and compares every other query field,
including complete component definitions. Material-coordinate/triangle/identity
hashes and the zero-body-calculation assertion are retained, with individual
diagnostics on failure. This run is not accepted as a completed performance gate;
the corrected test must run before claiming its timing as a verified speedup.
Logs: `build/assembly-datum-current-sources-datum-confirmation.*`.

## Accepted large-fixture result

The corrected check passed with executable
`b0bc60bf1176932a9e3e7bd3250343526ea97c34e100831f614359df71c00f24`.
It includes [immutable Assembly operation inputs](20261203-assembly-rollback-snapshots.md).
The same private ZE0064 Assembly, 861 x 742 viewport, DPR 1.5 and RTX PRO 5000
driver 596.58 were used. The input contains 1,289,386 vertices and 1,228,282
triangles. No build or other test ran concurrently.

Point Feature confirmation, including the completed restored frame, took
22,468.9 ms. The previous accepted full-Properties run took 234,820 ms:
90.43% shorter, or 10.45 times faster for this operation. This compares the
combined source-only preparation and immutable-input changes, not their
isolated contributions. One completed timing per state is not a universal
performance promise, and this calculation is still above one second.

The test verifies exactly one document revision, unchanged complete component
query data, byte-exact material coordinates and triangles, ordered face and
occurrence identities, and zero body calculations. The fixture was not saved.
The complete focused process took 190.44 s, including initial file loading and
fixture setup; peak working set was 18,602,684,416 bytes. Its process memory
cannot be directly compared with the longer full-Properties run because it
stops before creating the Pattern and exercising the 16 dialogs.

Logs: `build/assembly-rollback-snapshots-datum-confirmation.out.log`, `.err.log`
and `.memory.json`. The separate full-Properties run also passed all 16 pairs
and recorded confirmation at 22,274.9 ms, corroborating the focused timing.
See [the matching full-lifecycle result](20261203-existing-assembly-properties.md#immutable-operation-input-run)
for the dialog medians and comparable memory measurements.

No user-visible text or native format changes. Localization review found no new
strings for Czech, English, German, French or Russian. The affected Windows
development-runtime verification passed; Linux and portable-package execution
are not claimed.
