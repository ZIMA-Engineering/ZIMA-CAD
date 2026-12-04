# Pattern occurrence exclusions

Status: implementation and verification in progress; not released.

## Definition and identity

The pending and native Pattern definition owns `excluded_copies`, a set of
canonical occurrence identities. Circular copies use `copy-N`; linear grids use
signed local coordinates `copy-xN-yN-zN`. The source is not an excludable copy.
Changing direction-row order does not change coordinate identities. Reducing a
count retains exclusions outside the current extent so restoring the count
restores the user's decision. Switching linear/circular mode retains both sets.

The same selection affects feature material operands, whole Bodies, Assembly
occurrences and mass, copied reference geometry, authored preview wires, FORM
regions and Drawing annotation source traversal. All copies may be excluded;
this produces an empty derived result while retaining and validating the source.
An unavailable source is still an error. Empty feature operands are ordinary
no-op history results, including when another copy references them.

This is an approved native-format extension. The current reader requires the
field; no runtime legacy fallback was added. Factory conversion, start-template
regeneration and the actual New Document GUI checks remain release gates. The
read-only inventory found 64 affected Part-based assets among 1,252 inspected
factory/tutorial documents, including the fan example. Originals have not been
modified by this inventory.

## Interaction lifecycle

Opening or changing Properties prepares the established rollback/input scene
and authored preview. Each repeated source group gets one transient grip at its
preview wire bounds centre. A grip is an interaction handle, not a persisted CAD
point or a geometric reference; Fillets therefore need no artificial construction
point. Its position follows the same copy, Body and occurrence transforms as the
preview. The original source has no exclusion grip.

Idle Properties uses the shared candidate picker for grips while retaining the
existing dimension selection filter. Reference entry hides and disarms the grips.
Purple means included; white means excluded, with a palette-aware contrasting
outline. Clicking changes only the pending exclusion and the prepared overlay.
It does not publish the base scene, resolve placement again, calculate a solid or
commit an Undo step. Parameter/reference changes rebuild that operation-local
preview, and closing Properties discards it. OK uses the existing copy operation;
Cancel retains the saved definition. All three new text keys have cs/en/de/fr/ru
translations.

## Verification

- Initial native exclusion gate: **passed**, 0.49 s on Windows. Independent grid
  centroid/volume/area equations, circular centroid equations, canonical key
  validation including integer overflow, count changes, direction-row reordering,
  surviving face identity, empty results, missing sources, native parameter/result
  readback, cold versus incremental subtractive history and nested empty copies.
- Native exclusion gate with Assembly coverage: **passed**, 0.73 s. This saves
  a real source Part and reloads the Assembly through normal source hydration,
  then verifies disabled/all-disabled occurrences, mass, Undo/Redo and restoring
  the complete grid without changing surviving occurrence identities.
- Existing Mirror/Pattern native suite: **passed**, 8.14 s; command suite:
  **passed**, 5.41 s. The command suite additionally verifies additive/subtractive
  exclusions, all copies disabled, query output, source-exclusion rejection,
  unchanged edits and Undo/Redo without losing the source's material operation.
- GUI matrix: **passed**, 21.29 s, for linear/circular modes in all five languages, live
  Light → Dark → Light, actual picker clicks, white-grip rendering, stable
  camera/document, no base-scene publication or body calculation during toggles,
  native volume, Undo/Redo, reopened Properties, Cancel and unchanged OK.
  The first execution clicked during an animated standard-view transition;
  the grip moved between hover and press. The fixture now uses the immediate
  camera-frame API. A second fixture error placed the circular source at the
  axis, overlapping the copy grips with the editable Origin. The corrected
  fixture authors the profile 20 mm away from the axis and uses a camera inside
  the model's depth range. Both corrections are test-only; the production picker
  and protected placement interaction were not changed for these failures.
- Existing FORM copy and copy-after-unbend suites: **passed**, 131.39 s and
  25.12 s. A focused exclusion matrix additionally covering flat manufacturing
  symbols, all-disabled copies, grids and copies after unbend **passed**, 83.57 s.
- GUI coverage additionally **passed** for whole Bodies, nested Parts, immediate and
  nested Assemblies, passive parent context and a Fillet grip. Existing
  dialog/save/source-selection gates **passed**, 3.05 s and 88.79 s;
  dimension editing **passed**, 26.53 s; translation coverage **passed**, 18.34 s.
  The subsequent 64-asset factory conversion passed and was installed together
  with the Path Pattern extension; see `20261202-planar-pattern.md`. Packaged
  runtime checks remain a release gate. Linux execution is not available in
  this Windows run.

Logs and the read-only asset inventory are in
`build/verification/pattern-exclusion/`; they are derived verification output,
not required document sidecars.
