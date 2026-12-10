# Ordinary Sketch Fillet provenance: preparation

Status: deferred by explicit user decision on 2026-12-04. No persistence extension
or automatic restoration has been implemented. For the next release, ordinary
Fillets remain independent arcs; changing a support role preserves the arc and
trimmed supports. Creation from mixed roles remains rejected. The user selected
this simpler current behavior and requested publication of the completed fixes.
The investigation below records an unimplemented future design, not a release gate.

The user approved recording the origin of newly created ordinary Fillets so that
changing one support to a different geometry role removes the incompatible
Fillet and restores its supports. Existing independent arcs must not acquire
inferred provenance. Creation already rejects mixed roles; that result does not
establish automatic restoration.

## Native ownership and restoration

`fillet_sketch_curves()` trims native supports, rewires endpoint-bearing dimensions,
creates native contact points and a tangent arc, then solves transactionally.
Segments change one endpoint and their H/V constraints. Circular/elliptical arcs
also change the corresponding angle/parameter. B-spline trimming replaces its
control-point IDs, degree, knots, weights and interpolation mode through exact
knot insertion. Original independently referenced points remain in the Sketch.

Provenance must identify the child arc, both supports, trimmed ends, original
native point identities, the created contacts/tangencies and the dimensions it
rewired. Restore only owned changes; do not roll back an entire Sketch snapshot.
Multiple Fillets on one support and independent edits after trimming require
explicit handling. In particular, edited trimmed spline controls do not uniquely
define an untrimmed extension. Do not silently restore stale control positions or
invent an extension. The restoration design must settle those cases before the
stored contract is finalized.

### Exact inverse-trim investigation (2026-12-04)

The private `build/fillet-trim-inverse-probe.py` constructs the actual homogeneous
knot-insertion/trim matrix using rational arithmetic. It checked 840 successive
retained-control edits for degrees 1 through 5, uniform and nonuniform knot
vectors, and one-ended and two-ended trims. All retained edits had an exact
algebraic reconstruction; 435 cases had free original coordinates. Choosing
zero deltas for free coordinates is a convention, not a uniquely determined
authoring history. One tested inverse amplified a retained control delta by
502,144 times. This is not a suitable default for recovering an edited support.
The experiment does not justify a production inverse, a new native contract,
or a claim about solver/GUI behavior. No production code was changed.

The result rules out blindly reversing the knot-insertion matrix. A restoration
must preserve current supported geometry, the recorded branch and existing
authored constraints. Ambiguous restoration must fail atomically with the
original roles and Fillet intact; it must not substitute old coordinates or
an arbitrary extrapolation. A constrained affine continuation of the recorded
support is worth evaluating, but is not yet an implemented or approved general
solution for independently edited spline controls. Native provenance ownership,
multiple Fillets sharing a support, and interpolating-spline identity remain
open design questions.

## Protected project inventory and backup

The protected `ZE0176-TOYOTA-G92K1X` project contains ten native files, including
two existing recovery copies. A separate byte-for-byte backup contains all ten
files (1,466,074,680 bytes). Every copy's SHA-256 equals its source, and source
hashes, sizes and modification times were checked again after copying.
No original was changed, converted or opened for editing. The local backup is
`C:/Users/vladi/.codex/private-backups/sketch-fillet-provenance-20261203-191057`;
its `manifest.json` records each file and checksum. Local investigation records
are `build/fillet-protected-project-backup.json` and
`build/fillet-protected-project-reference-inventory.json`.

The inspected native INI versions are Part 50, Assembly 37 and Drawing 21.
They must not be relabeled as the current format or silently converted in place.
The Assembly's two immediate Part sources exist inside the project. Its Skeleton
Drawing source also exists. `ZE0176-0101-0001.drwz` names a currently absent
`ZE0176-0101-0001.prtz`; record that pre-existing missing source when assessing
reopening, rather than inventing a replacement. Four distinct literal STEP/IGES
source paths exist, including one in the neighboring G92K1 project. Those import
originals were inventoried, not included in the native-file backup. This literal
reference inspection is not proof of complete decoded dependency closure.

Before a native-format change, finalize the schema and conversion scope with
this project explicitly included, as required by AGENTS.md. Existing permission
to add provenance does not authorize overwriting this protected project's
original files. Prototype conversion/reopening must use separate working copies;
the verified backup remains unchanged. Do not add legacy format branches to the
application. Factory Parts, Assemblies, embedded Sketches and all affected native
start templates must be regenerated/verified under the final agreed scope.

## Required verification

Exercise both support orders, every supported curve family and role, both trim
ends and contact sides, consecutive Fillets and independent later support edits.
Check native equations after successive dimensions, dimension-value changes and
point drags, including driving/reference and locked/unlocked states. Preserve
shared point incidence, unrelated constraints/dimensions and read-only external
sources. Ambiguous or invalid restoration must not partially mutate a document.
Cover role changes through the real single/batch View and Tree menus, one Undo
transaction, Redo, save/reopen, Part/Assembly/embedded/factory ownership and actual
new-document creation from the updated start templates. Existing automatic/derived
corner-radius behavior must remain separate from ordinary materialized Fillets.
All new UI messages require the five supported translations. These are pending
verification requirements, not completed results.
