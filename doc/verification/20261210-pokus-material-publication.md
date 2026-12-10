# Complete Assembly material publication

## Scope and baseline

The user postponed Windows release 2026121002 until the remaining changed-Part
confirmation and changed-source return costs were reduced. This follows
`20261210-pokus-tab-switch-and-reference-latency.md`; its complete POKUS fixture,
private-copy policy and 1,570,767-triangle baseline remain applicable.

The accepted first optimization candidate was
`504eca5df83cc32ddc744df831df7606369312b0cddb2507047a2a5e402d6df3`.
Its changed subtractive Extrusion OK took 9,006.61 ms, including 704.628 ms
settled geometry calculation. Dirty subassembly Discard took 10,701.4 ms.
An additional diagnostic run with native-I/O tracing passed in
`build/verification/pokus-material-profile-1210`; OK took 11,066.3 ms in that
run. Compare whole actions, not the sum of overlapping diagnostic phases.

## Changes

- The persisted picking packet retains indexed source coordinates and complete
  packed face records. It filters the same local/Origin planes and preserves
  triangle order, exact supports and every metadata field. Screen-sized helpers
  remain a separate mutable suffix. No authored or persisted geometry changes.
- Midpoint inventory hashes borrowed exact source identities, then sorts the
  surviving generated identities into the original order. Exact finite-line
  mathematics, duplicate ambiguity rejection and existing-point precedence are
  unchanged. Existing views are no longer read once point storage can move.
- Surface batches resolve a consecutive face's style once using every lookup
  input: owner, semantic key, occurrence and surface-result state. Each new
  publication/style change recomputes the batches.
- Assembly shading reuses immutable native packet results only after proving
  that their ordered vertices, indices and face identities exactly match the
  displayed scene. Cross-packet same-face fans, invalid/unreferenced faces,
  stale evidence and changed display geometry fall back to complete shading.
  The cache retains only the current collection, and changed packets use the
  established shading generator. It never substitutes packet metadata for the
  actual displayed geometry or changes normal precision.
- Empty annotation appends retain packed material references; nonempty appends
  use the existing complete-record append implementation. An equal-size
  annotation trim no longer requests mutable expansion of all face records.

There are no new user-facing strings, native-format changes, placement-solver
changes, reduced tessellation tolerances or changes to explicit regeneration.
The code is shared by Windows and Linux; Linux execution has not been verified
in this Windows session.

## Intermediate verification

Candidate `2eb3c4944c8321d6b3a2af3705141c0731f87f81c8d0860a1c9f74b7b8360f61`
contains the first four changes above, before the final annotation append fix.

- `pokus-material-equivalence-1210` passed the actual full-Assembly GUI
  confirmation, all repeated source occurrences, exact root/nested references
  and Undo/Redo. Additional expensive oracles compared complete-scene shading
  float bytes and every triangle's style. Shading reused 1,531,743 triangles and
  rebuilt 39,432 after the cut. Oracle-enabled OK took 7,289.9 ms; this is not
  ordinary-operation latency.
- `pokus-material-fast-1210` passed the same GUI operation without the extra
  shading/style oracles. OK took 6,375.82 ms; settled geometry was 635.563 ms,
  close-scene preparation 4,066.799 ms, shading/upload 212.528 ms and surface
  batches 33.278 ms. This remains a multi-second changed-material operation,
  not an instantaneous interaction. The previous unchanged/reference timings
  must be rechecked after the final changes.
- Native checks passed 40 reference-packet coordinate/metadata cases, 60
  byte-exact Assembly shading changed/reused/restored cases, rejection of stale
  and split-face evidence, the established shading/picking matrices, and the
  midpoint inventory/placement test. The complete viewer suite exposed an
  outdated assertion expecting world-ray selection of render markers. Commit
  `c0163956b` had intentionally moved those markers to MeshView's projected
  screen-sized stroke picker. The assertion is updated to require no unscaled
  world target; the FEM marker expectation is unchanged. No production picking
  behavior was modified to satisfy that assertion.

## Completed annotation and close verification

Candidate `b90efe09e619ae67d8810f916a16f2ba2bac35c956cf5ba4e3551b461227548f`
included the annotation append changes. The viewer, midpoint placement and
component-source native tests passed. The full POKUS changed-Extrusion test,
reference-entry test, close test and five-language appearance test passed.
Changed subtractive Extrusion OK still took 6,484.49 ms; calculation was
716.548 ms and close-scene preparation 4,115.169 ms. Shading reused 1,531,743
triangles and rebuilt 39,432. Dirty Discard still took 6,300.54 ms. These
remaining multi-second actions did not meet the user's one-second target.

