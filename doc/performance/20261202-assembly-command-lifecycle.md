# Assembly command lifecycle latency

## Scope and measurement

The requested target is at most one second to open a command with its preview
and reference entry usable, and at most one second to close it without changes.
This is a target, not a claim that the current implementation meets it.

The Windows GUI benchmark uses the isolated `ZE0064-0000-0000.asmz` project copy
under `build/verification/assembly-performance/ZE-CAD-01`. The scene contains
1,228,282 triangles. The viewer is 845 by 742 logical pixels at device ratio 1.5
on an NVIDIA RTX PRO 5000 Blackwell laptop GPU, driver 596.58. The user's separate
CAD instance remains open. Timings include event delivery, deferred dialog
destruction, scene restoration and completed OpenGL painting. Background work
is drained before each timed operation. Native document state, camera, triangle
count and body calculation counters are checked as applicable.

## Baseline

| Complete operation | Time, ms |
| --- | ---: |
| Assembly load through first displayed frame | 118179 |
| Construction Point open | 41555.7 |
| Construction Point Cancel | 22459.4 |
| Feature open | 44880.1 |
| Feature Cancel | 32662.0 |
| Feature Point shortcut open | 57780.5 |
| Feature Point shortcut Cancel | 40253.7 |
| Open component source Part in a new tab | 83129.2 |
| Return to Assembly | 35995.9 |
| Open already open component source Part | 7637.25 |
| Return to Assembly again | 37268.8 |

Evidence: `build/assembly-command-before.out.log` and
`build/assembly-command-before.err.log`. These measurements are single runs,
not statistical estimates. Construction preview error detection was missing
from this baseline and has been added to the next run; opening the dialog alone
does not prove that its preview is usable. Tab camera preservation also has a
new explicit check. Pattern Properties had no measured pre-change baseline.

Tree preparation repeatedly took 11–18 seconds, appearance preparation 4–11
seconds and source hydration 44 seconds. Feature dialog construction itself
took approximately 50 ms; its repeated whole-scene preparation dominated.

## Changes under verification

- Reuse occurrence style paths while their Assembly runtime identity and data
  generation remain valid; continue resolving current authored styles.
- Build Tree reference indices on demand only when a displayed row needs them.
- Retain the unchanged base scene during a new top-level Assembly Feature
  command, guarded by source identity/generation and viewer publication revision.
  Changed inputs and unsupported contexts use the established full path.
- Avoid constructing a material input scene for reference-only Feature previews
  that do not consume it.
- Promote an already hydrated ordinary Part into an editable tab only after
  checking path, document identity, file timestamp and file reservation. Stale
  cache entries and Family variants keep the ordinary native loading path.
- Share the private Pattern command's immutable source map and reference packet
  between callbacks instead of copying them into each callback.
- Remember the outgoing camera before opening a component source tab.

The focused source-opening test passed (0.33 s), including the warm path without
native reading or body calculation, failed file reservation, invalidation after
a disk edit, authoritative unsaved source changes, nested/derived occurrence
identity and delayed-read context races. The existing delayed-read fixture now
explicitly invalidates the cache before testing a read callback; otherwise a
valid cache hit correctly bypasses that callback. Tree reference (0.18 s),
appearance command (0.39 s) and translation catalogue (28.05 s) gates also passed.
Evidence: `build/assembly-source-cache-gate.log` and
`build/assembly-command-native-gates.log` (the latter records the initial fixture
failure before that correction as well as the three passing gates).

Seven GUI gates passed in 72.86 s: Pattern exclusions, planar Pattern, Assembly
history cursor, source refresh, visibility, presentation and five-language
Assembly modes (`build/assembly-command-gui-gates.log`). The additional reference
tools GUI check passed all four reference shortcuts and Cancel while retaining
the Assembly material-authoring restrictions and ordinary Part tools
(`build/assembly-reference-tools-after.out.log`).

## First post-change large-Assembly run

