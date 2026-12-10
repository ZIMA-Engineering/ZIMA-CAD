# Descendant geometry and subassembly physical analysis

## Demonstrated defect

An unsaved Part dimension change updates its displayed occurrences even when
their immediate owning subassembly is closed. That closed subassembly's native
file timestamp remains unchanged. Its display snapshot fingerprint therefore
does not prove that descendant geometry or physical analysis is unchanged.

`Workspace::refresh_source_geometry()` previously used that fingerprint to copy
old physical values into a newly built subassembly snapshot whose child analysis
was pending. A 10 x 20 x 30 mm Part changed to 40 mm height reproduced a stale
subassembly volume reported as current instead of pending. The added regression
failed before the fix (`build/changed-source-analysis-test.log`).

## Correction

A rebuilt subassembly now retains the validity calculated from its actual child
snapshots. It never imports physical values from its preceding assembly snapshot
based only on the file stamp. Unchanged snapshots keep their existing sharing.
Part reuse still uses the Part's calculated geometry fingerprint. This changes
neither placement solving nor explicit regeneration, and does not introduce
implicit material or physical calculation during display refresh.

## Verification

The source test covers a closed intermediate subassembly, an unsaved Part edit,
three successive Undo/Redo pairs, unknown volume/area/mass while analysis is
pending, and exact 8,000 mm3 publication after explicit analysis completes.
Assembly revision and Body-calculation count remain unchanged throughout the
refresh and analysis checks. Existing source promotion/reservation, repeated
open/close and dependency tests also pass.

The existing Save-properties suite passed, including deferred exact analysis,
Part/Assembly Save, native reopen, units, heterogeneous nested sources, Family
variants and unchanged Save. Combined result: 2 suites passed in 1.29 seconds;
log `build/changed-source-analysis-fixed-test.log`.

No persisted format or user-visible text changed. The regression and build ran
on Windows; Linux and a dedicated GUI physical-properties inspection were not
run for this fix. The separate Part-Hole GUI test verifies scene propagation.