The close investigation found two lost reuse opportunities. Promoting a cached
Assembly deleted its native checkpoint. Also, a closed ancestor replaced its
checkpoint with each temporary publication from an edited open descendant.
Retain one checkpoint per validated native definition instead. Reuse requires
the unchanged file stamp, complete occurrence hierarchy and identical immutable
child inputs. Open documents remain authoritative. A changed native file
replaces the cache entry; changed descendants invalidate the checkpoint.

Retained View reuse separately requires the same runtime source, authored
generation, dimension allocations, complete occurrence hierarchy and immutable
source allocations. A dependency-refresh counter alone cannot prove reuse.
Only after that complete proof may the exact-reference snapshot be restamped
for the restored publication. Authoring, Undo and other session changes retain
their ordinary invalidation.

Candidate `9af5106115877d453c10012e04ce4c48aebab55edb943bba796394f25b80e5a1`
passed `pokus-discard-retained-deep-native-1210.log` and the real GUI sequence
`pokus-discard-retained-deep-1210` (34.482 seconds total). The native matrix
includes repeated open/close, refused file reservation, unsaved placement and
source-name changes, changed native-file invalidation, authored Undo, and two
successive descendant edits/discards through a closed intermediate Assembly.
The GUI checks unchanged close, background close, dirty-close Cancel and dirty
Discard. Discard completed in **297.978 ms**, with zero GPU uploads, adjacency
rebuilds, surface-batch rebuilds or reference-index rebuilds; its original
material coordinates, face identities and camera were preserved.

The first native metadata assertion used a component's private name where the
persisted occurrence contract deliberately exposes its source filename. The
test now changes the source Assembly name and checks `source_name`. The deeper
GUI case then exposed the closed-ancestor checkpoint overwrite; that failure
was fixed and added to the native regression matrix rather than waived.

## Copy scheduling and measurement correction

Immutable prepared Assembly edge packets can be copied into disjoint ranges
without changing their order, definitions or exact curves. Resize destinations
before starting a bounded group of at most four workers and join before any
bounds, reference or rendering consumer. The original serial assembly path
remains an independent serialized-output oracle. The native Assembly contract
and component-source suites pass, including forced worker execution on small
rotated, nested, changed and restored fixtures.

The two-stream intermediate candidate
`ac249ff5088ee7d1009f59dbd9f3630cc38bebfa6a54ca99b444e962b78ff4b8`
passed `pokus-material-parallel-copy-1210` with OK at 5,785.36 ms versus
6,060.36 ms with `ZIMA_SERIAL_ASSEMBLY_PACKET_COPY` on the same binary.
Both runs included timing instrumentation and the old implicit GPU digest.

Detailed first-paint timing exposed a measurement contaminant:
`ZIMA_CPP_PROFILE_COMMAND` also computed SHA-256 over all upload buffers.
That verification pass accounted for about 0.8 seconds and is absent from
ordinary application use. The same candidate without command profiling passed
`pokus-material-nohash-1210`, with complete OK at **4,992.54 ms** and the first
solid/edge paint at 650.403 ms. Removing an instrumentation cost is not an
application speedup. Earlier profiled action timings in this record and the
preceding record include this overhead whenever an upload occurred; no-upload
return/reference measurements do not incur that digest cost.

GPU digest generation now requires `ZIMA_CPP_VERIFY_GPU_UPLOAD` explicitly.
Existing digest comparison tests already enable that flag; the digest receives
its own diagnostic phase. Timing-only runs no longer activate this oracle.

The balanced four-range candidate
`7618e7687b25788edc8c1c8f3c4803b4d62138cb74242f520cf217758709e770`
passed `pokus-balanced-packet-native-1210.log` and
`pokus-material-balanced-copy-1210` (48.519 seconds total). Complete changed
Extrusion OK took **4,807.9 ms**, including the click (598.613 ms), queued
completion (4,181.99 ms) and the explicitly awaited presented frame
(27.2957 ms). Queued completion includes the first post-commit paint. This is
not a 27 ms result. The ordinary geometry, exact root/nested references,
repeated source occurrences and Undo/Redo checks all passed.

## Independent View preparation and native-only adjacency

Candidate `2d0b0a9a16ba79e5c62306401556a077b71d0df06090a6e8703556f416c34ee7`
passed `pokus-material-concurrent-viewer-1210` (45.82 seconds total). Complete
changed Extrusion OK took **4,306.85 ms**: click 628.185 ms, queued completion
3,649.4 ms and the awaited presented frame 29.2719 ms. Queued completion includes
the first post-commit paint. Root/nested exact references, all eight occurrences,
subtracted material and Undo/Redo passed. Return to the root Assembly took
171.339 ms after the unsaved change, 212.023 ms after Undo and 145.083 ms after
Redo. Original user data remained unchanged (263 SHA-256 comparisons).