| Complete operation | Before, ms | After, ms |
| --- | ---: | ---: |
| Assembly load through first displayed frame | 118179 | 104765 |
| Construction Point open | 41555.7 | 23820.2 |
| Construction Point Cancel | 22459.4 | 10093.6 |
| Feature open | 44880.1 | 17754.6 |
| Feature Cancel | 32662.0 | 1666.99 |
| Feature Point shortcut open | 57780.5 | 17270.8 |
| Feature Point shortcut Cancel | 40253.7 | 1765.1 |
| Pattern open | Not measured | 20829.9 |
| Pattern Cancel | Not measured | 13479.8 |
| Open component source Part in a new tab | 83129.2 | 8840.93 |
| Return to Assembly | 35995.9 | 14675.3 |
| Open already open component source Part | 7637.25 | 2189.94 |
| Return to Assembly again | 37268.8 | 14959.7 |

The run passed native state, camera, material triangle count, zero body
calculations and Construction preview error checks. Feature opening and Cancel
now publish zero base scenes and upload no base GPU geometry. Other commands
still republish once. Tree preparation fell to approximately 33–38 ms. Source
opening is approximately 89% shorter, but the one-second target remains unmet.
Feature reference preparation still takes about 5.8 s and reference-selection
setup about 9.4 s. Construction preparation consumes about 12.7 s. These phases
need further attribution; their complete elapsed times must not be presented
as measurements of an individual helper.

Evidence: `build/assembly-command-after.out.log` and
`build/assembly-command-after.err.log`. These are finite single-run observations
under the conditions above. No new user-facing text or persisted format is
introduced by these optimizations. Linux execution is not yet verified.

## Root occurrence lookup

Feature opening installed Projection and Wrapping controls, each asking for the
active occurrence. The lookup rebuilt the full Assembly scene and searched its
material leaves even when the requested document was the active displayed root.
That root has the empty occurrence path and cannot be discovered among leaves.
The lookup now returns this known root path directly. Nested/ambiguous Part
lookup retains its previous path. No placement solver or persisted reference
contract changed.

Three gates passed in 36.35 s (`build/assembly-occurrence-context-gates.log`):
the Assembly reference-curve native fixture, Assembly curve GUI and Projection
GUI. Assembly GUI exercises Projection and Wrapping creation, actual face
selection, inspection, previews, Cancel and unchanged OK with no calculation.

The subsequent large-Assembly run passed all lifecycle checks. Feature opening
took 10756 ms and its Point shortcut 10235 ms. The newly separated setup phases
were 4.803 ms for showing the dialog, 0.517 ms for Projection controls, 0.219 ms
for Wrapping controls and 398.847 ms for reference entry. Reference preparation
still took 7545.451 ms. Whole-operation timings varied between runs (including
unchanged paths), so these are observations rather than statistical bounds.
Evidence: `build/assembly-command-root-context.out.log` and `.err.log`.

A bounded new-Point overlay and move-only transfer of its prepared reference
packet are now under verification. The material scene remains owned by the
viewer while the private Point changes. Source identity/generation, editing
context and base publication must still match. Any real publication supersedes
the overlay; invalidation, existing edits and unsupported contexts retain the
full scene path. Appearance style replacement also uses the exact contiguous
prefix range of its sorted maps instead of rescanning all other occurrences.
These later changes have not yet been included in the measurements above.

## Point overlay verification

The focused Assembly curves GUI passed in 5.54 s, plus its native fixture in
0.64 s (`build/assembly-point-overlay-gates.log`). New Point creation retained
the material packet while successive numeric edits moved its one private marker.
Explicit base publication invalidated retention and restored the full path.
Cancel preserved the document, camera and material; OK, Undo/Redo and native
save retained the final coordinates. The first test attempt used the generic
placement field names instead of the Construction dialog's actual field names;
correcting the test required no change to coordinate behavior.

The complete large-Assembly lifecycle passed again with zero body calculations
and unchanged native state after Cancel (`build/assembly-command-point-overlay.out.log`
and `.err.log`). Point opening took 13228.8 ms and Cancel 1350.64 ms; neither
republished material or uploaded GPU geometry. Source opening took 4271.32 ms,
and reopening its existing tab took 1927.86 ms. Feature opening still took
11708.8 ms, Pattern opening 21258.6 ms, Pattern Cancel 11125.5 ms, and returning
to the Assembly 14321.1–15845.3 ms. The one-second target remains unmet.
These single-run observations include appearance prefix-range reuse; they do
not include the subsequent exact-face transformation reuse now under test.

