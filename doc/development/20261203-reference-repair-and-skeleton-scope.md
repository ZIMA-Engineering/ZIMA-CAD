# Reference repair and Skeleton dependency scope

## Updated reference policy (2026-12-05)

The user subsequently authorized persistent cross-Part references, including
Sketcher, while preserving read-only sources, exact occurrences and acyclic
dependencies. This supersedes the earlier requirement below to automatically
detach new ordinary-Part Sketch references. The repair-guide behavior remains
unchanged. Current implementation and verification are recorded in the
[interaction audit](../performance/20261204-assembly-interaction-audit.md).
The older Up To completion gaps below are not evidence of completed support.

## Accepted user requirements, 2026-12-03

The user explicitly requested a repair guide that highlights the current failing
history item and opens its existing Properties. The guide must allow repairing,
skipping to the next unresolved item, and closing before every issue is solved.
Confirmed repairs remain committed; skipped definitions retain their unresolved
status and last valid presentation. Closing must neither undo completed repairs
nor detach/delete remaining references. Re-evaluate the issue list after an
explicit repair so downstream failures resolved by the same root cause disappear.
Do not force fifty separate repairs for one shared missing source. Any grouped
replacement must preserve exact identity and side; do not guess different edges.

A Part opened separately must permit editing a dependent feature from its last
valid frame without loading its entire owning Assembly solely to open Properties.
Keep its authored references and local corrections. A missing geometric input
does not authorize new valid material calculation; retain the unresolved pending
definition under the established confirmation/repair contract.

### Historical scope before the December 8 clarification

The user then narrowed persistent external authoring dependencies of Parts to
Skeleton sources, including feature limits such as Up To. References to the
Part's own geometry remain available. Other Parts may provide temporary exact
snapping/reference assistance. When leaving Sketcher, retire those temporary
helpers/dependencies while keeping the authored geometry at the evaluated local
position. A non-Skeleton Up To target likewise represents a one-time evaluation,
not an ongoing Part-to-Part or Assembly dependency. Skeleton references persist.
Do not silently remove existing persisted dependencies from user documents.

### Part placement and Up-to clarification, 2026-12-08

The user now requires new feature placement supports to remain inside the
exact active Part occurrence, for every placement row. This includes occluded
faces of visible Bodies, and excludes placement supports in other Parts or
Skeletons. Existing stored dependencies remain available for diagnosis and
repair; do not silently delete or retarget them.

The explicit Up-to extrusion limit may retain a read-only dependency on
another ordinary Part or a Skeleton. It preserves exact source identity,
rejects self-reference and dependency cycles, and observes current unsaved
source data on explicit calculation. This supersedes the older Skeleton-only
limit restriction above. It does not broaden other commands' external-source
capabilities or change Assembly-owned reference authoring.

### Assembly-owned geometry clarification, 2026-12-04

The Skeleton-only restriction concerns features owned by Parts. It must not
remove Assembly-owned reference geometry's ability to depend on component
geometry. Assembly Points, Axes, Planes, Sketches and projected Sketch references
may retain exact references to their component Parts. Mirror may use a component
datum or suitable planar face; Pattern retains its existing supported component
axis, direction and route references. The user prefers the Assembly Origin as
the natural default for Pattern, not a restriction removing its other existing
placement choices. Keep current Pattern behavior while the user evaluates it.

Ownership remains with the Assembly. Its reference to a component must not permit
writing that component's source geometry or positioning a subassembly's internal
components from above. Reject dependency cycles, including a Part consuming an
Assembly-owned reference that itself depends on that Part. Common Skeleton
sources and Assembly reference geometry derived from existing components serve
different stages of construction and both remain useful.

This clarification is a requirement for the pending policy implementation,
not evidence that every Assembly command/reference combination has been tested.

The user explicitly reaffirmed rejecting indirect cycles as well as direct
back-references. The current audit found document-cycle checks at component
insertion, external Sketch reference preparation, Part commit/Redo, external
feature limits and Body links. Existing tests cover closed subassembly chains,
Part external back-references and rejecting a now-cyclic Redo without publishing
partial history. These call sites do not establish exhaustive coverage of every
Assembly tool; rerun the relevant contracts and retain the ownership distinction
above when extending the policy.