Exact edge midpoint preparation now produces a privately owned tail from
read-only edges/points. For large scenes, it overlaps frame preparation and joins
before publication or picking. The independent display PickingIndex can overlap
reference preparation, with immutable mesh inputs and disjoint output storage;
it joins before confirmation callbacks. Camera-fit publication remains serial.
`ZIMA_SERIAL_VIEWER_PREPARATION` retains the ordinary serial path, and a test flag
forces these tasks on small fixtures. Native midpoint, viewer, Assembly and
component-source suites passed (`pokus-concurrent-viewer-native-1210.log`).
The midpoint oracle also verifies unchanged input records. Its intentionally
invalid-reference fixture cannot be serialized, so input preservation is checked
directly instead of relaxing serialization validation.

Selective silhouette adjacency does not consume valid native faces. When no
eligible faceted face is present, it now omits the unused coordinate-class table
and topology-exclusion preparation. Mixed/faceted scenes retain those steps;
the full adjacency oracle always retains them. `pokus-concurrent-connectivity-1210`
passed 86 cases on the actual Windows GPU with forced concurrent preparation:
every upload digest matched, and every full/selective pixel comparison had a
maximum channel difference of zero. Cases include malformed/missing identities,
mixed faces, topology edits, class split/merge and repeated/prefix/suffix changes
in the existing display-mode matrix. Benchmark executable SHA-256:
`bc390cd425f7be3a6b912424074b1f1dff47e82001095fde96fceea52882ffda`.

## Completed envelope publication

The workspace frame provider already completed an envelope traversal before
adding feature/container aliases and Body bounds. The View repeated the entire
traversal. The provider can now explicitly return a completed result, while its
ordinary default contract remains unchanged. After aliasing, only named changed
frames reinclude their exact geometric samples, in the original order and with
the original axis-only rule. All other owners retain the just-completed result
for the same mesh. This evidence is local to one invocation; no geometry-edit
cache or persisted contract is introduced. Sketch/annotation suffix publication
uses the same provider contract. A native matrix and an opt-in real GUI oracle
compare this with the original complete repeated traversal.

The standalone scalar comparison passed **1,728 byte-exact cases**, and all five
native suites passed in `pokus-completed-envelopes-native-1210.log` (viewer,
Assembly, midpoint placement, component sources and dimension layout).
Candidate `5c639eba9f26fd73e2a90a9023f57f8dc3d0e2c39a25281fdebc0f4c469e4764`
passed `pokus-material-completed-envelopes-1210` in 43.118 seconds. Complete
changed OK took **4,020.92 ms** (click 587.996 ms, queued completion 3,403.91 ms,
awaited frame 29.0137 ms). Envelope preparation took 233.049 ms versus 404.646 ms
in the preceding candidate. Geometry, repeated occurrences, exact root/nested
references and Undo/Redo passed. All eight real GUI runs in
`pokus-envelope-regression-results-1210.json` passed with the full envelope
oracle: standalone Part, immediate Part, nested Part, active Assembly and root
Sketch lifecycles, subassembly close, reference entry and appearance. Sketch
checks include successive dimension edits, permitted point movement, locked
corner rejection, private/document Undo/Redo, deletion restoration, Properties,
unchanged OK and Cancel. Their diagnostic times include the intentionally
duplicated envelope computation, so they are not ordinary-use speed measurements.
Dirty subassembly Discard took 233.552 ms with no GPU upload, reference rebuild
or body calculation. Both actual Extrusion/Revolution face picks per command
and unchanged Cancels passed. Appearance verifies Ctrl selection/batch colors
and all five languages. The 263 original-model SHA-256 values remain unchanged.

## Shared immutable edge-side records

Prepared occurrence edges repeatedly copy the same adjacent-face records and
inward direction rows when a complete Assembly scene is assembled. Use the
existing `IndexedValueVector` storage for these two arrays and compact them only
after a new occurrence packet has been completely transformed. Subsequent copies
share immutable storage. Every ordinary mutable access expands a private vector,
preserving per-side edit semantics and prior snapshots. Direction-row equivalence
compares every coordinate bit; it must not merge signed zero or different NaN
payloads. Adjacent faces reuse the existing complete-record equivalence, including
all exact supports and per-record metadata.