## Exact reference preparation and retirement

Consecutive face tags can now reuse their already transformed analytic,
contour and bounded exact supports when owner, semantic key, occurrence and all
three source pointers match. Tag metadata is left untouched. Reuse resets at
the display/original packet boundary. The Assembly contract passed in 0.84 s
(`build/assembly-surface-frame-native.log`), including two nested occurrences,
three successive placements, independent quarter-turn equations, separate
original contour metadata, and changed exact support under the same topology
label. Exact point, derivative and normal samples are checked to 1e-9.
The synthetic kernel prism supplies its own exact planes because that fixture
does not pass through the document's exact-support capture step.

Within an unchanged new top-level Point command, subsequent previews reuse the
private resolved upstream packet and call the existing single-object resolver.
The pending Point's own references are removed from that packet. Generation,
runtime identity and scene publication guards invalidate reuse. The GUI gate
passed in 6.01 s plus its 0.63 s native fixture
(`build/assembly-point-retirement-gates.log`), including repeated numeric edits,
two actual component-point mouse selections/replacements, comparison with full
Assembly resolution, publication invalidation, Cancel, OK, Undo/Redo and native
save. The test now uses the reference text column, rather than the type column,
and a unique output filename so repeated runs do not request file overwrite.

Closed Point/Feature commands transfer large unused reference packets to an
owned worker for destruction after all borrowing command callbacks are cleared.
The worker accesses no document, viewer or widgets. Small packets remain on the
ordinary path. This avoids blocking the restored UI on deallocation; it changes
neither reference lifetime during the command nor model calculation semantics.
The subsequent full lifecycle passed (`build/assembly-command-reference-reuse.out.log`
and `.err.log`): Point 15375.4 ms / Cancel 1338.47 ms, Feature 9296.74 ms /
Cancel 1421.81 ms, Point Feature 8198.81 ms / Cancel 1483.88 ms, Pattern
20631.2 ms / Cancel 11978.9 ms. These finite observations varied between runs;
they do not establish an isolated speedup from exact-face reuse. Point's first
reference preparation still dominated, although later private previews used
the retained packet.

## Published input references and prior-scene connectivity

An ordinary top-level Assembly with no Assembly-owned constructions, Sketches
or cuts can supply its already published input packet to new Point/Feature
commands. The guard checks document, generation and base-scene publication.
Exact source supports receive the same existing occurrence-frame transform as
the full drawing-reference path. Existing definitions, rollback, nested editing,
source changes and unrelated viewer publications retain the full path.

The complete serialized reference packet equals a full recomputation in the
nested surface-frame matrix. Native Assembly and actual mouse-selection GUI
gates passed in 7.96 s (`build/assembly-prepared-reference-gates.log`).

The viewer additionally retains one previous silhouette connectivity packet.
Reuse compares every vertex-address class, triangle index, face run and topology
signature; coordinates, normals and GPU vertices are still freshly prepared.
The imported-body GUI checks alternating scenes against a forced full rebuild,
including GPU byte equality, actual candidates and saved camera state
(`build/adjacency-prior-scene.out.log` / `.err.log`). Across the existing repeated
placement matrix, 21 reuses and 14 builds produced zero framebuffer-channel
difference. This is a bounded in-memory cache, not persisted geometry.

Imported original face colors now collect authored group membership once,
preserving group order and precedence. The appearance contract passed in
0.34 s (`build/appearance-import-membership-gate.log`), including 2048 imported
colors and overlapping authored groups.

The next quiet large-Assembly run passed with zero body calculations and
unchanged native state after Cancel (`build/assembly-command-prepared-reference.out.log`
and `.err.log`). End-to-end times include the presented frame:

| Operation | Time, ms |
| --- | ---: |
| Open Point | 1842.32 |
| Three successive Point coordinate edits | 1427.16 / 1402.42 / 1430.83 |
| Cancel Point | 902.282 |
| Open Feature / cancel | 5147.09 / 1508.73 |
| Open Point Feature / cancel | 4444.47 / 1341.48 |
| Open Pattern / cancel | 20319.6 / 11372 |
| Open component source / return | 4535.09 / 11719.3 |
| Reopen existing source tab / return | 1732.48 / 12783.5 |

