# Reference entry and cancellation in a large Assembly

## Accepted interaction and scope

The user requires immediate reference entry and cancellation across commands.
Hover already identifies a current face and its exact occurrence. Confirmation
must consume that identity and the existing exact support, without rediscovering
it by traversing the complete Assembly. Display triangles locate a candidate;
they do not define its mathematical surface or persisted reference. Preserve
the 850 ms Sketch-entry camera animation.

Unfiltered placement entry should offer the nearest visible current face first.
Other valid references remain accessible through the existing candidate cycle.
Visible objects must also take precedence for whole-component selection. Sorting
alone does not eliminate the cost of constructing the complete candidate list;
deferred candidate expansion remains a separate investigation.

## Actual path traced

1. `MeshView::selection_candidates_at` obtains display/reference candidates,
   applies the command contract, validates placement eligibility and applies
   the category filter and priority. The placement callback owns a disposable
   source index and validation cache.
2. `accept_primitive_reference` checks the identity, resolves existing and
   proposed placement, obtains the selected face hit, measures the reference,
   and calls the existing dialog assignment.
3. Assignment refreshes reference labels, evaluates the pending placement and
   publishes the command preview. Confirmation then restores reference entry
   or dimension inspection.
4. Clearing a reference updates the private definition and rearms selection.
   Cancel discards that definition and restores the ordinary input presentation.

The shared mathematical solver, assignment semantics, orientation/offset/branch
rules and native format are unchanged by this work.

## Reproduced defects

The actual toolbar filter handler retained the scene for ordinary selection but
called `refresh_scene()` during reference entry. That republished the same
Assembly, rebuilt picking/reference data, and invalidated the command's retained
input. Cancel then rebuilt the same material again.

The initial diagnostic log is
`build/verification/sketch-hover-20261205/prototype-clear-cancel-baseline.log`.
It records 6194 ms of Assembly display preparation/publication after changing
the filter and 7454 ms in the subsequent close-scene callback. The diagnostic
used offscreen framebuffer completion, so these are operation costs, not proof
of presented interaction latency. Its candidate-equivalence check failed after
the refresh replaced command selection state; no pass was claimed.

Detailed confirmation profiling also found:

- A linear existence search over the complete reference packet (about 35 ms).
- Construction of another selected-source index (about 75 ms within the
  baseline preparation phase), although hover already owns a valid index.
- A complete triangle-reference scan in `candidate_face_triangles`, despite
  the viewer already owning the same face-membership index for highlighting.
- A label resolver that scanned faces, edges, points and axes even after finding
  the face. Face numbering belongs to the complete owner/occurrence source;
  substituting a selected-face packet would incorrectly renumber the label.
- Repeated Tree/context preparation for a new private preview whose name,
  source, base scene, inspection and Origin visibility remained unchanged.

## Candidate implementation

- Preserve the active placement selection contract and scene on category filter
  changes. No geometry or Tree publication is needed for this operation.
- Apply the category filter before the more expensive command eligibility
  predicate; keep Sketch editing's independent selection behavior.
- Share the entry-owned source index between hover and confirmation. Rebuild
  its existing cache on base-publication changes and guard the dialog lifetime.
- Read face triangles through the publication-owned face-membership index.
  Dynamic faces outside that base retain their established complete lookup.
- Stop label lookup at the first kind used by the existing precedence, keeping
  complete-source numbering and all localized strings unchanged.
- Reuse an initialized private creation context while its sources, base
  publication, name, inspection and Origin visibility remain valid. Update
  the existing transient preview channels instead of rebuilding the Tree.

The v2 result below verifies these changes. Subsequent source-lifetime and
paint changes are awaiting the v3 run; do not infer their result from v2.

## First measured filter/cancellation result

`prototype-filter-retained-v1.log` completed with exit code 0 using presented
Windows frames. The native source was the private ZE0064 Assembly fixture, at
2800 by 1500 logical viewport size; it contains 1,228,282 material triangles.

The test ran the real Feature command, confirmed a planar face in a nested
occurrence, armed replacement, changed through all seven category filters,
cleared/reselected the source twice, and cancelled; the whole sequence ran twice.
It checked the native placement equation, exact occurrence/reference identity,
eligible candidate sets, unchanged document state, camera and material counts.

- Filter changes: approximately 212–252 ms including frame/event completion;
  zero base-scene publications, GPU mesh uploads and reference-mesh rebuilds.
- Cancel: 260 and 254 ms including presentation; close-scene callbacks were
  approximately 112 ms. No base publication or reference-mesh rebuild.
- Reference replacement still took approximately 450 ms including rendering;
  this is not accepted as the final result. The repeated source/triangle/label
  traversals above were still present in that build.

## Second measured result

`prototype-reference-reuse-v2.log` passed with presented Windows frames.
The UI contract suite also passed (`ui-contract-reference-reuse.log`, 40.13 s).
The face-membership lookup matched an independent full-packet traversal,
including triangle order and coordinates. Reference labels retained complete
owner/occurrence numbering in the UI contract tests.