This changes in-memory storage only. Native JSON fields, array order, format
versions, exact geometry and transformation equations remain the same. The native
Assembly oracle retains the independent uncompressed whole-source preparation.
Added checks require shared storage in complete scene copies, isolated mutation,
unchanged serialized sources and distinct floating-point records. Nine native
suites passed in `pokus-shared-edge-sides-native-1210.log`. The Boolean split-edge
suite reached an obsolete fixture that attempted to create a new material feature
in an Assembly. It now verifies that creation is rejected without a transaction,
then seeds the existing authored cut under the same legacy-data convention as the
other Assembly profile tests. All original two-occurrence geometry, save/reopen,
regeneration and source-ownership checks remain; the corrected complete suite
passed in `pokus-split-edge-fixture-native-1210.log` (6.37 seconds).

Candidate `2dcfc76d62b591777b1725c8076b85488ccbbfc89a6a2928c52548eff01c80c5`
passed `pokus-material-shared-edge-sides-1210` (40.073 seconds total). Complete
changed OK took **3,542.51 ms**: click 569.632 ms, queued completion 2,947.35 ms
and awaited frame 25.5263 ms. Root scene preparation took 1,042.209 ms versus
1,287.904 ms in the preceding completed-envelope candidate; root edge copies
took 170.766 ms versus 251.039 ms. A second run without command profiling,
`pokus-material-shared-edge-sides-ordinary-1210`, passed in 39.423 seconds, with
complete OK at **3,876.79 ms** (578.084 + 3,270.24 + 28.4705 ms). Report both
runs rather than treating one sample as a guaranteed latency. Both verify actual
subtraction, eight occurrences, exact root/nested references and Undo/Redo.
All eight GUI runs in `pokus-edge-sides-regression-results-1210.json` passed:
five Sketch contexts, close, reference entry and appearance. Dirty Discard took
232.613 ms with zero GPU uploads and reference rebuilds. The 86-case actual-GPU
matrix `pokus-edge-sides-connectivity-1210` passed with matching upload digests
and zero maximum channel difference; benchmark SHA-256 is
`c9b50791753dbe724994524c4f42e3b07d5c4203e43c86c30006f6803ee4e38e`.
All 263 original-model SHA-256 values are unchanged. Localization coverage
passed for all five languages: 6,048 keys, 5,589 source calls, zero missing keys.

## Packed annotation suffix removal

The nested annotation update still used ordinary mutable `resize()` to remove
the reference suffix. Even an equal-size call expanded every material face
record. Add an explicit shrink-only operation to the existing indexed container;
unchanged counts retain storage, and a real shrink detaches a shared packed table
without expanding the material records. Use it for root and descendant reference
suffixes. Ordinary mutable element access retains its existing private-expansion
semantics. Tests cover unchanged counts, shared readers, real truncation, repeated
append/removal, metadata isolation, invalid growth and clearing. Build and GUI
measurements for this follow-up are recorded below. The final shrink implementation also releases unreachable packed records; a 256-edit replacement loop verifies bounded record storage and retained-reader isolation.

Candidate `0b69b7832349b6fe3627af70557c5923829b217628f0e3e69242848d7c8372b5`
passed all eleven native suites in `pokus-packed-tail-native-1210.log` (77.42
seconds). The five real Sketch contexts, subassembly close, reference entry and
changed-material confirmation passed in `pokus-packed-tail-regression-results-1210.json`.
Without the deliberately duplicated envelope oracle, immediate-Part Sketch return
took 231–244 ms, Sketch confirmation 676 ms, and unchanged Properties OK 408–410 ms.
Nested-Part return took 300–306 ms, Sketch confirmation 1,224 ms, and unchanged
Properties OK 547–550 ms. Nested unchanged exact-reference updates now take
1.43–1.48 ms; the earlier ordinary mutable resize cost approximately 510 ms.
Changed-material OK measured 4,219.31 ms (628.561 + 3,562.5 + 28.2556 ms).
This sample is slower than the two previous 3.54/3.88-second runs and remains
above the requested target. Do not extrapolate the annotation improvement to
changed-material confirmation.

## Selective Part annotation extraction

Extracting a small Sketch suffix still copied the complete calculated Part mesh
and then removed its material. Nested extraction cost 142–148 ms per update.
Copy only the Sketch-owned display and exact-reference records, preserving their
order, coordinate values, frames and assembly-packet evidence. A native oracle
retains the independent previous full-copy/filter implementation. Its matrix
covers calculated Feature Sketches and authored fallback Sketches, flat/indexed
faces, changed and removed Sketches, source immutability and repeated descendant
Undo/Redo scenarios. This changes neither authored geometry nor Sketch equations.

