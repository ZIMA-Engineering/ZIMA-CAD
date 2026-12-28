# Mirror and Pattern in the command layer

The command layer exposes `derived_copy.sources`, `mirror.create/get/set` and
`pattern.create/get/set`. GUI Properties share sources, parameter reading,
preparation and commit with CLI. The catalog reached **205 commands** at this
milestone. The creation/editing sections below record that implementation stage.

```json
{"command":"derived_copy.sources","arguments":{}}
{"command":"derived_copy.sources","arguments":{"object":"EDITED-COPY-ID"}}
{"command":"mirror.get","arguments":{"object":"MIRROR-ID"}}
{"command":"pattern.get","arguments":{"object":"PATTERN-ID","document":"OPEN-DOCUMENT-ID"}}
```

All queries accept optional `document`. They can read another open Part/Assembly
without activation, saving, history changes or recalculation. They copy neither
triangulation nor B-Rep and call no OCCT, placement solver or copy regeneration.
With Properties open, queries return committed document values; pending values
remain in the dialog.

## Available sources

`derived_copy.sources` returns `document`, `object`, `boundary`, `revision` and
`items`. Each item has `id`, `name`, `kind` (`body`, `boolean`, `solid`, `component`),
`visible` and local `instance_path` for Assembly components. Names are not identity;
two insertions of the same file are independent occurrences.

Without `object`, the Part boundary is immediately after the active Body, or at
the root cursor if no Body is active. Editing uses the boundary before the specified
copy. An active Body offers only its own solid features before its cursor. At Part
level, whole available Bodies and preceding original solid features are offered.
A Boolean consumes input Bodies and offers its own result; original positive
solid features retain their identity. A subtractive Pattern replaces the current
result of its source Body; further subtractive copies follow that result. Ordering
follows history. This contract is shared by linear and circular Pattern and Mirror.

Assembly offers only its own immediate components before the copy, or all components
without `object`. Suppressed components are omitted; hidden ones remain valid
sources. Internal subassembly Parts do not become components owned by a higher
Assembly. `boundary` is a position in the saved root list, including suppressed
components, never OCCT object order.

The query describes history/ownership availability. It does not create missing
calculation data or imply that an empty Body has geometry. GUI preview uses existing
calculated results. The unused fallback that replaced legacy Parts lacking Body
history with one fictitious Body was removed.

## Saved properties

`mirror.get` and `pattern.get` return `object`, `name`, `kind`, `source`, `origin`,
`visible`, `operation` (`copy` or inherited `subtract`), `placement`, `reference`, `reference_valid`, `value_locks`, `document`
and `revision`. Component copies expose actual `copy_placement`, not normal inserted-
component placement.

`placement` retains the existing contract, locks and references. Axis/plane
`reference` contains `owner`, `key`, `instance_path` and `offset_mm`. Source and
reference identity never derives from face order, tree names or geometric similarity.
Mirror additionally returns last-saved `resolved_plane` with `point` and `normal`.
Reading does not repair an invalid reference.

Pattern returns `pattern`: `mode` (`linear`/`circular`), saved `count`, `full_circle`, `axial_step_mm`,
`angle_degrees`, last `resolved_origin`/`resolved_axis` and all three saved `linear`
rows. Each row has `axis` (`x/y/z`, or `null` when unused), `spacing_mm`, `twist_degrees`, `count`,
`reverse_count`, `distribution` (`forward/reverse/both/symmetric`) and
`resolved_direction`. Inactive rows and settings of the other mode are preserved.

`instance_count` is the combination count calculated from numeric parameters alone,
including the original source; it is `null` if unevaluable. It is not geometry
validation. Saved `count` remains the circular count even in linear mode;
`instance_count` gives linear combinations. The tested linear Pattern has 12
positions while retaining circular `count:4`. With `full_circle:true`, actual
circular step is 360° / `count`; saved `angle_degrees` retains the custom-step setting.
The resulting Pattern Body contains new copies only: `instance_count − 1` source
copies. Lengths/points are mm, angles degrees, vectors dimensionless.

Missing/foreign objects return `object_not_found`, wrong feature types
`wrong_feature`, unsupported documents `unsupported_document`. A supplied boundary
must identify an actual Mirror/Pattern in that document. Queries never resolve
ambiguous occurrences by name.

Required data remains inside `.prtz` or `.asmz`. Development build `2026091506`
uses Part INI version 23 and Assembly payload version 31 for the persisted
subtractive-source state. Both tracked start templates are updated.

## Query verification

The first model run passed **1/1** (0.49 s),
`build/derived-copy-query-model-build.log`,
`build/derived-copy-query-model-tests.log`. It independently checks source volume
48 mm³, equal Mirror volume and 11 × 48 mm³ for 12 Pattern positions including the
source; both/symmetric directions, inactive rows, locks, original IDs and native save.

