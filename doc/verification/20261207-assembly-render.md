# Assembly Render verification

Status: native, Render GUI and Assembly-mode/manual motion checks passed on
Windows. Installed locally and verified; no release has been published.
Linux remains unverified.

## Scope and lifecycle

Reuse the existing Render properties, object placement, background renderer and
image gallery for an Assembly-owned scene. The native Assembly owns named Render
definitions and embedded images; source Parts and their construction geometry
remain authoritative and read-only during rendering. Sources are either visible
immediate occurrences or an explicit selection. An explicit selection may render
a hidden available component, but cannot render a missing or suppressed source.

Opening Properties publishes the ordinary input scene for reference selection.
Pending source selection and camera/light edits remain private. Unchanged OK and
Cancel must not calculate geometry or create Undo. A changed definition commits
one Assembly transaction. Rendering captures immutable geometry and appearances;
later source changes mark the image as historical without contaminating its pixels.
Keeping an image is metadata and must not invalidate an otherwise current job.

Camera/light placements use the existing exact shared reference solver. Explicit
Assembly regeneration resolves them; missing references retain the last valid
frame. Native save/reopen and Undo/Redo must retain both the reference identity
and that repair state. No shared placement equations are changed.

## Verified checks

- Native Part Render regressions and Assembly scene creation, stale edits,
  unchanged confirmation, visibility, repeated instances, reference loss/repair,
  serialization, deletion, image retention and Undo/Redo.
- Renderer image equivalence for per-occurrence materials; embedded texture
  mapping, transformed/nested occurrences, image persistence and deterministic
  worker results. Independently compare retained GUI image pixels where possible.
- Actual shared-dialog creation/editing, Tree and View selection, removal,
  independent inspection, resizing, camera editing, ordinary selection versus
  double-click inspection, returning to Assembly tools and gallery Undo/Redo.
- Five-language labels and catalog validation; preserve user-authored names.
- Both regenerated Assembly start templates, including actual New Document GUI
  activation and ordinary command availability.
- Exact copy-only conversion from Assembly schema 53, native reopen without OCCT,
  and equality outside the added empty Render storage and dependency path rebase.

Native document, operation and image tests passed in
`build/verification/assembly-render-1207-native-a/results.json`
(0.162, 0.170 and 0.876 seconds respectively). They include the existing Part
Render regressions and explicit Assembly camera reference loss/repair tests.
These are small fixtures, not a large-Assembly speed claim.

The full Part plus Assembly GUI gate passed in `assembly-render-1207-gui-b`
(34.258 seconds). Both staged start templates then passed actual New Document
GUI checks in all five languages: mm 56.450 seconds, inch 54.598 seconds. The
tracked templates are byte-identical to those tested copies; hashes are recorded
in `build/verification/assembly-render-assets-1207.json`.

The extended Render GUI gate passed in `assembly-render-1207-gui-c` (33.828
seconds). It additionally checks an activated nested Assembly: source selection
and inspection retain complete occurrence paths, the View camera is converted
to the owner's local frame, scene creation changes only the child document,
gallery entry/return retain the top-level Assembly and exact active occurrence,
and a collapsed Render Tree group survives refresh. Camera and point-light
creation use whole-Origin placement, reopening unchanged OK, Cancel and actual
Undo/Redo actions. No body calculation occurs during the measured lifecycle.

Retained GUI PNG pixels match a renderer input built from independently composed
occurrence transformations, including two differently colored/textured repeated
Parts and two transformed repeated subassemblies. The test checks stale image
detection after a source appearance edit and its restoration with Undo. This is
pixel equivalence for these fixtures, not a complete physical-lighting validation.

Five-language catalog and source coverage passed in `assembly-render-1207-gui-a`
(23.557 seconds). Actual localized properties captures were visually inspected;
user-authored camera names intentionally remain unchanged across languages.
The guides include those unaltered native captures and their hashes. Website
generation/check passed for 932 HTML pages, 26,972 local references and the exact
public/runtime inventory. No website upload was performed.

Assembly modes and manual motion passed in
`manual-mechanism-workspace-1207-assembly-render-b/results.json` (83.195 seconds):
all five languages, Light/Dark/Light, nested ownership, history/reordering and
15 actual root/nested/limited-slider manipulation cases. Construction data and
body-calculation counts remain unchanged. The additional Render group is now
part of the expected ordering; none of the motion checks were removed.

### Failures found and resolved

- Initial builds rejected a missing occurrence-annotation include and an invalid
  test `BodySnapshot` dereference; both were corrected before successful builds.
- The first Assembly GUI render check observed worker completion before the
  existing UI publication timer accepted the image. It now waits for the actual
  enabled Save action; production completion behavior was not weakened.
- Gallery selection previously replaced an active nested owner's top-level
  context. The shared gallery now preserves an already active owner. The nested
  GUI gate verifies both gallery entry and return to the model tab.
- The initial Assembly-mode regression expected exactly Sections, Mechanisms,
  Assembly at the start of the Tree. Its expectation now includes the requested
  Render group between Sections and Mechanisms; all other checks are retained.

## Native format and protected data

Internal Assembly schema 54 adds a required `renders` array. The `.asmz` extension
and outer native envelope remain unchanged; Part and Drawing formats do not change.
The product loader has no legacy fallback. `zima_convert_assembly_53` is an explicit
offline copy-only utility and rejects existing destinations.

The tracked inventory contains the two current Assembly start templates and the
historical `tests/fixtures/cross_language/nested.asmz` outer-format-22 fixture.
The latter is not a current C++ factory model. Verified backups are recorded in
`.local-backups/20261207-assembly-render-format/manifest.json`.
Production originals, including Toyota, must not be overwritten. Previously
recorded schema-49/52 files are outside this schema-53 converter's accepted input.

Candidate build logs: `assembly-render-native-build-1207-b.log`,
`assembly-render-gui-build-1207-c.log` through `assembly-render-gui-build-1207-f.log`
under `build/verification`.
Focused runner: `build/verification/run-assembly-render-1207.py`.
Copy-conversion evidence: `assembly-render-schema54-1207/native-results.json`.
Both start templates and the four-member manual mechanism copy retain all prior
packet content except the added empty Render storage and necessary dependency
path rebase. They reopen through the current native loader with zero OCCT calls.
The old mechanism example remains unchanged; its converted copy lives at
`build/verification/assembly-render-schema54-1207/mechanism-copy/linkage.asmz`.
Native Linux verification requires the Linux host and is not established here.

## Local delivery

Receipt: `build/verification/postrelease-assembly-render-delivery-20261207/receipt.json`.
The normal root BAT still launches the current local build. Installed GUI SHA-256
is `90bae6ccdd5b9849b40951eb4f05a8f7b740ae1d96d6d789d277bfc806ed97ca`;
CLI is `1259b7add2c7d229f625ae0d9c83f3e81cd7fb35ded2209f9c1e3c98a87babe1`.
The full installed Render GUI smoke passed in 36.385 seconds and CLI build-info
returned successfully. All 224 candidate runtime DLLs matched installed files.
Previous executables have verified backups. Configuration, launcher and the
already verified templates did not change during installation.