Native checks passed in candidate
`7b5c14a7820fafff3ff7498d250aa7fe013f7a5b5570b75701fa769ac93486d0`:
all eleven suites in `pokus-common-command-native-1210.log` (74.79 seconds),
including the selective extraction matrix, bounded packed-record storage and
repeated descendant annotation updates. All five real-GUI Sketch contexts passed
in `pokus-common-command-rest-results-1210.json`: standalone Part, immediate and
nested active Part, active subassembly and root Assembly. These checks include
successive native dimension edits and dragging, exact rectangle equations,
private drafts, unchanged OK, deletion, Undo/Redo and reference equivalence.
Immediate-Part confirmation measured 771 ms and nested-Part confirmation 1,106 ms.
Do not claim an extraction speedup from this change: the complete descendant
extraction phase still measured about 140–235 ms in the nested sample. Intentional
camera alignment remains included in the 1.10–1.35-second Sketch entry figures.

## Common command scene retention

The expanded command inventory on the complete POKUS fixture exposed an old
`dimensions.empty()` guard in several otherwise established retained-input paths.
Passive native placement dimensions from subassemblies made the guard false.
The baseline nested-Part Point opened in 5,712 ms; three coordinate edits took
4,387, 4,395 and 4,538 ms. Axis, Plane and 3D Curve opened in approximately
5.8–6.4 seconds. Mirror/Pattern also republished the complete Assembly.
The nested-Part inventory opened 28 commands and reported one unavailable action;
all Cancels preserved exact material and document state with no body calculation.

Reuse the existing native-dimension predicate already used by Feature, Extrusion,
Revolution and Sketch, and require no active construction-dimension inspector.
Apply it to construction, sweeps/Loft, edge treatments/Shell, shaft thread,
derived copies and five surface commands. Keep every other history, visibility,
rollback, occurrence, source generation and publication guard. Component-placement
preview guards are deliberately unchanged: their moving mate dimensions have
different inputs. No solver, placement contract, UI text or format changes.
Extend the real-GUI complete-scene dimension oracle to construction commands.
Candidate `7b5c14a7820fafff3ff7498d250aa7fe013f7a5b5570b75701fa769ac93486d0`
passed the core nested-Part inventory (28 commands, 95 timed actions, maximum
612 ms), modeling (six enabled commands, maximum 418 ms), surfaces (seven,
maximum 322 ms), and mechanical commands (nine, maximum 725 ms). Nested Point
opened in 300 ms; its three coordinate edits took 201, 217 and 199 ms. Axis,
Plane and 3D Curve opened in 283, 250 and 334 ms. Retained actions published no
base scene and performed no GPU material upload or reference rebuild.

Core inventories also passed in the active subassembly (12 commands, maximum
733 ms), root Assembly (12, maximum 974 ms) and standalone Part (28, maximum
235 ms). Unavailable actions are reported explicitly; these are command opening,
preview editing and Cancel measurements, not committed-material calculation.
Every Cancel retained exact material, document state and camera, and the complete
inventory performed no body calculation. The separate full-scene oracle then
rejected the candidate: a new construction Point's numeric X offset appeared in
the complete scene but was absent from the retained overlay. The wire-only
construction carrier does not generate application-owned parameter dimensions.
Use the established complete-scene annotation generator for this retained layer,
including active-Part Body frames and active-Assembly occurrence frames. Do not
replace its dimensions with the incomplete carrier. Candidate
`d9f8f0174e048547a11221c3fd8a811dec72848156d78a61703c3c1f4778ddb6`
passes the complete nested-Part command oracle (28 available commands), plus
construction Point in the active subassembly and root Assembly. Results are in
`pokus-construction-oracle-results-1210.json`; complete runs took 313.233,
58.194 and 47.188 seconds respectively. The Part's retained Point contains all
three complete-scene dimensions; Axis and Plane contain four and three. The
Assembly Point retains the same two dimensions as its established complete
scene. Opening the nested-Part Point took 289 ms and its three initial coordinate
edits 194, 199 and 212 ms. Deliberate full-scene oracle refreshes are verification
costs, not ordinary interaction timings. Geometry, dimensions and Cancel state
passed equivalence checks; fast opening alone was not accepted as sufficient.

## Sheet command follow-up

The expanded inventory found remaining complete-scene publications in new Flat,
Bend, Line Bend, Sheet Profile, Sheet from Body and other sheet commands. The
first five opened in 5.78–7.25 seconds. Extend their existing transient-preview
paths with the same source, root, occurrence, history and publication proof.
Preserve normal rollback and changed-source publication. Owned Flat/Bend/profile
Sketches consume the established private Sketch layer; no placement solver,
reference equations or native persistence changes are involved.

The initial sheet inventory stopped at FORM's expected native Part picker: the
fixture did not answer it. This was a test-driver omission, not an application
crash. The driver now supplies a real factory definition and checks that the
picker accepted it. The `d9f8f017...` candidate opened all 13 sheet commands and
preserved material/document state on Cancel. Sheet from Body, Flat, Bend, Line
Bend, Sheet Profile and Sheet Revolution opened in 264–355 ms; their numeric
preview edits took 83–235 ms. FORM's 1,146 ms opening includes the native picker
and actual factory-file loading. Twisted Sheet still took 2.48 seconds to open:
its empty-reference branch bypassed the retained-input callback and invalidated
reuse for subsequent edits. That branch now retains the proven input and clears
its retired transient dimensions.

