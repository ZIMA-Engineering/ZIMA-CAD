# Temporary Part Sketch references

## Superseded policy (2026-12-05)

The user has now authorized persistent references between ordinary Parts,
including Sketcher, with exact occurrence identity and acyclic dependencies.
The historical implementation and verification below describe the previous
policy; automatic retirement and the direct-command prohibition no longer
apply. Explicit reference detachment remains available. The current change
removes the automatic finalizer from GUI, standalone and owned Sketch batches,
reuses the existing atomic Part/Assembly dependency transaction, and changes no
native fields or templates. See the
[current interaction audit](../performance/20261204-assembly-interaction-audit.md)
for verification and outstanding coverage. Historical test results below do not
constitute verification of the new policy.

## Scope and lifecycle

New references from a Part Sketch to another ordinary Part are temporary
helpers. Finishing the Sketch retires these helpers and their external
contacts/dimensions while retaining the evaluated, owned native geometry and
its identities. References to the exact Skeleton occurrence remain associative.
Assembly-owned Sketch references and references within the same Part retain
their existing dependency rules. This change does not authorize dependency
cycles or changes to the shared container-placement solver.

The finalizer compares reference identities and source bindings against the
editing-entry Sketch. It preserves pre-existing bindings, including changes to
their evaluated caches. A newly authored or replaced binding is classified by
its exact occurrence. Derived copies are not Skeleton sources. An unavailable
new source rejects finalization atomically rather than guessing its ownership.

The GUI invokes the finalizer before handing the edited Sketch back to its
parent. This includes the existing embedded Sketch return path. The parent
continues to own confirmation, cancellation and document history. Finishing an
unchanged Sketch does not invoke a mutation. The helper loads no source file,
solves no placement and publishes no scene of its own.

Ordinary Delete has different semantics: deleting an external edge also removes
its associated external endpoint helpers. The new batch retirement operation
removes only explicitly selected helper identities. This prevents a new edge
helper from accidentally deleting an earlier independently stored endpoint
binding. It reuses the established native geometry removal implementation.

No native document fields, versions, templates or factory assets change. New
status messages distinguish temporary references in all five UI languages.

## Verification checkpoint

Windows Release native checks passed on 2026-12-04:

- `zima_cpp_sketch_reference_command_tests`: explicit edge retirement preserves
  independently stored endpoint/midpoint helpers; invalid batches are atomic.
  The existing external-reference dimension/removal matrix compares retirement
  against ordinary removal where their selected sets agree: both selection
  orders, Distance/DX/DY/Angle, driving/reference and locked/unlocked states.
  The equivalent result then follows the existing successive edit/drag checks.
- `zima_cpp_context_reference_transaction_tests`: exact projected rational
  curve, offset and trimmed output; unchanged native points and spline data;
  existing bindings; nested Skeleton and derived-copy classification;
  Assembly-owned references; invalid-source rejection; Part and Sketch native
  round trips; dependency removal/restoration; document Undo/Redo; unchanged
  read-only source Part.

Logs: `build/sketch-reference-retirement-native-tests.log` records the first
run, including a test setup error in the context activation used for Undo.
After correcting that fixture to use the ordinary component activation command,
`build/sketch-reference-retirement-context-tests.log` records the passing rerun.

The GUI test passed against the private candidate. It exercises actual View
selection of a native solid edge projected into an active Part, ordinary/Skeleton
sources, Sketch Cancel, parent Cancel, confirmation, unchanged OK, three successive
point drags, native reopening and one-step Undo/Redo. The detached projection
moves; the associated Skeleton projection remains on its source. Its first
fixture used an undisplayed standalone source Sketch; that setup was replaced
with the actual selectable native solid edge before the successful run.
Log: `build/sketch-reference-retirement-body-source-sketch_reference_retirement.out.log`.

The general Sketch exit matrix also passed: three planes, radius/diameter and
fixed/free states, successive dimension edits and mouse drags, both Cancel
levels, persistence and Undo/Redo. Log:
`build/sketch-reference-retirement-regression-sketch_exit.out.log`.
The five-language catalog/source-coverage and UI translation contract passed,
as did the existing Profile and Section command suites. Linux has not been
built or tested.