`DocumentDependencies::source_workspace()` currently reads a closed Part through
`read_family_part()`, including calculated Body data, to inspect its dependency
definitions. This is a potential avoidable cost, not a measured bottleneck yet.
Any lighter traversal must preserve authoritative unsaved open documents,
Family identities, missing-source errors, relative paths and complete indirect
edges. Do not remove cycle checks or infer independence from display geometry.

On 2026-12-04 the existing Windows native `context_reference_transaction`,
`component_command` and `body_link` suites passed again in
`build/native-body-reuse-native-checks.log`. This includes the closed nested
insertion cycle, Part external back-reference and transactional cyclic Redo
cases described above. No cycle-policy or placement-solver code was changed.

## Implementation status and required design work

The repair guide's Part/Assembly modeling lifecycle and missing-source repair
passed Windows GUI verification on 2026-12-04. The Skeleton/temporary-source policy below
remains an accepted requirement, not implemented behavior. Audit the current
external reference storage, constraint ownership, selection filters, Up To
definitions and current last-valid-frame behavior before editing. In particular,
define which exact local authored values replace a temporary support, how
contact constraints are retired without moving geometry, and how the UI makes
one-time versus persistent reference use clear. Verify both support sides,
multiple edits/drags, dimensions, Cancel, save/reopen and Undo/Redo. Preserve
read-only source geometry and source identity. The same source policy must apply
to View selection, CLI validation and commit/regeneration.

Reuse shared in-application Properties and reference-entry components. The
repair guide is a navigation workflow, not an alternative feature editor.
Localize all new user-visible text in all five supported languages. Before any
required native-format change, agree the concrete storage/library/template
conversion and verification scope under the existing format rules. No shared
placement solver changes or guessing of legacy reference intent are authorized
by this note.

### Repair guide implementation

`ReferenceRepairDialog` reuses `ui::PropertiesSubWindow`, including in-application
placement and shared middle-button confirmation. Edit > Reference repair opens
it on demand; explicit Part and Assembly regeneration offers it when the current
Tree contains unresolved modeling items. Selecting or skipping an item only
synchronizes the Tree selection. It neither calculates nor publishes geometry.
Only the existing Properties editor commits an actual repair.

Transient Tree roles carry the document, authored object identity and diagnostic.
The guide deduplicates owned subrows and keeps separate Body and child failures.
It resolves a fresh Tree item before opening Properties, activates the owning
editable Body if required, and rescans the current diagnostics on return.
Document runtime identity, active occurrence and displayed document guard the
session against navigation to a different editing context. No native format,
placement solver or persisted reference contract changes.

Editor destruction, including transitions through an owned Sketch, is distinct
from an ordinary dialog's `finished` signal. The guide remains hidden throughout
that editing session. Its temporary return timer only inspects editing/context
state; it does not calculate geometry or rebuild the Tree.

Windows catalog/source coverage and actual guide controls pass in all five
languages in `repair-guide-native-checks.log` (21.84 s). The existing native
construction-reference Tree contract also passes (0.14 s). User-authored names
remain unchanged. The GUI test uses the existing whole-Origin
contract: clear the broken row before selecting a complete Origin, which fills
vacant position rows rather than replacing an occupied row implicitly.

`repair-guide-gui-run.log` records five successful Windows GUI cases:

- `REFERENCE_REPAIR`, `tab-c96067b2`: two ordered unresolved Part features,
  deduplicated owned rows, Skip/Tree synchronization, shared middle-button close,
  ordinary Properties Cancel, an owned Sketch round trip, replacement with the
  real Tree Origin, native save/reopen, Undo/Redo, changed-document dismissal,
  Assembly construction repair navigation and explicit regeneration. A separate
  two-Body case retains distinct Body/child failures, activates the child's
  actual Body and restores the guide after both feature and Body Properties.
  Opening the guide took 14.003 ms on this small fixture; that is not a large
  Assembly timing claim. Navigation/Cancel preserve the serialized native state,
  complete viewer packet and Body-calculation count where editing context is
  unchanged. Confirmed repair and Body activation use their ordinary lifecycle.