The complete-scene oracle passed Sheet from Body, Flat, Bend and Line Bend, then
rejected Sheet Profile: its five dimensions had identical geometric values but
the retained direction label lacked the complete scene's localized prefix.
Publish retained Sketch-owned dimensions through the existing shared label
localizer. Do not waive this mismatch as a timing-only concern. Candidate
`0620a9581b7b040b6598f70ebcd9e5d82f6b42d58c38efae94fcc9e6182437dc`
passes all 13 complete-scene dimension and preview-wire comparisons before
Sketch authoring (`pokus-sheet-oracle-followup-1210`). Its ordinary inventory
contains 56 timed actions with no base publication or GPU material upload.
Twisted Sheet opens in 244 ms; all other openings except FORM are below 426 ms.
FORM takes 1,248 ms including its native file picker and actual factory-file load.

Flat, Line Bend and Sheet Profile owned-Sketch drawing, return, reentry and Cancel
also pass (`pokus-sheet-owned-followup-1210`). Sheet Profile's second drawing
click takes 139 ms and its two returns 388/386 ms, with no base publication or
GPU material upload. These owned-Sketch entry timings exclude the intentional
camera animation; the separate complete Sketch-context matrix includes it.
The after-authoring wire oracle passes Flat and Line Bend, then reports changed
Sheet Profile preview identifiers. Its established generator creates new private
child identities on every preparation; investigation is pending, and this result
is not recorded as equivalence success.

The existing Sheet Profile and Bend attachment GUI contracts pass (12.50 and
64.44 seconds). Two further GUI checks exposed assumptions that dimensions and
operation axes must reside in the base mesh. Tests now inspect the public combined
dimension source and transient context, while retaining their equation and
identity checks. Twisted Sheet additionally exposed a real missing occurrence
identity in retained Part command dimensions: its direction editor rejected the
otherwise correctly displayed label. Assign the active occurrence at command
publication, matching the complete-scene path. Verification of this correction
and the remaining sheet contracts is pending.

All five native sheet suites passed in `pokus-sheet-native-1210.log` (50.96
seconds): sheet-cut wire preview, Bend side attachment, Sheet Revolution anchor,
bending tools and Sheet Profile. Existing sheet UI contracts will additionally
verify affected attachment, correction and persistence behavior.

## Operation-local repeated Part annotation reuse

The same Part's Sketch annotations were extracted separately for every repeated
occurrence, including occurrences in repeated subassemblies. A synchronous
publication now keeps a private extraction table keyed by the exact authored
document address and shared immutable calculated snapshot. Only the small
annotation packet is reused; each occurrence retains its normal transformation,
identity and order. The table is discarded before the next publication, so
authored edits and Undo/Redo cannot reuse an earlier definition. Distinct
occurrence-specific source snapshots remain separate. Native oracle checks cover
those distinctions and count one extraction for two repeated rotated branches.
The annotation native suite passes in `pokus-repeated-annotation-native-1210.log`
(0.43 seconds), including the exact prior extraction oracle and input-isolation
matrix. Candidate `702a1e03366734a1e927eca286d57e00e966d0a8ade0c02ec82c6d94ca26d07b`
passes both immediate and nested Part Sketch GUI matrices in
`pokus-reference-parallel-results-1210.json`. Second rectangle clicks take
137/137 ms. Successive existing-dimension confirmations take 398/400 ms in the
immediate Part and 872/958 ms in the nested Part. These figures do not isolate
the extraction table's contribution; the tested nested publication reports one
extracted Part and no same-pass reuse. Its extraction phase ranges from 100 to
312 ms. Do not claim a representative repeated-Part speedup from this run.

## Concurrent exact reference preparation

For a changed large Assembly, prepare its root analytic supports concurrently
with the changed nested packets. Both branches read immutable current native
inputs, own separate output storage and use the same scalar transform order.
Join before publishing any Qt state or exposing the completed snapshot. Small
scenes retain the serial path. Compare ordinary and forced-serial end-to-end
confirmation on the same candidate; run the existing serialized exact-reference
oracle in both modes. Both native modes pass in
`pokus-parallel-reference-native-1210.log` (0.45 seconds). Candidate `702a1e033...`
passes changed-material GUI confirmation, exact occurrence checks and Undo/Redo
in both modes. Ordinary concurrent confirmation takes 3,738.89 ms versus
3,925.82 ms with serial reference preparation; click, event completion and final
frame are included. Concurrent exact-reference preparation takes 242 ms for the
changed publication. The comparison is one sample per mode, not a universal
performance guarantee. Both remain above the requested one-second target.