Point and Feature operations performed no base publication or GPU upload.
Every return to the Assembly restored prior adjacency without rebuilding it;
the first source opening built adjacency and its later reopening reused it.
The one-second target is reached only by Point Cancel in this run. Subsequent
work on duplicate numeric notifications, lazy copy sources and new-copy scene
retention is not included in these numbers and remains under verification.

## Copy command lifecycle and duplicate notifications

New top-level Assembly copies now retain the unchanged component scene while
showing the private Origin as an overlay. Explicit axis/plane entry first
publishes the pickable Origin. Existing edits, nested contexts, source changes
and real scene publications retain the complete input-scene path. Available
source labels and source selection remain eager; isolated component geometry
is prepared only for a selected or inspected source, from the same private
document snapshot. Reference filtering caches occurrence availability without
changing accepted identities or traversal order. Large command reference
packets are retired after closing and clearing all borrowed command callbacks.

Pattern exclusion and planar-path GUI contracts passed in 21.78 s and 23.38 s;
Assembly curves/Point GUI passed in 5.39 s, plus the 0.73 s native fixture
(`build/assembly-lazy-pattern-gates.log`). Construction Properties no longer
connects numeric placement fields a second time after the shared section has
already notified it. The unit-input matrix passed in 51.88 s
(`build/construction-preview-count-gate.log`): Point, Axis and Plane each publish
exactly one preview for two successive edits of all three coordinates, absolute
rotations and constrained corrections. The first test omitted the constrained
DOF state required to enable correction fields; the corrected fixture applies
that state. Production enablement and the shared placement code were unchanged.

The next complete quiet lifecycle passed (`build/assembly-command-lazy-pattern.out.log`
and `.err.log`): Pattern opening 6914.27 ms, Cancel 1169.94 ms, each with zero
scene publications or GPU uploads. Compared with the immediately preceding
run, these are 20319.6 / 11372 ms. Point opening was 2242.18 ms, successive
coordinate edits 1163.75 / 1234.91 / 1231.03 ms and Cancel 965.049 ms. Feature
opening was 5371.89 ms, Cancel 1515.37 ms; Point Feature 4689.29 / 1504.7 ms.
First source opening was 3794.55 ms, existing-tab opening 1660.96 ms, Assembly
returns 11656.1 / 11669.4 ms. Finite run-to-run variation remains visible.
These observations exclude the subsequent borrowed dialog packet, narrowed
empty reference-Feature carrier and large-scene retirement changes.

Localization review for these performance changes found no new or changed
user-facing strings. Existing five-language command labels, status messages,
reference controls and errors are reused; added timing and assertion text is
development-only.

## Reference carriers, retirement and unchanged materials

Assembly Feature Properties borrows its command-owned reference packet instead
of making another complete copy. The packet outlives the dialog and all of its
callbacks. A new empty Point/Axis/Plane Feature carrier passes only its authored
placement references to the existing resolver; populated profiles and other
editing contexts still use their complete inputs. The actual GUI matrix clears
the initial three reference rows, edits position and rotation, compares every
Origin axis with a forced full-scene resolution and cancels without material
calculation. It passed in 3.35 s (`build/assembly-reference-carrier-gui.out.log`).

Large outgoing viewer packets and their CPU picking indices are retired on the
existing owned worker path. The incoming surface-source cache is installed
after retirement. A regression publishes 65,536 outgoing points, switches to a
mixed solid/surface scene while surfaces are both visible and hidden, and
repeats visibility changes while checking geometry and exact support identity.
Unchanged complete material style inputs now retain the prepared surface
batches. Actual rendering checks compare identical pixels and operation counts,
then change material inputs and the geometry independently to verify cache
invalidation. The focused presentation gate passed in 1.84 s
(`build/assembly-pattern-material-gates.log`).

