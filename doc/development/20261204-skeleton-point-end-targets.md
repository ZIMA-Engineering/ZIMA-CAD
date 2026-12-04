# Skeleton point end targets

Status: implemented and verified on Windows in the private candidate. The normal
development executable and published releases have not yet been replaced.

An Extrusion Up To target may use one exact Skeleton Sketch endpoint or native
Body vertex, including nested and rotated occurrences. The existing Point target
and external-source binding carry the authored identity and the exact calculated
point packet. No new native format or factory-template field is introduced.

Explicit regeneration resolves the current point from the authoritative open
Skeleton, including unsaved edits. A missing point rejects calculation atomically
and retains the last valid result. Point targets produce a cap normal to the
extrusion direction; the target's axial projection determines the distance.
Projection/wrapping commands that require a bounded face still reject points.
Ordinary foreign Part targets are still excluded; their separate temporary-target
policy remains unfinished.

## Verification

- `external_profile_target_tests`: 32 point cases covering native vertices and
  Sketch endpoints, both directions, rotated sources/dependents, positive and
  negative corrections, direct and nested occurrence paths. Independent axial
  distances and volumes, current unsaved source changes, missing-point rejection,
  unchanged OK, native save/reopen, cold calculation and Undo/Redo passed.
- Existing face-target cases in that suite and `feature_ordered_up_to_native_tests`
  passed together. Log: `build/skeleton-point-target-complete-tests.log`.
- Real GUI face and Body-vertex selection passed: hover, common RMB candidate
  cycling, LMB confirmation, exclusive point/face entry, ordinary foreign Part
  filtering, private draft, Cancel/OK, correction, exact volume, native persistence
  and Undo/Redo. Log: `build/skeleton-point-menu-fixed-skeleton_limit.out.log`.
  The fixture now sends a complete RMB press/release pair for the pre-existing
  active-Skeleton context menu assertion; sending only release did not exercise
  the current mouse-press context-menu contract.
- Exact analytic planar target regression: six related native suites passed;
  see [plane verification](20261204-exact-profile-target-planes.md). The GUI
  face-target case above also passed after that change.

No new user-visible strings were added; existing validation messages and shared
reference-entry controls are reused. Linux and actual mouse selection of every
Sketch-endpoint/nested/rotated combination remain unverified. These results do not
claim completion of all external-reference policy or of the release backlog.