- `ASSEMBLY_COMMAND_SCENE`, `tab-8711f16a`.
- `REFRESH_SCOPE`, `tab-06efe421`.
- `ASSEMBLY_REFERENCE_TOOLS`, `tab-bb761e9c`.
- `ASSEMBLY_HISTORY_CURSOR`, `tab-e8be773b`.

The guide currently consumes modeling placement/reference diagnostics and
calculated feature/Body errors. Missing component source files now supply the
same transient diagnostic role. Their existing Properties entry point first
asks for a replacement file, commits explicit relinking and then opens the
ordinary Component Properties. A cancelled source picker must change nothing;
later Properties Cancel retains the already confirmed relink. This separate
GUI lifecycle check passes in `repair-guide-source3-gui-run.log`,
`REFERENCE_REPAIR` / `tab-f2898e83`, together with the preceding guide cases.
The source-path change preserves the exact occurrence placement and mate list.
Native save/reopen, Undo and Redo verify both the original missing path and the
repaired path. While that source remains open, it is authoritative and available
even after Undo restores the older stored path; a fresh native load without that
open source correctly reports the missing file. The test respects both contracts.
The existing `COMPONENT_SOURCES` GUI regression also passes (`tab-387f20f0`).

Earlier failed test attempts are not acceptance evidence: one expected Properties
before the existing missing-source picker, and another incorrectly expected an
already open authoritative source to be unavailable after Undo. No change to
those established application sequences was required or included.

A subsequent UI correction removes a spurious generic failure when the ordinary
missing-source picker is cancelled, clears a previous repair exception before
the next attempt and preserves an actual exception instead of overwriting it.
Its explicit GUI assertion passes in `shading-csr-gui-checks.log`,
`REFERENCE_REPAIR` / `tab-6455b43c`, together with the complete guide lifecycle.
The four Assembly command/refresh/reference/history cases also pass in that run.
Five-language coverage and actual translated guide controls pass again in
`shading-csr-native-checks.log` (30.29 s).

`repair-guide-nested-gui-run.log`, `REFERENCE_REPAIR` / `tab-71c4d1fe`, also
passes a parent Assembly containing two occurrences of the same child Assembly.
The root guide excludes passive child failures. In each active occurrence it
lists the child's two failures and selects exactly that occurrence's Tree row.
Ordinary Properties Cancel restores the guide without changing native state,
the complete viewer packet or the Body-calculation count. The existing active
editor guard rejects occurrence activation while the guide is open. Closing it
and activating the other occurrence dismisses the old guide; a newly opened guide
resolves the new occurrence. No editing-ownership guard was weakened for this
test. The complete preceding guide lifecycle passes in the same run.

Dedicated CAM/FEM/render diagnostics still need separate integration and checks.
Package/Linux validation is not yet covered. The tests do not establish the
pending Skeleton authoring policy.

### Original application entry-point audit

`workspace/view_events.cpp::regenerate_active_part()` already preserves valid
geometry and exposes unresolved feature errors through the final calculated
boundary after explicit regeneration. It then refreshes the normal Tree and
View. `workspace/assembly_commands.cpp::regenerate_assembly()` uses the same
explicit regeneration boundary and originally reported only thrown failures.
`workspace/document_commands.cpp::regenerate_active_document()` selects the
Part, Assembly or Drawing path. These existing paths now offer the guide without
changing the regeneration operations themselves.

Use the existing `ui::PropertiesSubWindow` for the navigation window, and invoke
the owning feature's current Properties entry point for actual repair. Do not
hold a stale Tree-item pointer across the refresh caused by a repair. Retain the
document runtime identity and authored history ID, then resolve the current item
and re-evaluate unresolved state. Opening/advancing/closing the guide must neither
regenerate nor create an Undo transaction; only the ordinary confirmed repair
does so. Acceptance requires the GUI lifecycle checks described above.

The existing Tree already exposes missing-reference state through
`tree_reference_state.hpp::missing_reference_role` (`Qt::UserRole + 40`).
`TreeReferenceState::apply()` sets it from the resolved issue without recalculating
geometry. `workspace/tree.cpp` separately marks failed material calculations
from the final boundary's `calculation_errors`; those failures currently have a
tooltip/red foreground; the new transient issue role exposes them to the guide.
A guide must cover both
sources and must not infer failure from localized row text or color alone.