New Assembly Pattern/Mirror preparation can consume the ordinary published
reference packet. Its provider runs after source refresh and checks the same
document, source-generation and publication guard; stale inputs fall back to
the existing scene preparation. The command still owns its filtered snapshot.
Native tests compare the complete serialized reference packet with full scene
preparation, then move a source occurrence and verify stale-publication rejection.
The derived-copy command suite passed in 3.90 s
(`build/assembly-pattern-prepared-native.log`). Pattern exclusion and planar-path
GUI checks passed in 21.27 s and 23.25 s respectively.

The broader Feature checks exposed outdated fixture assumptions: empty profile
planes can use the transient context channel, command axis endpoints appear at
the pointer rather than all at once, and the type selector now contains ten
entries including projection/wrapping relief and planar surface. Those assertions
have been updated to exercise the actual rendered context and pointer-based
selection. The complete axis GUI rerun passed in 20.28 s; the broader Feature
rerun subsequently passed in 71.96 s, together with Assembly refresh (3.38 s)
and refresh-scope GUI checks (10.92 s), in
`build/appearance-metadata-lifecycle-gates.log`. The initial failing runs are
retained in the corresponding build logs.

The Part appearance path also rescanned all previously appended imported face
groups. Its equivalent membership optimization preserves authored order,
overlaps and precedence. Native open-Part/closed-occurrence comparison passed
with the appearance command suite in 0.36 s (`build/assembly-part-colors-gates.log`).

The complete quiet large-Assembly run passed
(`build/assembly-command-reference-carrier.out.log` and `.err.log`):

| Complete operation | Time, ms |
| --- | ---: |
| Point open | 1827.42 |
| Point coordinate edits | 753.624 / 711.022 / 709.601 |
| Point Cancel | 597.644 |
| Feature open / Cancel | 2212.53 / 654.689 |
| Point Feature open / Cancel | 2054.90 / 626.785 |
| Pattern open / Cancel | 4294.95 / 666.538 |
| First source tab / existing source tab | 962.568 / 757.228 |
| Return to Assembly | 11901.1 / 11583.7 |

All four commands and their cancellations performed zero base publications,
GPU uploads, adjacency builds and surface-batch rebuilds. Source transitions
published/uploaded once; the first source opening built adjacency and subsequent
transitions reused cached adjacency. No modeling calculation ran; cancellation
preserved native document state, camera and triangle count. The one-second
target remains unmet for opening these commands and for returning to Assembly.
These timings include the Part color-group lookup fix, but exclude the subsequent
appearance metadata-commit change and the new requested appearance lifecycle work.

## Appearance lifecycle and remaining dependency cost

Part appearance confirmation now uses the existing metadata transaction and
shares immutable calculated boundaries with Undo/Redo. Native appearance tests
check the exact boundary allocation as well as geometry, physical properties,
face groups and persistence; they passed in 0.58 s. The GUI retains its published
scene only while runtime identities, source generations, active occurrence and
publication remain valid. A Family transaction replacing calculated input takes
the normal refresh path. Cancel restores current styles and selection scope.

The quiet large-Assembly appearance run passed
(`build/assembly-command-appearance.out.log` and `.err.log`):

| Complete operation on the opened source Part | Time, ms |
| --- | ---: |
| Open appearance dialog, three samples | 155.622 / 165.944 / 163.808 |
| Color preview, two samples | 65.9744 / 66.6581 |
| Cancel | 66.6446 |
| Changed OK | 52.8238 |
| Unchanged OK | 48.7421 |
| Return to Assembly after changed OK | 28901.0 |
| Reopen source | 816.061 |
| Undo source appearance | 17425.4 |

The dialog operations made no base publication, GPU geometry upload or adjacency
build. Actual preview/restore changes rebuilt material batches once; OK and
unchanged OK reused them. The run checked unchanged OK revision, canceled native
appearance, changed Body appearance, geometry triangle counts, Undo restoration
and zero body calculations. It does not claim that linked Assembly refresh is
fast: source sharing took 16.07 s on return and 16.78 s on Undo. These measured
remaining costs are separate from the improved dialog lifecycle.

Localization review: these optimizations add no user-visible strings or settings.

## Inactive Assembly preparation and unchanged style reuse

