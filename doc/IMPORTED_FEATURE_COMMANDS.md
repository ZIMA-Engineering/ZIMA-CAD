# Imported-body properties through CLI

These commands edit existing native features imported from STEP or IGES.
`import.step` and `import.iges` still load new files.

Future GUI work: [dedicated imported-geometry editing mode](#future-imported-geometry-editing-mode).

| Command | Arguments |
| --- | --- |
| `import.get` | `container`, optional `document` |
| `import.set` | `container`, optional `name`, `combine`, `placement`, `document` |
| `import.reference.set` | `container`, `index`, `reference`, optional `offset_mm`, `flip`, `derive_orientation`, `document` |

`import.get` reads any open Part without calculation. It returns document, container,
feature, and Body IDs; name; add/subtract operation; persisted source and component
path; `mesh_deflection_mm` or null; stored B-Rep byte size; original topology identity
count; placement and references; coordinate frame; reference validity; and revision.
It neither reads original STEP/IGES nor copies B-Rep into JSON.

`import.set` edits the active Part and requires at least one property. `combine`
is `add` or `subtract`; `name` uses shared native-name validation. `placement` is a
numerical patch of x/y/z, rotation_x/y/z, or reference_offset:N, matching other
command properties. Lengths are mm and angles degrees. Constrained/locked values
cannot be overwritten; invalid patches are rejected in full.

`import.reference.set` follows [other placement references](PLACEMENT_REFERENCE_COMMANDS.md):
indexes 0–2 position, 3 FRONT, 4 TOP. `reference` has `owner`, `key`, and optional empty
`instance_path`. Own/later sources, duplicates, invalid indexes, and foreign paths
are rejected. The command uses `prepare_part_feature_reference` and shared imported-
feature commit. `placement.reference.set` exposes the same operation with `object`.

Mutation results match `import.get` plus `changed`. No-ops add no Undo or calculation.
Open GUI Properties blocks commands, while committed-document queries remain available.
Editing requires the active owning Body; derived bodies are read-only.

## Shared GUI/CLI transaction

`commit_imported_feature` extracts the last separate imported-feature commit branch
of `PrimitivePropertiesDialog`. It preserves reference-geometry preparation, solving
before calculation, the original editing boundary, history calculation, external
Sketch-reference refresh, and Part commit. Shared placement solver and
ContainerPlacementSection are unchanged.

Properties cannot overwrite source B-Rep, topology identities, source path, or import
precision. Selected geometry is stored in native `.prtz`; original STEP/IGES is
unnecessary for editing or regeneration. Formats and templates are unchanged.

## Verification

Model tests use STEP and IGES versions of a 10 × 20 × 30 mm box and delete the original
file before editing. They check 6000 mm³ volume, X displacement after assigning YZ,
source identity/immutability, offset lock, no-op, atomic rejection, inactive Body,
Undo/Redo, and native saving. A separate subtraction test inserts a 200 mm cube before
the import and checks 8,000,000 − 6000 mm³ volume, history, and saved results.

The process test runs actual CLI for both STEP and IGES. GUI opens real Properties,
changes offset 3 → 4 mm, and checks Cancel/OK, mutation blocking during editing,
Undo/Redo, and native geometry. New messages are translated into Czech, English,
German, French, and Russian.

## Repair: passing placement to imported bodies

A geometry test exposed an older defect: imported containers stored translation
and rotation, but StepRequest ignored them and calculated the original shape.
The import adapter now passes resolved position/rotation to the kernel and includes
them in calculation fingerprints. The kernel applies the same transform to runtime
shape and original faces, edges, and vertices. Source identities, original B-Rep,
and archive locators remain unchanged.

This consumes existing container placement without changing reference solving,
orientation rules, or shared placement UI. Feature coordinates belong to the owning
Body frame; Body placement composes separately. Tests check actual displacement,
X/Y dimension exchange after 90° rotation, and original identities in the output mesh,
not just saved values.

Add mode still combines original shapes into a compound without fusing intersections.
Tests distinguish summed add-mode volumes from actual subtraction. These rules are unchanged.

Native validation now accepts existing `combine=subtract` for imported features;
previously it rejected that value only during saving. File schema and fields are
unchanged. Subtraction requires a preceding calculated input in the owning Body and
otherwise rejects without mutation. The saved-subtraction test recalculates using
a fresh kernel without source STEP/IGES.

Final Windows Release verification: both applications and all targets built. Full
regression passed **150/150 in 647.59 s**, including model, actual CLI, translations,
and real GUI tests. Logs: `build/import-feature-full-build.log`,
`build/import-feature-full-tests.log`. GUI verifies actual 1 mm X displacement after
3 → 4 mm offset editing and the identical saved-Part result.

## Transform to origin (2026-12-08)

The STEP history-container context menu exposes **Transform to origin**. It bakes
the current translation and rotation into the stored exact imported geometry and
topology, then clears the container placement relative to its owning Body. The
visible geometry stays in place. The command preserves original face/edge
identities and appearance, uses one ordinary Undo transaction, and reuses the
existing native representation. An identity placement is a no-op.

The owning Body must be editable and active, placement must be resolved, and the
native Part must contain the exact imported shape. Explicit references to the
container's Origin must be replaced before resetting that datum. Geometric
references to the imported faces and edges remain supported. New downstream
calculation errors reject the transaction; an unchanged, accepted invalid-import
warning remains attached to the invalid material.

Ordinary imported-container Properties also accept placement edits on the first
OK when their only failure is the same previously accepted invalid-STEP warning.
New errors retain the shared failed-confirmation behavior. This does not repair
the STEP or make its physical properties available. See
`verification/20261208-manual-motion-and-import-origin.md` for measured native and
GUI checks and explicit coverage limits.

## Future imported-geometry editing mode

Requested on 2026-12-08. This is a future design/backlog item, not an implemented
feature or an addition to the current mechanisms release scope.

Entry is Properties on the imported geometry item nested inside its import
container in the Tree. The container's existing placement Properties retain their
current role. Geometry Properties enter a dedicated editing context, with the
shared checkmark/Cancel cross and a right-hand command palette, following the
Sketcher interaction pattern. Start with ordinary selection and deletion; reserve
room for subsequent STEP/IGES direct-modeling operations and STL mesh editing.
Reuse shared selection, inspection, confirmation and navigation controls instead
of introducing a separate dialog or interaction convention.

The first increment removes selected standalone surfaces and standalone curves
from an import containing independent objects. A selected object must be proven
independent from retained topology; a face bounding a solid or a curve used by a
retained face is outside this initial deletion command. Deleting solid faces,
leaving open shells and healing/filling the resulting openings require separately
designed operations. STEP and IGES edits operate on exact authored B-Rep/curve
geometry. STL editing operates on its mesh representation and needs appropriate
mesh selection and connectivity rules; display tessellation must never replace
exact STEP/IGES reference geometry.

Editing owns a private draft at the import's history boundary. Confirm validates
and commits one ordinary Undo transaction, then evaluates affected dependents;
Cancel restores the unchanged source/history. Unchanged confirmation performs no
material calculation and creates no Undo transaction. Reuse prepared geometry for
selection and draft feedback. The original external file is read-only; all data
needed to reopen the edited result remain in the native Part.

Retained faces/curves keep stable reference identities. References to deleted
objects become unresolved and dependent elements retain their last valid frames
for repair. Preserve owning Body, import placement, units, orientation, tolerances,
Family variants and source occurrence identity. Do not silently substitute a
different surface or curve when a selected object disappears.

Before implementation, settle the native edit representation and template/update
scope under the file-format rules. Acceptance must cover standalone versus shared
topology, mixed solid/surface/curve imports, exact geometric equivalence of retained
objects, STL connectivity, actual Tree entry and View picking, repeated deletion,
Cancel/OK, downstream reference loss, Undo/Redo, save/reopen without the original
exchange file, all five UI languages and measured large-import interaction costs.