## Native completed frame handoff

The native Assembly publisher has already completed annotation envelopes from
the current actual geometry. Active-Part presentation then repeats those same
passive-object calculations. Explicitly pass completion evidence only with the
existing native-root publication proof. The active document still supplies its
authored frames: all active authored frames are reset before including their
actual geometry. Even equal origins and axes are insufficient evidence: native
frames may contain rotated source envelopes or accumulated Body bounds that the
active-document path intentionally replaces. Preserve alias processing and the
independent full-preparation oracle. Surface filtering invalidates the evidence;
ordinary callers, previews and subsequent overlay updates retain the full path.
No persisted cache or rotated-AABB substitute is introduced.

Also avoid allocating copied owner/key strings for ordinary non-Boolean,
non-Fillet/Chamfer edge sides while constructing boundary ownership maps.
The native matrix compares the prior algorithm for ordinary, nested Boolean,
malformed and multiple-parent ancestry, duplicate sides, explicit owners and
packed/unpacked records. Build and end-to-end verification are pending.

Candidate `8dba653e549238352ea306e3d60e7606180c69577695ae7c94e599aa81f0894e`
passes both native suites (`pokus-native-frame-native-1210.log`, 2.92 seconds),
but its complete-frame GUI oracle rejects the initial equal-axis shortcut.
That candidate is not accepted. The correction always resets every active
authored frame and reuses only passive native bounds. Corrected candidate
`3d804fad1bf675d9aa5fa9360a1961c389eae085e550e1796db5988fa7df4891`
passes `pokus-active-frame-reset-oracle-1210`: exact full object-envelope
comparison during changed subtractive Extrusion confirmation, Undo and Redo,
plus the existing geometry/reference checks for all eight source occurrences.
The oracle deliberately repeats the full preparation and is not a timing run.
Ordinary confirmation on that same candidate takes 3,741.49 ms in the active
Part of POKUS (611.269 ms click handler, 3,105.21 ms event completion and
25.0102 ms final presented frame). The matched standalone Part takes 639.999 ms
(580.821, 47.7002 and 11.4771 ms respectively). Both create the same subtractive
Extrusion in the same source Part and verify the resulting geometry, all eight
Assembly occurrences and Undo/Redo. The additional Assembly publication cost
is approximately 3.10 seconds in this pair. These are changed-OK timings, not
command-opening timings; the object-envelope oracle is disabled in this pair.
Results: `pokus-part-assembly-ok-results-1210.json` and the individual
`pokus-active-frame-reset-ok-1210` / `pokus-standalone-matching-ok-1210` runs.

Candidate `3d804fad...` also passes the after-authoring owned-Sketch wire and
dimension oracle for Flat, Line Bend and Sheet Profile (98.377 seconds). The
oracle allows a one-to-one renaming only of newly generated private Sheet
Profile preview child UUIDs; persisted identities and all other serialized
fields remain exact, with the established geometric tolerance unchanged.
Sheet State passes (11.741 seconds), including the Twisted Sheet L/R editor
and real tilted-cone fixture. The fixture is copied into the private working
directory at its expected relative path, without changing factory files.
FORM passes (49.114 seconds), the real Sheet Profile interface passes all five
language checks and the complete-scene oracle (53.555 seconds), and the Part
reference-entry matrix passes (38.551 seconds). These are whole-test durations,
not individual interaction times. Records are under
`pokus-sheet-*-complete-1210` and `pokus-reference-complete-1210`.

Two additional existing GUI tests remain unresolved: Profile on Sheet reports
zero Bend position annotations after opening Properties, and Flat End
Correction reports that the generated Flat did not open its own Properties.
Both failures reproduce on the pre-optimization installed binary
`c6ed2c27c638adce9806e7307af6ca61967b588b741d64f2bdf8de22f9e59ce4`
with the same private fixtures and messages (2.625 / 2.454 seconds). They are
not demonstrated regressions from these optimizations, but are not passes.
Keep their fixture/contract investigation and applicable release gates open.
See `pokus-sheet-baseline-followup-gui-1210.log` and the baseline result folders.

Changed-material confirmation remains under investigation. The one-second
target is not met. Final candidate and release verification are pending;
these results do not certify a Windows release. Linux execution remains unverified.


## Preserve packed references through transient layers

