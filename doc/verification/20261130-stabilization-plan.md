# Stabilization after Windows 2026113005

The user approved a bounded stabilization round on 2026-11-30. Later the same
day, a customer request settled the subsequent priority: gears, following the
[gear modeling roadmap](../GEAR_MODELING_ROADMAP.md). Assembly mechanisms are
deferred. Publishing and verifying Windows 2026113005 was the first step and
is complete; see the [public acceptance](20261130-windows-3005-public.md).

## Scope and order

1. Sheets and Drawings: exercise the optional bending catalogue, manual values,
   per-bend assignments, exact radius measurement and associated Show/Erase
   notes with leader/shelf presentation. Include source changes, save/reopen,
   Undo/Redo and unchanged confirmation. Reuse the release evidence where the
   same inputs and code were already checked.
2. Mechanics: check Keyway, Groove and straight-sided Spline selection and
   parameter editing, references to existing solid containers, and Pattern/
   Mirror source selection in both the View and Tree. Include repair after a
   lost reference and preserve the last valid frame.
3. Assembly dependencies: check immediate-owner editing, active nested
   occurrences, current source-Part display and explicit regeneration. Tab
   switching and selection must not recalculate geometry or mates.

Investigate the existing Sketch text OK/Cancel test failure documented in
[the bend-note record](20261130-bend-note-leaders.md). Establish whether it is
a product defect or an incorrect test expectation before changing either.
Any Sketch behavior change requires the applicable dimension and repeated-drag
matrix; the existing failure must not be silently removed from the results.

## Working limits

- Use deterministic fixtures and backed-up copies of available user models.
  Do not require the user to prepare new examples, convert production originals
  or repeatedly exercise the test matrix by hand.
- Fix demonstrated defects with the smallest coherent changes. Preserve the
  native-document and shared-placement approval boundaries.
- Record exact equations/reference identities, document revisions, calculation
  counts and representative complete-operation timings where relevant. Do not
  infer correctness from appearance or claim a speedup without measurement.
- Review all five UI languages and relevant Light/Dark presentation. Report
  Windows evidence and Linux execution gaps separately.

The round ends with a finite result record: verified cases, reproducible
defects and fixes, remaining limitations, and the prerequisites for the agreed
gear workstream. The scope does not authorize an open-ended refactor or starting
gear implementation before the agreed preceding work is complete.

## Status

The bounded round is implemented and verified; see
[the results and remaining coverage limits](20261130-stabilization-results.md).
Release verification is recorded separately.
