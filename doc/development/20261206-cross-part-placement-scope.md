# Cross-Part construction and container placement: approved scope

Status: approved by the user on 2026-12-06 for the current work, including native
reference bindings, affected library conversion and templates. Native placement
and actual View/Properties integration are implemented and have focused Windows
verification; wider command, factory/template and delivery gates remain open.
Existing persistent external Sketch references and external profile end targets
remain implemented separately.

## Implementation record

The pre-change inventory contains 1,702 factory documents/templates and ten
protected Toyota documents. Every working source has a verified recoverable
copy; unchanged Toyota files reuse independently hash-verified existing backups.
The new private backup occupies 1,656,438,827 bytes. The manifest is
`build/verification/cross-part-placement-20261206/source-inventory.json`.
No factory or project original was overwritten by this inventory.

The binding is optional: an ordinary local reference has no `external_source`
member in native JSON and retains its existing representation. This is one
current reference model with an optional dependency, not an old/new solver
branch. A bound reference requires the entire source, dependent/context identity,
transform chain, exact selected support and availability state. Its private
occurrence key includes both source and dependent context to prevent repeated
occurrences or two Assembly contexts from aliasing. Source files are addressed
separately from that key. The immutable support packet is shared by pending
definitions and Undo snapshots; it never includes source history.

Serialization, selected-support capture, dependency signatures, construction
commit, explicit Part/Assembly refresh, source relocation and copy identity are
implemented in the working tree. The native workspace matrix passes for flat
and nested repeated occurrences, dependent Body frames, exact midpoint/edge/
axis/face capture, source edits, cycle rejection, reference loss, standalone
save/reopen and Undo/Redo. Selected-source capture is compared against the
independent complete native context reader (1e-8 coordinate tolerance, exact
persistent identities). Evidence: `build/verification/external-selected-source-gate-v4.log`
(0.65 s; full CTest invocation 0.68 s).

The shared View entry captures foreign-Part supports and transforms only the
selected immutable support into the existing command-local Body/Curve frame.
The placement equations are unchanged. The actual flat/nested GUI gate passes
(11.72 s), including point entry, whole-Origin position/orientation, Cancel, OK,
native Save, Undo/Redo, standalone reopening, unchanged OK and explicit removal.
Source native bytes remain unchanged. Entry/Cancel/Save/history create no material
calculation; explicit Point OK traverses history once. Evidence:
`build/verification/external-placement-lifecycle-gates-v8.log`.

The native matrix also covers FEM condition, Render object and CAM work frames,
Body dependency publication, rotated repeated occurrences and source/dependent
Body frames. It passes in 0.75 s. Existing Body link (0.33 s), Body command
(0.91 s) and Body Properties (95.35 s) gates pass in the same invocation.
A separate existing Body reference command test exposed stale local datum
publication: after moving a source Body, the dependent received old and new
planes under one identity. The history publication now replaces only matching
identities of the same geometry kind. Repeated source translations, Undo/Redo
and native reopening pass (0.56 s). Three successive whole-Origin rotations also
pass (v9, 0.68 s). The wider Body/analysis run passes; its Loft regression exposed
and corrected missing exact numbered-point publication and premature rejection
of visible foreign Sketch candidates during explicit reference input.
This changes the calculation input lifecycle, not placement equations or
precision. The development launcher still selects the previous verified binary.

The v14 actual GUI matrix also passes foreign support entry into an owned Sketch
inside a translated/rotated pending General Surface, child Cancel/OK, native
save and parent Undo/Redo (14.53 s for the complete flat/nested matrix). It verifies
window shutdown from embedded Sketcher while both child and outer Properties are
hidden. Direct window-owned dialogs are destroyed in reverse creation order
before workspace members, fixing the exposed teardown heap corruption. Full
Loft (32.97 s), General Surface (13.16 s), and viewer (2.53 s) gates pass in the same
serial run: `build/verification/owned-reference-gates-v14.log`. No UI text changed.

