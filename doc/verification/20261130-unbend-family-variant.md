# Unbend Family shortcut

## Requested behavior

Any editable Unbend in the Tree offers **Create flat variant…**. It does not
need to be the last history item. The ordinary Family Table opens with a private
new row and the selected Unbend's existing feature-presence binding set to `yes`.
OK uses the normal metadata transaction; Cancel discards the draft. The new row
is selected so its proposed name can be edited before confirmation.

The filename stem receives `SheetMetal/FlatVariantSuffix`, default `_flat`.
Unsaved Parts and Family members use their document names. Project configuration
overrides the global preference through the existing settings loader. A colliding
name gets `_2`, `_3`, and so on, without replacing an existing row. The suffix is
editable on Global Settings / Sheet Metal. Sheet Cut tolerance is unchanged.

An existing presence column is reused by its binding identity. New columns do
not change existing overrides, stable row IDs or localized labels. A draft made
from a Family member retains that member's existing column overrides.

The shortcut neither suppresses nor reorders later operations, repairs missing
references, changes the generic Unbend, nor forces a final flat shape. Later
Bend Back operations run normally. Unresolved downstream dependencies remain
ordinary calculation errors to be repaired by the user, as explicitly requested.

## Lifecycle and scope

The workspace helper reads persisted metadata and returns a draft. It performs
no material calculation and does not mutate the document. The existing Family
dialog owns selection, inspection, confirmation and scene refresh. Its existing
Open variant action calculates the selected member through the ordinary Family
pipeline; the shortcut does not add another evaluation path.

The previously strict initial Part-member evaluation rejected the complete open
operation when a downstream feature failed. Initial opening now uses the normal
recovering calculation policy and retains error-bearing definitions for repair.
The same evaluator still uses strict checks for Family edit commits. This is
limited to Part-member opening; Assembly evaluation and placement are unchanged.

No native schema, placement contract, history solver, reference identity or
Drawing source-selection contract changes. The native Family table remains the
only persisted definition. All four new UI/error strings are translated in
Czech, English, German, French and Russian; the shared Sheet Metal guides cover
the workflow in all five languages.

## Verification

The focused native matrix covers preparation without mutation/calculation,
existing rows/labels, column/name collisions, member overrides, rejection of
non-Unbend selections, one-step Undo/Redo, native save/reopen, ordinary downstream
Bend Back and Drawing source selection. A downstream Fillet with an unresolved
edge verifies retained failure state, explicit regeneration and native reopening
of the member. The GUI matrix exercises the actual
Tree menu in a Part and an active repeated Part occurrence inside an Assembly,
with a downstream Bend Back, Cancel, selection of the new row, OK and material
calculation counts. The settings matrix covers persistence, project override,
global fallback, five-language labels, and Light/Dark/Light transitions.

Windows Release results on 2026-11-30:

- Native Family matrix, including unresolved member opening/regeneration/reopen:
  passed, 5.67 s.
- Existing Family Table GUI contract: passed, 9.07 s.
- Sheet state GUI, including the new non-final Unbend context action in both
  editing contexts: passed, 12.99 s. The initial measured menu/two-draft/Cancel/OK
  sequence took 167 ms for a Part and 195 ms in Assembly context, with zero
  material calculations. These small fixtures are not a general speed claim.
- Portable settings: passed, 0.94 s. System Setup/custom start-Drawing and
  five-language suffix UI: passed, 13.48 s.
- Translation coverage/catalog contract: passed, 18.53 s. A previous run during
  the full parallel compile hit the existing material-directory test's 1 s
  asynchronous population timeout; it passed after compilation finished.
- Five localized suffix settings captures and Light/Dark appearance were
  visually checked. Shared guide generation and check passed for 1,972 files.

The development BAT still launches `build/cpp-windows-release/zima-cad-cpp.exe`.
Final executable SHA-256:
`41EA74209781F2DBB4F1F2065460F4F810A80121A75AC725B5D7B065A99FE72F`.

Linux execution is not available in this Windows session. The implementation is
shared C++ and introduces no platform branch.