## Atomic command editing

`sketch.edit` supplies a finish boundary for a standalone Part/Assembly Sketch.
Its `operations` array contains 1–1000 native Sketch operations, using the same
draft dispatcher as existing profile and Section batches. Failure identifies
the operation index and publishes no partial edit. Finalization precedes the
single commit; an unchanged result creates no transaction or body calculation.
Feature-owned Sketches use their existing owner batch instead. Those profile
and Section batch routes now invoke the same reference finalizer.

The result includes `temporary_references_removed`. Per-operation results may
contain temporary helper IDs that no longer exist after finalization. Owned
geometry IDs survive. An unused temporary helper alone produces no document edit.

The new context batch matrix passed for ordinary and Skeleton source Parts,
including native save/reopen, dependencies, rejection of a later invalid
operation, unchanged editing and one-step Undo/Redo. An independently transformed
quarter circle agrees within 3.973e-15 mm at its poles and 5.996e-15 mm in the
circle equation; reconstructed rational weights differ by at most 6.662e-16.
The explicit test limits are 1e-10 mm and 1e-14 for weights. The initial fixture's
bitwise weight comparison was inappropriate for analytic arc reconstruction
after composed 3D rotations. Direct before/after retirement still retains exact
native arrays in the separate contract test.
Log: `build/sketch-reference-retirement-cli-context-final.log`.

Individual `sketch.reference.*` commands reject a new or replaced non-Skeleton
Part binding before committing, with `temporary_reference_requires_batch` and
an instruction to use an editing batch. Unchanged earlier bindings, deletion,
refresh and references within the same Part remain available. Assembly-owned
references and new Skeleton bindings remain supported. The shared binding
comparison is reused by this guard and finalization; ordinary geometry commands
do not perform this extra reference check.

Native tests confirm atomic rejection of direct creation and replacement, while
the persistent-reference fixtures use actual Skeleton source filenames. The
reverse-dependency test targets a Skeleton after detaching the earlier binding.
The five suites in `build/sketch-reference-policy-cli-tests.log` passed: reference
transactions, Assembly dependency summaries, Sketch references, profile Sketch
batches and Section Sketch batches. Additional reference refresh suites had
already passed before the command guard and passed again after it. The complete
CLI process suite passed in 47.19 seconds after correcting its fixture: its
custom template directory lacked a Drawing template. The fixture now supplies
an authored Drawing template and checks that its sheet name is preserved, while
the new Feature name uses the supplemental translation catalogue. No production
translation behavior was changed for that fixture correction. Logs:
`build/sketch-reference-policy-process-tests.log` (refresh and catalogue checks)
and `build/sketch-reference-policy-cli-process-final.log` (full CLI pass).

The final GUI test also covers a Feature-owned Sketch, in addition to the
standalone Sketch, with ordinary and Skeleton source Parts. All four cases use
real View selection, Sketch Cancel, parent Cancel, OK, three subsequent endpoint
drags, unchanged OK, native reopening and one-step Undo/Redo. The source remains
unchanged. Log: `build/sketch-reference-policy-final-sketch_reference_retirement.out.log`;
isolated workspace: `build/verification/tab-e536773c`.

Direct owned material-profile batches now cover ordinary/Skeleton helper
insertion, unused temporary helpers without a revision or generation change,
three successive native point edits, independently calculated trapezoid volume,
save/reopen, Undo/Redo and unchanged read-only sources. The reference transaction
suite passed in `build/sketch-reference-policy-owner-tests.log`. A proposed
cross-Part Section fixture exposed an existing ownership restriction: Sections
can be changed only in the displayed model, not an activated Part. The test
therefore verifies atomic rejection of that unsupported context rather than
bypassing it. Existing supported Section batch tests pass separately.

Other embedded owners such as Sweep, Bend and Sheet Revolution still need
targeted mouse coverage. Cyclic source dependencies remain rejected during
reference preparation, including temporary helper entry; this increment does
not bypass the dependency guard or create transient dependency cycles.
This checkpoint does not complete the broader Skeleton/Up To policy or claim
exhaustive coverage of every curve, constraint and editing owner.