### Standalone editing and explicit removal

The user confirmed on 2026-12-06 that a Part retains its Assembly-context binding
when opened alone and can explicitly clear it. Clearing removes the dependency,
not the source geometry, and must preserve the element's last position and
orientation. Cancel retains the original binding; OK and Undo/Redo use ordinary
transactions. Actual View input, standalone Properties, clear/Cancel/OK,
nonzero retained orientation and native reopening pass the GUI gate above.

A closed Assembly is not required merely to display the Part. Its saved
source-to-Part transform identifies the standalone reference frame; an open
Assembly supplies current occurrence transforms on explicit regeneration.
Missing/unusable source support retains the last valid frame for repair and
cannot drive a new material result.

## Current boundary

Before this change, `ConstructionReference` persisted occurrence path, owner,
semantic key, offset, orientation, intersection branch and distance/angle
information without a native source document/file or dependent Assembly context.
`placement_reference_path_allowed` intentionally restricts ordinary active-Part
placement to that exact Part occurrence. Assembly-owned construction may already
reference descendants while retaining their complete paths.

External Sketch references persist source and context identity. External profile
end targets additionally retain exact source geometry and source-to-Part/Body
transforms. Reusing an unrelated Sketch or Up To field to store general placement
dependencies would give those fields a different meaning and would not provide
one coherent placement lifecycle.

## Proposed implementation

- Extend a general placement reference with an optional, explicitly read-only
  native-source binding: source document/file, source and dependent occurrence
  paths, owning Assembly context and exact source-to-dependent transform.
- Retain only the selected exact point/curve/face support needed for standalone
  display and repair in the native document. No copied source history, complete
  Assembly, required sidecar or display-mesh approximation of the equation.
- Prepare the selected exact support in the existing dependent-local reference
  universe. Reuse the shared placement equations, selected side/solution branch,
  FRONT/TOP orientation, offsets and whole-Origin behavior unchanged.
- Permit explicit external entry from other occurrences and publish dependency
  edges through the existing atomic document transaction and cycle checks.
  Open unsaved source documents remain authoritative. The source stays read-only.
- Refresh a dependent binding on explicit regeneration. Missing sources retain
  the last valid frame and unresolved definition, with ordinary repair entry.
  Opening Properties, Cancel and unchanged OK do not calculate source material.
- Use one shared C++ implementation and existing reference-entry controls. All
  changed errors/tooltips are localized in all five languages.

## Conversion and acceptance

Inventory every tracked native Part/Assembly/template whose persisted reference
contract changes. Back up the originals, rewrite through the changed native
implementation, regenerate affected authored models, and compare exact geometry,
stable references, physical quantities and source bindings. Existing references
remain local unless an explicit external binding is authored; never guess one
from an old path. Independently stored user projects are not overwritten.

Regenerate both start templates and verify creation/initial activation/commands
through the GUI. Verify factory FORM definitions and dependent insertion whenever
their stored references are affected. Commit affected factory assets and code
together. Do not introduce a legacy execution path.

The focused matrix includes Point/Axis/Plane and placed containers, flat/nested/
repeated source occurrences, both support sides, whole-Origin entry, offsets and
replacement, valid/removed/changed sources, direct and indirect cycle rejection,
source read-only behavior, standalone reopening, explicit regeneration and
Undo/Redo. Measure reference confirmation and Cancel on ZE0064; compare the exact
equations and complete result, not only the picture. Linux execution must be
reported separately unless performed on a Linux host.

This scope exceeds the earlier Surface-from-Body format conversion. The user's
explicit approval covers the native binding and shared reference-entry changes
described here; it does not authorize different placement equations or overwriting
independent user projects. Inventory the protected ZE0176-TOYOTA-G92K1X project's
documents and dependencies read-only, preserve a verified recoverable backup,
and test affected native/reference operations on copies before any proposed
project conversion. Do not replace its originals under this library-only
conversion scope. Other current fixes and local binary preparation continue
independently.