It also checks creation/edit boundaries, Boolean sources/consumed inputs, wrong
types/foreign IDs, repeated Part insertions, hidden versus suppressed occurrences
and explicitly stale Assembly-derived geometry. Reads preserve revision, activation,
history graph and addresses of calculated results/shared snapshots. Actual CLI and
GUI Properties checks were included in the subsequent build.

The first related suite passed **8/9** (80.94 s),
`build/derived-copy-query-related-tests.log`. New GUI coverage showed tree editing
passes only ID; the kind parameter applies to creation. The added GUI kind check
was removed, restoring saved-object-driven editing. `mirror.get`/`pattern.get`
still explicitly validate requested kind. Documentation/model tests also distinguish
saved circular count from total linear combinations.

After correction, both programs built and **9/9** affected tests passed (77.04 s),
`build/derived-copy-query-final-build.log`,
`build/derived-copy-query-final-tests.log`. Permanently registered GUI coverage checks
Part/Assembly Mirror/Pattern, reopening the same Properties, rollback/Cancel, grid
directions, source selection and middle-button confirmation. Console also reads
committed values during pending edits without replacing rollback geometry.

## Creation and editing

```json
{"command":"mirror.create","arguments":{"source":"SOURCE-ID","local_plane":"yz","placement":{"x":-2}}}
{"command":"mirror.set","arguments":{"object":"MIRROR-ID","local_plane":"xy","placement":{"z":1}}}
{"command":"pattern.create","arguments":{"source":"SOURCE-ID","linear":[{"axis":"x","spacing_mm":30,"count":3,"distribution":"symmetric"},{"axis":"y","spacing_mm":20,"count":2,"reverse_count":2,"distribution":"both"}]}}
{"command":"pattern.set","arguments":{"object":"PATTERN-ID","mode":"circular","count":6,"full_circle":true,"local_axis":"z"}}
```

Creation requires `source`; editing requires `object` and at least one changed
parameter. Both support `name`, `source`, `placement` and feature parameters below.
Mutations target the active Part/Assembly after closing dialogs and Sketcher. The
initial stage used a shared guard restricting nested activation; consult current
[command coverage](CAD_COMMAND_COVERAGE.md) for subsequent activation support.
Commands never infer sources from names or current hover.

For a `solid` source, `source` is the history feature ID, not its owning Body ID.
The original calculated operand supplies copies, including a subtractive cutter;
the whole accumulated Body at that boundary is never substituted. Source-owned
Add/Subtract changes propagate on explicit calculation. Pattern counts include
the original, already applied feature, so only additional copies are calculated.

Mirror needs either local-Origin `local_plane` (`xy/xz/yz`) or an exact reference
to that same own-Origin plane, never both. An explicit `reference` must use
`owner: "MIRROR-ID:origin"`, `key: "origin:plane:xy/xz/yz"` (one plane), an empty
`instance_path`, and zero `offset_mm`. Locate and orient the plane through the
container's `placement`. Foreign planes and faces are rejected without committing.

Pattern defaults to linear on creation. `linear` completely specifies one to three
direction rows, each requiring `axis` (`x/y/z` or `null`). Optional `spacing_mm`, `twist_degrees`,
`count`, `reverse_count`, `distribution` retain existing row values when omitted.
Omitted rows deactivate but keep numeric settings. Axes cannot repeat. Rows use
the Pattern's local Origin axes, not arbitrary vectors.

Spacing range: 0.001–1,000,000 mm; directional count: 2–1000. `forward`, `reverse`
and `symmetric` counts include the source; symmetric counts must be odd. `both`
uses `count` forward including source plus `reverse_count` (1–999) additional
backward positions. Total combinations cannot exceed 1000.

Each active linear row accepts `twist_degrees` from −360° to +360°.
The signed station multiplies both spacing and rotation. A backward copy
reverses both signs. The rotation axes pass through the placed Pattern
origin. Multiple rows rotate vectors in table order about the resolved axes,
then add the ordinary grid displacement. Excluding a copy preserves all
other station indices.

`mode:"circular"` uses `count` (2–1000), `full_circle`, `angle_degrees`
and `axial_step_mm` (±1,000,000 mm). A nonzero axial advance permits
multiple turns, including a 360° step. With no advance the angular extent
must stay below one turn. Full circle still computes 360° / count. For a
screw flight with a 90° sweep and 300 mm pitch, select the shaft as local
Z and turn off Full circle. The following two definitions place eight
quarter flights including the original, in two successive turns.

```json
{"command":"pattern.create","arguments":{"source":"SOURCE-ID","linear":[{"axis":"z","count":8,"spacing_mm":75,"twist_degrees":90}]}}
{"command":"pattern.create","arguments":{"source":"SOURCE-ID","mode":"circular","local_axis":"z","count":8,"full_circle":false,"angle_degrees":90,"axial_step_mm":75}}
```

For a left-hand flight rising along +Z, enter −90° with the same +75 mm
advance. Existing Part and Assembly Patterns read both increments as zero.
Only a nonzero increment adds the version 1 `screw` record.