`workspace/context_menu.cpp::show_tree_item_properties()` is the established
dispatcher for Parts, Assembly-owned features, constructions, Sketches and
components. Reuse it for actual repair rather than maintaining another feature
list. Resolve the current Tree item from document/object/occurrence identity at
each invocation. Owned subrows repeat their parent's failure and must not create
duplicate repair steps. Respect active Body and exact occurrence editability;
do not navigate into read-only context by silently changing ownership. The guide
may hide while the ordinary editor owns the existing `properties_dialog_` slot,
then refresh its issue list after that editor closes. Closing, skipping, changing
tabs and destroying the owning document require explicit lifecycle tests.

## Up To clarification under discussion

The user identified that replacing another Part's Up To target with a scalar
distance loses an oblique or curved trimming shape. A scalar conversion is exact
only for a planar target perpendicular to the extrusion direction. The proposed
first implementation therefore limits one-time targets from other Parts to that
case. Skeleton targets retain associative trimming, including multiple selected
faces, and own-Part targets retain their established capabilities. Preserving an
arbitrary nonassociative trim would instead require an exact embedded geometry
snapshot; that additional mode is not approved or implemented by this note.
The user accepted starting with the basic case and explicitly deferred more
complex targets until the foundations work reliably. An exact nonassociative
trim snapshot remains a possible later extension, not part of this first pass.

## Up To a point

On 2026-12-03 the user requested point targets for feature extents, with point
and face selection mutually exclusive. For a straight extrusion, one exact point
defines a terminal plane normal to the extrusion direction: use its signed axial
projection from the authored start frame, not Euclidean distance or display mesh
samples. The first target fixes the point/face mode; clearing all targets enables
either mode again. Existing multiple-face targets remain available in face mode.
Start the point mode with one target because it already defines one terminal
plane; do not silently combine conflicting axial positions.
The user explicitly confirmed exactly one point, including an authored segment
endpoint or a standalone Point history container. Resolve that native point's
identity and current position; a sampled curve vertex is not an endpoint source.
The user also explicitly approved actual body-edge endpoint vertices. They must
follow their persisted topology identity through source edits and regeneration;
arbitrary tessellation samples and unassociated fallback coordinates are not
valid substitutes. Body vertices require auditing calculation-time resolution as
well as the View filter before that capability is enabled.

The 2026-12-04 body-vertex audit confirms why enabling the View filter alone is
insufficient. `workspace/profile_targets.cpp::resolve_profile_end_target()` can
find an exact named point in the current calculated original-reference packet.
However, `part_document.cpp::resolved_extrusion_end_target()` resolves Point
targets from authored Sketch/Origin/construction data before kernel history
evaluation. Unified Feature ordered limits currently turn all Point targets into
immediately resolved datum planes. A body vertex needs its named native vertex
resolved at the correct history boundary, then the normal plane through that
current vertex. Reusing the stored fallback coordinate would fail cold
regeneration or source edits. Audit the kernel's retained `OwnedVertex` topology,
operation dependency/signature inputs, source loss and frame conversion before
implementing that deferred resolution. No body-vertex capability was enabled by
this audit, and no new persisted contract has been introduced.

Audit draft preview, both directions, offsets, error handling, dimensions, source
loss/repair, commit, native persistence and Undo/Redo. Apply the same Skeleton and
temporary external-reference ownership policy. Do not infer the same
point-to-plane rule for rotational or nonlinear feature extents without tracing
their own geometry contracts.

The initial implementation now locks point versus face entry until the target
list is cleared, prevents additional point rows, and permits native Sketch points
and standalone Point-container markers. The feature-type UI contract passed
the replacement, clearing and mixed-target rejection cases. The native focused
`zima_cpp_profile_command_tests --point-end-targets` run passed 18 combinations
of result/direction/extent, two unified Feature cases and six segment-end/Point
container cases, including modern Point features and construction Points in both
directions (2.49 s on Windows). Successive source changes, exact volume/extent equations,
Undo/Redo and cold native reopening passed. Localization coverage and catalog
validation passed for all five languages. Actual standalone-Point View entry
passed for both construction Points and modern Point features in
`FORM_POINT_END_NATIVE` (`tab-59eddddc`): automatic entry, actual mouse selection,
Cancel, OK, native save and Undo/Redo retained the point identity. Body-edge
vertices and the external Skeleton/temporary-source policy remain unfinished;
these checks do not establish coverage for those cases.