An ordinary standalone Part refresh now consumes its own calculated geometry
without refreshing inactive Assembly tabs. Returning to an Assembly still
refreshes source sharing before publishing its scene. In-place Part editing,
reference commands, Sketcher, rollback and transient command previews retain
the established source-refresh path. Actual GUI source resizing, Undo, Redo
and return to repeated Assembly occurrences passed, including zero body
calculations on the return (`build/standalone-part-refresh-gates.log`).

Root Assembly appearance maps are reused only while all open source runtime
identities and data generations match. Changed source data, document replacement,
transient appearance, in-place editing and CAM preview invalidate/bypass reuse.
The six follow-up GUI/native checks passed in 67.63 s, including appearance
restoration pixels, source edits, visibility, repeated occurrences and CAM Body
display (`build/assembly-style-drawing-gates.log`).

The subsequent quiet full-fixture run passed all lifecycle checks
(`build/assembly-command-style-reuse.out.log` and `.err.log`):

| Complete operation | Time, ms |
| --- | ---: |
| Point open / Cancel | 1297.81 / 207.962 |
| Point coordinate edits | 400.186 / 385.294 / 385.447 |
| Feature open / Cancel | 2012.80 / 347.197 |
| Point Feature open / Cancel | 1783.01 / 357.358 |
| Pattern open / Cancel | 4543.36 / 390.947 |
| First / existing source tab | 1029.70 / 795.978 |
| Return to Assembly | 13534.7 / 13146.0 |
| Appearance open, three samples | 171.004 / 171.081 / 166.419 |
| Appearance preview / Cancel | 78.1799–84.8708 / 68.7495 |
| Appearance changed / unchanged OK | 60.2183 / 57.8284 |
| Return to Assembly after appearance commit | 39563.2 |
| Source appearance Undo | 1201.78 |

Command opening/Cancel rebuilt no appearance map, GPU geometry, surface batch
or picking adjacency. Standalone source transitions and Undo performed zero
Assembly source refreshes. The prior 17.43 s appearance Undo became 1.20 s in
this run (about 14.5 times faster), with the original style restored and no
material calculation. These are individual complete-operation measurements,
not statistically aggregated results. Pattern opening and return-to-Assembly
latencies did not improve in this run; the latter remains the largest unresolved
cost. The one-second target is not yet met for every command or source switch.

## Appearance-only source publication

The preceding full-fixture return after a source color edit spent 21.31 s in
source refresh before appearance preparation and scene publication. A pure
appearance commit invalidated the Part component packet, which in turn forced
the parent Assemblies to reconstruct their unchanged geometry.

The appearance command now advances an already current Part source cache across
its own style-only metadata commit. This applies only to ordinary Parts whose
immutable calculated allocation is retained; Family transactions keep the normal
path. Other document edits and Undo/Redo still invalidate through data generation.
Component appearance has an independent disposable publication stamp, so reusing
geometry never keeps an obsolete color. Repeated occurrences share preparation
of the same source appearance within one refresh.

The Workspace dependency traversal also identifies publications retaining every
child geometry allocation and the exact occurrence hierarchy/placement snapshot.
These publications still advance Assembly data generation, but leave its source
geometry generation unchanged. All authored changes, replacement, dependency
calculation, Undo/Redo and other session updates continue to invalidate source
geometry. Parent reuse still requires the source generation, full occurrence
snapshot and all child packet identities to match. No coordinate sampling or
weakened geometric tolerance participates in this decision.

Native verification passed:

- Appearance commands, three successive source style edits in repeated nested
  Assemblies, per-occurrence overrides, immutable Part/Assembly packet identity,
  and zero material calculations: 0.44 s. Negative controls add an Assembly
  datum at (37, 41, 43), Undo/Redo it, then resize the Part's full height from
  30 to 36 and Undo to 30. Both changes reach the parent geometry.
  Evidence: `build/appearance-source-final-native-gate.log`.
- Drawing commands 24.81 s; associative drawing-view commands 1.07 s;
  Assembly contracts 0.93 s; Workspace contracts 1.24 s; Family tables 6.08 s;
  Workspace publication 0.23 s. Evidence:
  `build/appearance-source-native-gates.log`. That batch contains the earlier
  appearance-test failure: its new datum assertion used the container ID
  instead of the native Point Origin reference ID. The corrected test above
  uses the actual reference identity and also checks all three coordinates.

