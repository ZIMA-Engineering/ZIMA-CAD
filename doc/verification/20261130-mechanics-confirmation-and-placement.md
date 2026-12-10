# Mechanics confirmation and single keyway position

## Scope

The reported Groove and Keyway confirmation failed with
`Part placement references did not converge during regeneration`. A second
unchanged OK left Properties open instead of saving an unresolved definition.
The same request moves Groove's Default Origin and Origin actions below the
placement table and removes the second axial offset from Keyway parameters.

The user explicitly requested clean definitions for newly created documents,
without converting old keyways. Keyway definition version 3 therefore has one
axial position, owned by ordinary Container placement. Version 2 is rejected;
there is no migration or old/new calculation branch. Native document extensions
and the shared placement solver, reference entry and side conventions are unchanged.
No ZIMA-CAD 9 branding is introduced by this change; the user deferred that to
9 December 2026.

## Cause and correction

Compound mechanics resolves its owned cutter's end targets at its input history
boundary. Generic profile target refresh also rewrote those targets from the
final Body. Trimming the same plane can change its fallback frame, causing the
two owners to overwrite one another on every settling pass. Generic refresh now
leaves Keyway- and Spline-owned cutters to their existing parent refresh.

A typed reference-settling failure participates in shared modeling confirmation.
The failed iteration is discarded. The authored pending definition and last
valid frames are retained privately, and ordinary failed-input operations
calculate the retained input material. The first OK reports failure; the second
unchanged OK reuses that result in one transaction. Source-generation or parameter
changes invalidate acknowledgement. Explicit regeneration retries the saved
settling failure. Structural errors and unrelated exceptions are not caught by
this recovery branch.

Keyway's extra axial offset is removed from parameters, serialization, draft
geometry, inspection dimensions and the lower dialog fields. Axial and angular
position both use existing Container placement. Direction, length, symmetry and
end limits retain their separate meanings.

## Verification record

Windows Release, MSVC, Qt 6.11 and OCCT 8.0.1. The development launcher remains
`zima-cad.bat`; output is `build/cpp-windows-release`. Logs and temporary evidence
are under `build/groove-fix-20261130`.

Initial investigation on an isolated copy of `PERO.prtz` reproduced 25 unsuccessful
settling passes. Its baseline regeneration passed after the compound target fix.
A separate exploratory Groove insertion into that old model subsequently failed
cold regeneration with `Groove placement references are unavailable`; that case is
not claimed fixed. The user then explicitly excluded old definitions from scope.
Verification of the final keyway schema uses newly authored documents, including
a compound spline followed by a keyway and a groove. No original user model was
modified.

The factory inventory covered 1,110 native Part, Assembly, frame, title-block,
symbol and FORM paths under `config`; none contained a keyway definition. The
protected Toyota project was inspected read-only: its ten native Part, Assembly
and Drawing files contained no keyway definition. No factory model or user model
requires a keyway conversion in this scope.

The new compound fixture passed spline creation, an Up To edit, downstream
keyway creation, three Groove depth edits, Undo/Redo and cold native replay.
Adaptive volume integration at relative tolerance `1e-12` gives removed volumes
within `2.5e-8 mm3` of the independent annular-volume equations; the assertions
retain their `1e-6 mm3` absolute tolerance. Point classification checks the
actual retained/cut material separately. The earlier default non-adaptive
integration was insufficient for this combined shape and is not the oracle.

Windows verification completed:

| Gate | Result |
| --- | --- |
| Model calculation | Passed, 7.88 s |
| Spline native matrix and target ownership | Passed, 53.58 s |
| Keyway native matrix | Passed, 52.34 s |
| Groove native matrix, compound input and settling acknowledgement | Passed |
| Shared modeling confirmation | Passed, 1.96 s |
| Keyway dialog contract, languages and themes | Passed, 2.95 s |
| Translation source coverage and catalogs | Passed, 30.40 s |
| New documents from metric start templates, actual GUI | Passed, 62.95 s |
| New document options/inch templates, actual GUI | Passed, 60.74 s |
| Groove workspace, actual GUI and five-language captures | Passed, 60.06 s |
| Keyway workspace and failure/repair trials, actual GUI | Passed |
| Portable configuration save/reload and failure handling | Passed |

The four Part/Skeleton and two Assembly start templates were rewritten and
reopened with the changed native implementation in an isolated directory. All
six SHA-256 hashes are identical to the tracked templates; no format-only edit
is needed. All five Groove guide screenshots were recaptured from the application
and the localized shared guide pages regenerated. No new UI strings were added.
Linux verification has not been performed. The final Windows Release executable
was built and deployed to the normal development launcher location. The complete
Keyway workspace check passed, including real mouse support/reference selection,
both plane entry orders, creation/editing, no-op OK, first/second failed OK,
unresolved Tree/native persistence, catalogue repair, shaft/hub cold regeneration,
whole-Origin placement, Cancel, inspection, resizing and middle confirmation.
The failure/repair shaft fixture now selects its axial datum through the placement
table and Tree before editing that reference's offset; it no longer relies on
the removed independent keyway offset.

## Configuration and template cleanup requested during verification

The user requested removal of numbered configuration/start-template copies and
stopping their creation. Native Part/Assembly template saves already use atomic
replacement without backups. `ApplicationSettings` still copied the previous
INI to the first available numeric suffix; that copy is now removed. Validation,
preservation of unrelated keys, disposable staging and atomic `QSaveFile`
publication remain intact. Common/platform repeated saves and rejected settings
are covered by the portable settings regression.

An explicit cleanup removed 50 numeric-suffix files directly under `config` and
`config/templates`. SHA-256 comparison confirmed that all 13 non-backup files in
those directories were unchanged. The removal inventory is in the local evidence
directory. Other library directories and user projects were outside this cleanup.

## Regression scope

- Groove: external/internal, rectangular/circular, both reference orders,
  rotated feature and placed Body; independent analytic volume and solid-point
  checks, repeated edits, unchanged confirmation, reference loss/repair, native
  reopen, cold regeneration and Undo/Redo.
- Settling failure: creation/editing, changed parameters and source generation,
  discarded acknowledgement, last-frame retention, no pending cut material,
  two-OK persistence and zero calculation on the second OK. Actual Groove dialog
  clicks cover creation, with Undo/Redo and explicit repair.
- Compound target ownership: equivalent face triangulation must not replace
  an owned cutter's authoritative input target. New compound downstream tools
  are also saved, reopened and cold-regenerated.
- Keyway: existing shaft/hub/cone/Woodruff matrices use the shared placement
  offset instead of a second feature parameter; direction, repeated edits,
  cold regeneration, persistence and confirmation contracts remain exercised.
- UI: Groove origin action ordering; Keyway removal of the redundant field;
  ordinary creation, editing, reference entry, inspection and Cancel. Existing
  language/theme gates cover Czech, English, German, French and Russian.

This is a correctness change, not a measured general performance improvement.
Operation counters verify that unchanged OK and acknowledged failed OK perform
no additional solid calculation; test duration is not a speedup claim.