### Body-vertex audit (implementation still pending)

The View currently admits Sketch points and the standalone `point` marker in
`workspace/edge_treatment.cpp`. Workspace preview resolution already searches
the latest calculated packet's `original_references.points`, but document-side
`resolved_extrusion_end_target()` searches authored Sketch/Origin/construction
points only. Merely broadening the View filter would therefore admit targets
that ordinary calculation cannot resolve.

More fundamentally, the document currently converts resolved point limits into
datum planes before executing the history. A body vertex must instead be
resolved from the current upstream native geometry at calculation time, including
when its source changes during that same regeneration. A stored fallback point
cannot supply that contract. The ordered native-limit path already resolves face
targets from the latest original source and transforms external native sources;
audit that boundary for exact vertex resolution, operation-local frame conversion,
request fingerprints, direction validation and source loss before enabling entry.
Keep one point and the existing point/face exclusion. No body-vertex functionality
has been added by this audit.

Further inspection on 2026-12-04 identifies a possible narrower resolution
source: native vertex publication takes coordinates directly from
`BRep_Tool::Pnt` and binds them to the persisted `VertexReference`, independently
of triangulation samples. Requested history-boundary packets already retain
named points through `history_boundary_reference_demands()`. Before choosing
this path, prove that the correct current boundary supplies the selected point,
including Boolean intersection ancestry, cold prefix reuse and source changes
during the same regeneration. A stored fallback coordinate remains insufficient.

Cross-Body resolution needs separate attention: the current history graph passes
preceding native faces and their dependency fingerprints to a consuming Body.
It does not pass a corresponding requested-point collection. Also,
`native_face_source()` explicitly searches face bindings and cannot be reused by
merely casting a vertex identity into a `FaceReference`. Resolve the point in the
correct Body/profile frame, preserve symmetric/reverse direction and offsets,
and verify graph invalidation before enabling any new View targets. These are
audit findings, not implemented point-target behavior.

The next native integration boundary is now identified more precisely. In
`occt_kernel.cpp`, `original_target()` resolves a limit immediately before an
Extrusion or Feature-group child is evaluated. `prepare_ordered_up_to()` already
prefers an exact supplied face over the numerical datum fallback. A body-point
limit could therefore supply an operation-local plane through the exact current
vertex, perpendicular to the extrusion direction, while retaining the authored
vertex identity. This is a proposed implementation route, not a completed change.

That route must also cover the non-ordered forward/reverse limits, Feature-group
children, preview preparation and request fingerprints. Currently retained
`OriginalFaces::vertices` are conditional on `retain_original_edges`; cold prefix
restoration and cross-Body graph inputs must retain and invalidate the requested
vertex explicitly. The existing face-only dependency collection is insufficient.
Do not treat a vertex reference as a face binding, or merely fall back to its saved
coordinates when lookup fails. Independently test transformed Bodies, changed and
removed source topology, same-regeneration source edits, cold reopening and
Undo/Redo before broadening the View's selectable target kinds.

The follow-up audit identifies the concrete data contract for that work:
`ExtrusionLimit` and the forward `ExtrusionRequest` currently carry only a face
identity plus a datum flag. Introduce a separate optional native vertex identity
in the calculation request, propagate it through `ExtrusionLimitView` and the
request fingerprint, and leave existing authored point limits as datums. Native
`EndTargetKind::Point` is already persisted; new file fields are not inherently
required for distinguishing a selected body vertex at calculation time.

`HistoryContext` currently passes only external faces across Body branches.
Requested vertices need their own exact collection, the same source dependency
fingerprint and inverse consumer-Body transform. Source publication must retain
the required vertices independently of `retain_original_edges`; enabling all
original-edge work merely to obtain one point would add unrelated cost. The
cold continuation path and Feature-copy replay need the corresponding inputs.
Only then can `original_target()` construct the operation-local plane through
the current `BRep_Tool::Pnt` result, using the directed extrusion normal. Missing
or ambiguous vertices must fail instead of using an earlier saved coordinate.
No native vertex target behavior is implemented by this audit.