Windows GUI verification passed Assembly refresh (3.54 s), refresh scope
(11.77 s), associative Drawing clearance (6.68 s), and cropped detail placement
(4.16 s), recorded in `build/appearance-source-ui-gates.log`. The CAM run in that
batch was stopped while its file chooser waited to overwrite a previous test
artifact. A subsequent run also found a pre-existing tool template output.
Both outputs now use one private temporary directory; no product export or
document-creation behavior changed. Two consecutive complete CAM runs passed
(16.36 and 15.98 s, `build/cam-repeatable-output-gates.log`).

The quiet full-fixture run passed (`build/assembly-command-source-style-reuse.out.log`
and `.err.log`), with the same 1,228,282 triangles, 198,737 display edges and
207,094 reference edges:

| Complete operation | Time, ms |
| --- | ---: |
| Point open / Cancel | 1170.14 / 186.877 |
| Point coordinate edits | 349.305 / 355.358 / 354.709 |
| Feature open / Cancel | 1780.45 / 318.929 |
| Point Feature open / Cancel | 1602.71 / 306.864 |
| Pattern open / Cancel | 3995.87 / 301.084 |
| First / existing source tab | 903.736 / 729.836 |
| Ordinary return to Assembly | 11333.6 / 11742.2 |
| Appearance open, three samples | 150.735 / 157.383 / 156.398 |
| Appearance preview / Cancel | 69.4224–86.3486 / 70.9777 |
| Appearance changed / unchanged OK | 49.3014 / 53.1727 |
| Return to Assembly after appearance commit | 11182.9 |
| Source appearance Undo | 537.073 |

The complete return after a color edit fell from 39.56 to 11.18 s (about 3.54x).
Its source refresh fell from 21312.498 to 31.521 ms; appearance preparation fell
from 6842.576 to 253.702 ms. The latter no longer needs to rediscover occurrence
paths after a style-only dependency publication. Geometry publication and GPU
work remain: this is not an eleven-second appearance calculation. The three
returns now have comparable cost. Initial load still took 104.77 s, and the
one-second opening target remains unmet for Point, Feature and Pattern.

The test retained native definitions on Cancel, the camera and material counts,
and restored the source style through Undo. Command open/Cancel performed no
geometry publication, GPU upload, adjacency construction or surface batch rebuild.
No material calculations occurred in the command lifecycle. These are individual
end-to-end samples, not statistically aggregated guarantees; small differences
between unrelated operations must not be attributed to this cache change.

The runtime stamps are not serialized and change no native format. No
user-visible text was added or changed. Linux and packaged-runtime verification
remain separate release checks.

## Copy-command reference preparation

Phase measurements of the same large fixture identified 1902.876 ms of input
preparation, 470.697 ms copying placement references, 1289.852 ms of initial
preview and 495.719 ms of selection setup within a 4338.74 ms Pattern opening
(`build/derived-copy-phase-profile.out.log` and `.err.log`).

`PartDocument::resolve_copy_reference` no longer copies the complete reference
packet. A reference to the command's own Origin resolves exclusively against
the pending Origin frame; an external reference reads the original immutable
packet. The shared placement solver and reference-entry contract are unchanged.
The native test checks all three own axes and all three own planes at four
rotations and a translated placement, with a stale displayed Origin present.
It independently checks directions and plane incidence and verifies that the
input packet is unchanged. Existing external axis/plane, invalid-own-reference,
linear/circular Pattern and persistence checks remain in the same suite.

Five gates passed in 51.67 s (`build/derived-reference-reuse-gates.log`): derived
copy contracts 5.89 s, command contracts 3.85 s, planar Pattern contracts 1.20 s,
Pattern exclusions GUI 21.35 s and planar Pattern GUI 23.19 s. The complete large
fixture lifecycle then passed with Pattern opening 3065.70 ms and Cancel
304.651 ms. Initial preview fell to 139.326 ms. Input preparation still took
1757.549 ms, reference copying 443.322 ms and selection setup 599.492 ms.
Evidence: `build/derived-reference-reuse-benchmark.out.log` and `.err.log`.
This is about 1.42x for opening, not completion of the one-second target.