Candidate `0fd6890e567aa66edd6e687d070bd9862bb554a0eabc0ac9951e0b7862c15e82`
fixes the remaining expansion in `CommandReferenceLayer`: retiring an unchanged
prefix used mutable `resize`, and appending even an empty suffix used mutable
iterators. Use the existing packed `truncate` and complete-record append paths.
The material reference packet retains 71,675 indexed records instead of expanding
to 1,577,435 records during annotation publication. No reference is omitted.

Both actual viewer GUI contracts pass: scene annotations (nine mode/edit cases,
2.488 seconds) and command references (36 cases, 1.989 seconds). They now also
assert packed-base preservation after append and retirement, while retaining
existing pixel, geometry, native-frame, identity and picker-order checks.
`pokus-packed-layer-results-1210.json` also records passing changed-material OK,
reference entry and subassembly-tab contracts on this exact candidate.

Reference entry takes 3.64–10.25 ms to write the row and 136–172 ms through its
completed paint. Actual unchanged subassembly close/return takes 234–250 ms
in the reported warm cycles; dirty Discard takes 267 ms. All retain their
geometry, camera, occurrence identity and no-implicit-calculation checks.
Changed-material OK takes 4,020.23 ms (714.47 ms click, 3,279.71 ms events and
26.0532 ms final frame). This single sample does not demonstrate a changed-OK
improvement over the preceding 3,741.49 ms sample. The fixed annotation-reference
phase drops from 225.405 ms to 0.051 ms during initial publication; that phase
measurement is not an end-to-end changed-OK speedup claim.

## Existing sheet GUI fixture contract corrections

The two failures above also occur in the pre-optimization binary. Profile on
Sheet creates an unattached Bend, but its Properties correctly suppresses the
preview until the required attachment references resolve. The fixture now
creates its rotated Flat first and attaches the Bend with the public operation;
its independent plane/dimension, reference entry and material checks remain.
Flat End Correction attempts to edit a still-bound Profile child's Sketch;
these children intentionally expose extent-only editing. Its fixture now uses
the public Explode operation before independent Flat correction, and asserts
that both the generated Flat and its Sketch retain their identities. The
separate Sheet Profile GUI contract retains coverage of bound-child restrictions
and extent editing. Neither failure is waived or its assertions disabled.
These corrected fixture results must pass before their gates are closed.


Candidate `cfa34606e0698d80ff07027ef25b82af3bd63771e77ccb459fbc0240fd745672`
passes the corrected Profile on Sheet GUI test (5.298 seconds) and all four
Flat correction cases with successive numeric edits, Cancel, save/reopen and
Undo/Redo (20.491 seconds). This closes the two fixture failures recorded above.
The candidate also preserves packed adjacent-face records during exact surface
frame conversion, applying the existing transformation once per complete record.
The changed-Extrusion GUI oracle again passes all root/nested exact references,
supports, sides, occurrences, object envelopes and Undo/Redo (44.515 seconds).
Ordinary changed OK is 4,019.50 ms, essentially unchanged from the preceding
sample; no additional end-to-end speedup is attributed to that small change.

Immediate and nested Part Sketch lifecycle matrices pass on this candidate
(55.813 and 61.375 seconds total). These use actual Qt mouse/key interaction,
independent rectangle equations, successive corner dragging and driving-value
edits, private Undo/Redo, changed and unchanged confirmation and cancellation.
Unchanged existing Properties OK is 466/670 ms with no base publication,
GPU upload, reference rebuild or OCCT calculation. The protected source
inventory remains byte-identical: 263 files, 133,785,863 bytes. Localization
validation passes all five languages, 6,048 keys and 5,589 source calls, with
no missing keys. No user-visible text changed in this optimization.

## Final local candidate acceptance

The same `cfa34606...` GUI candidate passes the reference-entry matrix
(39.387 seconds), appearance/publication oracle (15.070 seconds), and bound
Sheet Profile editing/Explode contract (13.533 seconds). Together with the
corrected independent-Flat fixture, both bound and independent editing paths
remain covered. Records: `pokus-final-followup-results-1210.json` and the
individual `pokus-final-followup-*` result directories.

All 11 selected native regression suites pass in 57.06 seconds: dimension
layout, midpoint placement, viewer contracts, component sources, Assembly
contracts and annotations, cache storage, exact reference transforms, thin
feature wires, edge treatment and Boolean split edges. The recorded log is
`pokus-final-native-1210.log`. These complement the earlier exact serialized
and actual viewer/Sketch interaction matrices; they do not replace them.

The local candidate is accepted for user testing. Ordinary reference entry
and unchanged returns remain below one second in the recorded large Assembly;
changed material confirmation remains approximately four seconds. The latter
is an explicit remaining limit, not a completed one-second target. Signed
Windows packaging and public-download acceptance are separate pending gates.
Linux execution remains unverified.