Confirmation dispatch dropped from approximately 341 ms to 56 ms for the first
sample and 24 ms for replacement. End-to-end confirmation remained approximately
265–316 ms because it includes painting and event completion. A measured
`operation_ms` value for Cancel does not include deferred dialog destruction;
only the complete measurement establishes its user-visible cost.

First hover still took 697 ms in one v2 sample (425 ms callback), including a
190 ms source-index build and validation of many overlapping candidates.
Rearming a row recreated that index unnecessarily. Warm hover callbacks were
approximately 34–61 ms. These are outstanding costs, not acceptable final targets.

The v3 candidate ties the reference index to its actual source packet. Replacing
that packet invalidates the index and validation generation; rearming a row
does not. Every assignment of the shared primitive reference packet uses the
same explicit invalidation boundary. Body Properties retains its existing
fixed-source index. The geometry/placement solver is unchanged.

The painter now distinguishes a face outline from a highlight that recolors
base edges. A face uses its separate exact boundary overlay, so scanning every
base edge cannot change that base pass. A same-framebuffer full-classification
oracle checks this optimization. Preview owner colors are relevant to the base
edge classifier only in its wire/hidden-edge display modes.

## First visible offer and command exceptions

The user reaffirmed on December 6 that visibility priority applies from the
first mouse move, including standalone Parts and active Parts in Assemblies.
Sheet from Body uses original source-face selection intentionally; Sheet
Profile and other edge attachments retain their command-specific contract.
Do not install general face priority over those source/edge-taking modes.
Other candidates must remain available through the existing right-click cycle.

## Remaining verification and audit

### December 6 follow-up

The v3/v4 strict framebuffer oracle detected nondeterministic one-unit GPU
rounding, including in two identical baseline draws: four of 9,450,000 pixels
differed by one green-channel unit. The oracle now permits at most one unit per
RGB channel, unchanged alpha, and at most one changed pixel per million (eight
minimum). It still rejects changed outlines and colors. The diagnostic images
are under `build/verification/sketch-hover-20261205/paint-oracle`.

`prototype-reference-reuse-v5.log` passed all reference, full-packet membership,
framebuffer, filter, clear/replacement, Cancel and visible-component-order
checks in the main Assembly. First cold hover was 438 ms including presentation;
warm hover was approximately 151–192 ms. The first source-index query still took
171 ms. First confirmation dispatch was 50 ms; complete confirmation was 176 ms.
Clear took 131–144 ms including presentation (3–4 ms callback), and Cancel took
255–283 ms including deferred cleanup. These measurements do not establish
completion of the remaining lifecycle work.

First-offer validation now stops at the nearest eligible visible face or
component. The complete candidate list is materialized for RMB cycling. Native
tests cover overlapping visible/occluded faces, rejecting the front face,
occurrence identities, explicit filters, full RMB wraparound, LMB confirmation
and source replacement. They also install the shared drag dispatcher, whose
mere presence must not disable deferred alternative validation. The route test
passed in 0.14 s; the UI contract suite passed in 43.51 s.

The user explicitly authorized a Windows binary on GitHub after optimization
and verification on December 6. This supersedes the earlier personal-only
delivery scope; publication has not yet occurred.

The v6 presented root-Assembly run also passed. A face cannot reveal individual
point markers; skipping that unrelated point-classification work reduced the
measured annotation preparation from approximately 27 ms to 9 ms per frame.
Explicit preview owners, origins, visible markers and Sketch midpoint offers
retain their original paths. The framebuffer oracle passed with zero to three
one-unit rounding pixels. Filters took 90–105 ms including presentation,
clear 98–113 ms, and Cancel 257–261 ms. First cold hover still took 452 ms;
this optimization addresses drawing, not the remaining initial source lookup.

The native imported-datum matrix passed all 12 Point/Axis/Plane/Sketch cases,
including attached/unattached and empty/open/closed Sketches. Appending a datum
retains the accepted complete material packet, including its import tessellation,
physical state, native shape and bindings. Compact/intermediate inputs still
use the existing publication path. Unchanged OK, Undo/Redo and native reopening
passed. Subsequent material extrusion was compared with independent full
regeneration: exact result shape and bindings, display geometry, expanded oriented
source-reference triangles, and independently expected volume 6040 mm3 agree.
Derived history/analysis caches and source vertex compaction are compared by
their geometric contents rather than requiring identical serialized cache layout.
Evidence: `native-retained-datum-material-v5.log`.

The active-Part GUI exposed a separate publication problem after that kernel
fix: changed OK itself took about 0.7 s, followed by roughly 17 s of unnecessary
scene rebuilding. Feature Sketch was absent from the Part annotation eligibility
predicate. The candidate now consumes its calculated native annotation packet
and requires shared exact solid/bindings plus identical display tessellation
before retaining material. The v7 layer also preserves the closed Sketch's native
reference faces, which previously forced a complete-scene fallback. Layer-local
picking indices use the shared scene visibility context; local geometry indices
remain local and are explicitly remapped on return. Native annotation/invalidation,
command-layer and scene-layer tests pass. Nine scene-layer cases compare full and
retained framebuffer pixels and candidate identities/order across three display
modes and ordinary/original-face/original-container selection.

