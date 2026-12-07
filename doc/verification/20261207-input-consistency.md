# Input consistency and startup guidance

## Scope

This local development change combines the user's requested refinements to
ordinary numeric inputs, startup guidance, language/theme and rotation icons,
and explicitly selected reference-entry controls. Native mechanism persistence
is documented separately in `20261207-mechanism-native-definitions.md`.

The form-row reference adapter consumes `ReferenceCellItem`, its delegate, the
shared arrow/clear indicator and the independent inspection eye. It does not
change the protected container-placement solver or persistence contracts.

- Helical Sweep/Curve initial point uses a shared field with its native ID and
  unit-aware description. Clearing removes the assignment, not Sketch geometry.
  Explicit View input uses authored native references and command filters.
  The user subsequently requested removal of the redundant base-circle field.
  A sole nonconstruction circle is adopted directly from the base Sketch, also
  after deletion/redrawing. Existing valid circle identities remain stable when
  another circle is added; ambiguous unassigned circles are never chosen by
  order. The localized instruction asks for one base circle and construction
  geometry for additional circles. No native document format changes here.
- Surface Trim's retained region remains required and replaceable. It does not
  acquire a clear action or an invented inspection geometry.
- Drawing Detail source selection remains available during creation and read-only
  when editing an existing detail. The crop and placement workflow is unchanged.
- Section component input locates an existing component settings row; it does
  not insert or remove components or alter their cutting/hatching settings.

The audit also identified profile correspondence ordering as a separate,
multi-point operation that determines pairing and material side. Its existing
editor is not rewritten in this change. Relations' Insert Dimension inserts
expression text, and the hidden external-profile selector remains hidden.

## Numeric behavior

Ordinary unit steps refine below one displayed unit: `1 -> .9 -> ... -> .1 ->
.09`, down to the field's display precision. Increase reverses the decade
sequence. Negative values, zero, explicit bounds and authored off-grid digits
are preserved. Explicit non-unit increments, integer inputs and wrapping retain
their existing behavior. Drawing orientation fields explicitly retain their
advertised one-degree increment. Canonical geometric precision is unchanged.

## Windows verification

- Native unit input: `build/verification/decimal-unit-1207-d.log` passed,
  including strict 0--12 decimal quantum checks, signs, decade boundaries,
  zero, bounds, special increments and wheel/keyboard/arrows.
- Consolidated UI checks passed in `reference-input-1207-c`: runtime translations
  (33.414 s), feature units (79.615 s), locks (0.993 s), numeric expressions
  (17.359 s), Drawing controls (13.364 s). Feature units also passed in
  `feature-units-1207-e.log`; mm/cm/m/in and deg/rad, exact no-op and Cancel.
- Language/theme popup captures were visually checked in both themes under
  `startup-guidance-1207-b`. SVGs appear in the popup and selected value.
- Full startup/feedback GUI passed in `reference-input-1207-e/guidance.log`
  (14.859 s): all five languages, both themes, canvas resizing, settings
  OK/Cancel, disabled-hint errors, nested elapsed-time activity, File Manager
  header, notices and closing the last document. The last-tab fix also avoids
  republishing a stale elapsed completion message over idle guidance.
- Full Section GUI passed in `reference-input-1207-e/sections.log` (41.926 s):
  actual component location and short middle-click, unchanged cutting/hatching
  settings and revision, existing placement/Sketcher/Undo, drawings/PDF/CLI and
  persistence checks. This test changes its working directory to `sections/`;
  both fixture directories use the staged schema-53 template configuration.
- Full Surface Trim GUI passed in `reference-input-1207-c/trim.log` (9.948 s),
  including target/tool/retained-region picks, rollback, exact area 12000,
  no-op, Cancel, save/reopen and Undo. Its shared field was visually inspected.
- Full Loft GUI passed in `reference-input-1207-c/loft.log` (36.503 s), including
  owned Sketch editing, ordering/inspection, planes, placement, resizing,
  rollback, no-op, middle-button confirmation and persistence. The native Loft
  matrix in `mechanism-schema53-1207/loft-document-final-1207.log` separately
  passed 96 dimension states, 144 edits and 108 permitted-DOF drags, independent
  equations and frame/persistence/Undo checks.
- Full General Surface GUI passed in `reference-input-1207-g/surface.log`
  (17.360 s). The new test selects native endpoint, segment midpoint and opposite
  endpoint in owned Sketch Properties and verifies stable source IDs and
  read-only source definitions. Existing external Reference/Outline, native
  reopen, Undo/Redo, ordering, resizing, OK/Cancel and failure checks pass.
  The projection fixture explicitly restores XY after testing automatic plane
  choice during placement; projecting its Y segment onto XZ correctly rejects
  a degenerate point and is not a valid external-edge test.

## Known verification limit

The full Helical GUI run `reference-input-1207-e/helical.log` passed the new
circle/point View-entry, independent inspection, repeated clear/replacement,
short middle-click, unchanged revision/body-calculation checks, owned Sketch
editing and material creation/Cancel before its existing cap-plane picking
assertion failed. The unchanged installed pre-change GUI fails at the identical
assertion in `reference-baseline-1207/helical.log`: “Start/end plane not offered
to another Helical Sweep”. This is a confirmed pre-existing verification
failure, not a fully passing Helical suite; later assertions are unverified.

The final requested base-circle-field removal is verified in the Windows GUI
capture `reference-input-1207-h/helical/helical-reference-fields.png`. The initial
point retains its independent eye, clear/replacement and short middle-click
behavior. The full run again reaches the same pre-existing cap assertion
(13.902 s), after creation, native save and reopening/Cancel checks pass.

Final focused tests in `reference-input-1207-h/ui-results.json` passed:
translations 21.480 s and feature/unit inputs 53.817 s. They check the absence of
the redundant field, automatic sole-circle assignment and redrawing, stable
existing identity when adding another circle, rejection of arbitrary ambiguous
selection, construction-circle exclusion, units and Cancel. The new guidance
sentence was verified in the actual dialog after switching each of the five
languages. Catalog validation passed 3992 matching nonempty Qt keys and
formatting placeholders (`reference-input-catalogs-1207-h.log`).

No Linux build or native Linux mouse interaction has been run for this checkpoint.
The implementation is shared C++ on both platforms.

## Local delivery

The final GUI is installed at the ordinary `zima-cad.bat` target together with
the approved native mechanism definition/CLI/template checkpoint. Installed
startup/guidance passed in 9.552 s. Both normal New Document matrices passed in
all five languages against the installed mm/in templates. Receipt and prior
binaries are in `build/verification/postrelease-input-native-delivery-20261207/`.
All 224 runtime DLLs matched; launcher and user settings were unchanged. No new
public release was published.