The next change moves the private input packet into the GUI selection context
instead of retaining a second identical copy. Confirmation borrows that same
packet for its duration; non-GUI callers retain the ordinary owned-packet path.
Prepared Assembly references reserve their final capacities and copy directly
into those vectors, avoiding the general append helper's by-value source copy.
Exact serialized packet comparison against a complete rebuild, including source
movement invalidation, passed. All six gates passed in 55.10 s
(`build/derived-reference-single-packet-gates.log`): derived copy contracts
5.93 s, command contracts 4.08 s, planar Pattern contracts 1.13 s, exclusions GUI
21.52 s, planar Pattern GUI 23.40 s and copy save/reopen GUI 3.09 s. The command
test also moves its packet out of the edit, verifies unchanged OK retains both
revision and calculated-result allocation, rejects a source cycle, and commits
a real change using the explicitly supplied packet. This change has no
persisted-format or user-visible-text change.

The next quiet full-fixture run passed (`build/derived-reference-single-packet-benchmark.out.log`
and `.err.log`). Complete Pattern opening took 1378.10 ms, about 3.15x faster
than the phase-profile baseline; Cancel took 326.916 ms. Input preparation fell
to 679.201 ms; installing its
placement references took 0.007 ms, initial preview 126.741 ms, and reference
selection setup 439.438 ms. The latter remains a significant part of opening.
The shared placement index has not been changed as part of this optimization.

A subsequent operation-local shading change preserves byte-exact normals while
reducing median CPU preparation from 1329.80 to 1024.14 ms on the same large mesh.
See [the paired shading measurements](20261202-viewer-shading-index.md). Complete
source-tab returns still take about 11 seconds and remain a separate bottleneck.

After the user's explicit approval, a compact internal placement-reference index
reduced paired median index construction from 462.651 to 184.431 ms (60.1%).
It preserves complete identity comparisons and selected packet order. Complete
Point/Feature/Point Feature/Pattern opens measured 1268/1511/1477/1250 ms;
Cancel measured 197/206/232/199 ms. Thus the opening target remains unmet.
See [the index measurements and verification](20261202-placement-reference-index.md),
including the rejected slower hash-map variant and repeated identity-text costs.

## Feature reference suffix capacity

After shared occurrence paths and immediate tab presentation, phase attribution
measured Feature input copying at 267.66 ms, exact surface-frame preparation at
144.17 ms, and appending Origin/construction datums at 158.40 ms. The Point
Feature shortcut measured 265.88/143.92/169.42 ms. Complete openings in that run
were 962.74/971.50 ms (`build/feature-reference-attribution-commands.out.log` and
`.err.log`), compared with about 1.15 seconds in the preceding run. This spread
already shows that single absolute measurements need caution.

Feature now follows the existing Derived Copy allocation path: prepare the
small datum suffix first, reserve all six vectors for prefix plus suffix, copy
the published prefix once, transform its exact supports through the unchanged
existing function, then append the suffix in the original order. Part and
Assembly-cut input boundaries keep their established geometry paths. No
placement solver, native format or user-visible text changed.

The Feature GUI contract and extended Assembly/Drawing tab contract passed in
50.82/4.36 seconds (`build/feature-reference-reserve-gates.log`). The complete
large command/appearance lifecycle also passed
(`build/feature-reference-reserve-commands.out.log` and `.err.log`), including
preview, Cancel, unchanged OK, source updates and Undo, without extra base
publications or body calculations during command opening.

Datum preparation now measured 0.084/0.065 ms and its append 0.012/0.019 ms.
Whole openings were 1127.55/1124.14 ms in this slower run; unmodified Point and
Pattern openings also increased from 883.24/703.14 to 1273.08/1016.94 ms, and
unmodified packet copying/frame conversion increased substantially. The removed
relocation cost is demonstrated, but these serial runs do not establish an
isolated whole-command speedup or a dependable subsecond opening. That target
remains under investigation. Linux remains unverified.