Actual large-Assembly work-plane/reference oracles pass in
`feature-sketch-part-retained-v7.log`. A separate normal timing run,
`feature-sketch-part-retained-v7-timing.log`, reports final OK 1.841 s, Undo 3.513 s
and Redo 4.019 s, with zero material publications/uploads/reference-tree rebuilds.
OK performs one explicit Part datum-history evaluation; Undo and Redo perform none.
All material vertices, oriented triangles and face identities remain identical;
native authored Sketch segments retain their coordinates, ownership and occurrence.
Undo/Redo still contain approximately 2.5 seconds outside the measured scene
refresh in that run. Subsequent stage timings identified the tab dirty markers:
2.425 s after Undo and 2.040 s after Redo. `save_properties_pending` dereferenced
deferred component scenes to read `physical_properties_current`. The same field
is available through `BodySnapshot::scene_independent_data()`; using it avoids
scene composition without changing physical-analysis or Save behavior.

`feature-sketch-part-history-metadata-v1.log` passes: OK 1.795 s, Undo 0.853 s,
Redo 0.937 s, including presentation; tabs now take 3.8–4.9 ms. No material
publication, upload or selection-tree rebuild occurs. The new native matrix
checks current/pending, missing/present, skeleton/ordinary and suppressed/active
sources, repeated inspection, no scene-factory call, unchanged history, and later
actual geometry access. Existing save and document-persistence suites pass
(`native-save-status-v3.log`, 7.39 s). The combined Windows persistence fixture
needed the application's 8 MiB stack to validate embedded FORM definitions; its
Straighten/Restore fixture now uses the normal solid-state attachment preparation
before saving. Product persistence validation is unchanged.

The first owner-index framebuffer run stopped at ten one-unit green rounding
pixels compared with the earlier baseline; eight were already different between
two identical baseline draws. Comparing consecutive frames alone did not remove
the noise: the following run measured seven baseline and ten candidate pixels.
The oracle now bounds identical-draw noise separately (at most 32 pixels, or one
per million for larger frames). Candidate noise may not exceed twice that
measured baseline or the existing eight-pixel/one-per-million floor. Every changed
RGB component must still differ by at most one unit and alpha must match exactly.
Diagnostic images were inspected; the changed pixels lie on antialiased base
edges. Exact reference packets and candidate identities/order are checked
independently. No product display or mathematical tolerance changed.

The four context runs now pass: `reference-owner-oracles-v3-root.log` and
`reference-owner-oracles-v4-{part,assembly,standalone}.log`. They cover two command
sessions each, all seven global filters, reference clearing/replacement, first
visible offers and complete candidate ordering, boundary-wire framebuffer
comparison, unchanged camera/material and Cancel. Root uses the Feature prototype;
the other contexts explicitly select Feature Sketch because their prototype
defaults differ. Baseline rounding ranged from 3 to 20 pixels; candidate rounding
from 0 to 12 of 9,450,000 pixels. No history calculation occurred during reference
interaction or Cancel. Standalone Part still publishes its ordinary scene on
Cancel; Assembly contexts retain the material publication. These correctness runs
include deliberately expensive full-reference oracles and are not normal timing
benchmarks. Their complete measurement receipt is `reference-owner-context-matrix.json`.

The owner-group reference index replaces sorting one entry per triangle/edge/point
with contiguous owner ranges and lazy exact-semantic-key matches. It never uses
tessellation as a reference definition. The exact-surface suite passes a frozen
ordered-map packet oracle, repeated fragmented keys, occurrence/owner collisions,
restricted requested keys, source-vector relocation and replacement. The real
`prototype-reference-owner-index-v1.log` run passes actual plane picks and Cancel
with unchanged material and camera: first cold hover 301 ms, repeated hover
131–150 ms, second command's first hover 206 ms, confirmation 163 ms and Cancel
268 ms. The filter/clear and framebuffer matrix is recorded separately above.

Run the new index/face-membership/label equivalence checks and repeat the real
interaction timings. Include Part and subassembly activation, creation versus
editing/rollback, whole-Origin entry, replacement/removal, filters, changed
sources, persistence and Undo/Redo where affected. Verify ordinary whole-Part
selection and authored wire feedback independently.

Audit shared command families, not just this fixture: Feature, ordinary Sketch,
construction geometry, Sweep/Helix, Loft, derived copies, Body placement,
surface references, sheet commands and component placement. Creation paths in
several families already accept a retained Assembly input, while Body preview
and some edit/rollback close paths still call a complete scene refresh. Those
calls must be traced and measured before removal; restoring a required rollback
boundary is different from republishing an unchanged creation scene.

Painting is also part of latency. Existing diagnostics show repeated CPU
classification of base edges/points in highlight passes. Audit those consumers
against their actual candidate kinds and unchanged presentation inputs. Preserve
wire-only feedback, occluded outlines, display modes and explicit filters.

No Windows build after this investigation has been delivered yet. The user's
normal launcher still uses the verified 23:12 local build. No new commit, push
or public release has been made by this investigation. Linux execution remains
unverified. No new user-visible strings or persisted data fields are introduced.