`local_axis` selects local `x/y/z`; alternatively `reference` names the same
own-Origin axis using `owner: "PATTERN-ID:origin"` and `key: "origin:axis:x/y/z"`
(one axis), an empty `instance_path`, and zero `offset_mm`. Foreign axes and edges
are rejected. The default circular reference is local Z. These rules also apply
to the retained circular reference in linear mode and to Assembly copies.

Circular arguments apply only in circular mode, `linear` only in linear mode;
`mode` may change in the same command. Switching Pattern modes preserves inactive
directions and circular settings. Editing cannot convert Mirror ↔ Pattern.

`placement` is a numeric patch of the same Properties placement: `x/y/z`,
`rotation_x/y/z`, `reference_offset:N`, in mm/degrees. Locked/reference-driven field
rules are unchanged. Generic addition of placement references was a separate stage.

## Commit, locks and errors

Shared `prepare_derived_copy_edit` retains revision, history boundary, original
parameters and viewer references without OCCT. OK/commands use `commit_derived_copy`,
the existing placement solver and derived Body/component calculation. New geometry
is explicitly calculated at commit. Cancel saves no pending values. A changed
document rejects stale preparation with `document_changed`.

Changes create one Undo step. Identical settings are a no-op without revision or
calculation. Sources must exist before the operation; self, missing, foreign and
later sources are rejected before mutation. Part result/source errors prevent
commit. A separate downstream-feature error can remain in history as before;
commands explicitly return `calculation_errors` and `changed:true` in that case.

Copy locks use `value_lock.list/set`: local placement in `placement:*`, and Pattern
`pattern:angle`, `pattern:spacing:0/1/2`. Components use `copy_placement`, not normal
component placement. Angle locks also prevent indirect angle changes through
full-circle count. Spacing locks belong to exact Properties rows, including inactive
ones. Dialog unlocking commits with values; console rejects mutations during pending
Properties.

Editing a component copy preserves its visibility and colour/appearance overrides.
Geometry, material and source properties still derive from the existing source
calculation. Creation retains source-component property inheritance. Source Parts
are not modified.

## Creation/editing verification

After extracting commit, existing query and actual GUI tests passed **2/2**
(8.01 s), `build/derived-copy-shared-edit-build.log`,
`build/derived-copy-shared-edit-tests.log`.

New model tests passed **1/1** (0.81 s),
`build/derived-copy-command-model-build.log`,
`build/derived-copy-command-model-tests.log`. Independent volumes: 48 mm³ Mirror,
528 mm³ for 12 positions, 912 mm³ for 20, and 2000 mm³ for an Assembly Pattern of
three positions from a 1000 mm³ source. Checks include manually calculated reflection/
grid bounds, original plane, copy IDs across count changes, inactive modes, locks
and indirect angle changes, atomic failures/count overflow, sources beyond the
boundary, stale preparation, Undo/Redo, cold native calculation and retained
component appearance.

The first full expanded suite passed **105/105** (496.11 s),
`build/derived-copy-command-all-build.log`,
`build/derived-copy-command-full-tests.log`. Further checks then examined current
unsaved sources in pure CLI without GUI scene refresh.

That scenario exposed stale CLI source data: enlarging source volume from 1000 to
2000 mm³ still produced a newly committed 1000 mm³ copy
(`build/derived-copy-unsaved-repro-tests.log`, 0/1). GUI refreshes in `refresh_scene`;
Assembly-copy preparation now obtains current sources through existing
`Workspace::refresh_source_geometry`. It shares calculated data without solving
mates or recalculating old copies/cuts. Queries do not call this preparation.
The source Part is neither saved nor modified; source refresh adds no separate Undo.

After the fix, model tests passed **1/1** (0.75 s),
`build/derived-copy-unsaved-fix-build.log`,
`build/derived-copy-unsaved-fix-tests.log`. Final coverage added Undo to the old copy
result while retaining current shared source data, Redo, source edits in a real CLI
process and locked spacing in GUI Properties. Both programs built; **14/14** affected
tests passed (85.98 s), `build/derived-copy-final-build.log`,
`build/derived-copy-final-tests.log`. The full 105-test run preceded this final source-
sharing fix. Formats/templates are unchanged.

## Original references of nested copies

Mirror/Pattern analytical faces respect nested placements and are readable through
exact virtual Pattern paths. Further copies, contextual projection and native
reopening share these rules. Activation targets the original source; virtual nodes
do not own source-document placement. Explicit copy recalculation repairs older
calculated data, never a read. Geometry proof/regressions:
[NESTED_COPY_REFERENCES.md](NESTED_COPY_REFERENCES.md).

## In-Body ownership

With a Part Body active, create commands insert a persisted DerivedCopy history
feature into that Body at its cursor. With the Part root active, they create an
independent result. Existing-object commands use persisted ownership even when
the current activation differs. Sources for an in-Body edit are limited to
preceding solid features in that same Body. The source operation determines
Add/Subtract, and the original feature operand determines copied geometry.
