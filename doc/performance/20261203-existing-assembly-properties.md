# Existing Properties in the large Assembly

## Baseline and acceptance status

The one-second opening target is still **not met** for existing Point Feature
and Pattern Properties. The complete command matrix remains unfinished. Later
sections record accepted changes and current measurements; the first tables
below are historical baselines. Measurements include the presented frame,
rather than only dialog creation.

Initial Windows Release executable SHA-256:
`0218c01685843415ceba38287054ee0e647412f86abab90fecbca48a1985aaaf`.
The isolated fixture is
`build/verification/assembly-performance/ZE-CAD-01/ZE0064-0000-0000.asmz`.
The original user files were not edited. Logs are
`build/existing-properties-single-scene-properties.out.log`, the corresponding
`.err.log` and `.memory.json`. The benchmark completed successfully in 1,136.20 s.

The View was 861 by 742 logical pixels at device-pixel ratio 1.5, with
1,289,386 vertices, 1,228,282 triangles, 198,737 display edges, 207,094 reference
edges, 131,111 points and 2,774 axes. The renderer reported NVIDIA RTX PRO 5000
Blackwell Generation Laptop GPU, OpenGL 3.3, driver 596.58. Peak sampled working
set was 34,891,247,616 bytes and peak sampled private allocation was
37,081,247,744 bytes. These measurements describe this run and fixture only.

## Complete interactions

Each object was opened four times, with two Cancel and two unchanged OK actions.
The table gives medians in milliseconds. Close combines the four close actions.

| Existing object | Open | Close | Scene publications per open / close |
| --- | ---: | ---: | ---: |
| Point | 21,390.5 | 9,069.0 | 1 / 1 |
| Point Feature | 19,256.3 | 9,425.5 | 1 / 1 |
| Pattern | 19,009.9 | 12,280.9 | 1 / 1 |
| Component | 21,258.1 | 9,083.4 | 2 / 1 |

All 16 open/close pairs preserved the checked native definitions, document
revisions, camera and material counts. Unchanged OK and Cancel performed no
body calculation. Pattern transitions uploaded one GPU mesh; the other
transitions uploaded none because the viewer's exact upload-input comparison
reused unchanged buffers. A completed paint and `frameSwapped` barrier was
required, followed by `glFinish`. Zero uploads alone do not indicate a missed
frame.

Setup was measured separately and excluded from the interaction table: initial
open and first frame 98,226.5 ms; inserting the small source component
10,590.8 ms; creating a Point 11,485 ms; confirming a new Point Feature
318,846 ms; and creating the Pattern 26,049.4 ms. This setup also exposes a
separate expensive explicit calculation; it is not an unchanged-OK cost.

## Limits and next checks

The previous interrupted run used a weaker repaint barrier, so its numbers are
not used for a percentage speedup claim. This is one complete local run, not a
cross-platform or portable-package result. No user-visible text changed in the
benchmark. Localization review therefore found no additional strings in any of
the five supported languages.

The Point/Axis/Plane single-publication regression is covered separately in
[the Tree reference-index record](20261203-assembly-tree-reference-index.md).
Repeated closed-Part loading during explicit calculation is investigated in
[the calculation-source record](20261203-assembly-calculation-sources.md).
Further Properties work must preserve Tree initialization, reference picking,
the actual editing boundary and unchanged confirmation semantics.

## Trace observations

Near the end of this run, complete scene publication took about 3.45--3.54 s
inside 6.37--6.52 s of Assembly display preparation/publication. Source refresh
took a further 1.19--1.26 s. These are individual instrumented samples, not
independent benchmark medians. Faster Tree reference lookup alone therefore
cannot bring these transitions below one second.

`show_component_properties` currently refreshes the normal scene before
installing a preview callback that immediately publishes the placed component
preview. This accounts for its two publications. Removing the first call
outright would also remove UI and reference initialization, so that is not an
acceptable fix. The initial command transition must keep that initialization
while publishing the actual required preview once.

A command-local change is built and its focused Windows GUI gates pass: an ordinary
top-level Component edit retains the already presented input during UI setup,
then the existing synchronous callback publishes its solved preview. Retention
checks the owning runtime identity, data generation, active/displayed document,
occurrence context and mesh publication after the ordinary source refresh. Its
stamp is captured before opening the source. A changed dependency falls back to
the existing scene path. Nested editing, history rollback, actual placement
solving and reference-entry behavior are unchanged.

The GUI checks repeat warm open/Cancel/unchanged OK with exactly one
publication, unchanged camera/native definitions/revisions and zero body
calculations. A separate closed-source edit requires invalidation, the normal
two-publication fallback and the newly saved geometry in the preview and after
Cancel. Existing reference picking, origin dragging, free/constrained states,
Undo/save and nested ownership checks remain in the same gate. No new UI text
is introduced. Large-model timing of this lifecycle change is recorded below.

Reference-label geometry is also prepared lazily in this change. The
dialog captures the same source document state as before; the first populated
reference field builds its label packet once and releases that document copy.
Empty rows never build it. Later label calls reuse the immutable packet, with
the existing label formatter and localization. The GUI gate checks zero builds
for empty rows and one build for an existing populated reference.

The new source-invalidation check initially failed with two publications and
zero body calculations: the old preview bounds were Z = -5..5 instead of the
saved source's -7..7. The normal scene refresh had obtained the current source,
but the dialog had already captured the old occurrence; its following preview
overwrote the updated snapshot. The command now refreshes source data before
capturing the dialog and label inputs. This does not solve mates or calculate
material. The unchanged scene path still performs its ordinary refresh and
retention validation. Cancel retains the current source and does not save the
owner. Diagnostic logs are `build/component-source-diagnostic-gate.log` and
`build/component-current-source-gates.log`.

The corrected Windows executable is SHA-256
`729e7469ee57828258ac2d9648d84e2982899b7157c5b17eda3073c81503649b`.
Component Properties/reference GUI (19.46 s), Assembly refresh (4.32 s) and
refresh scope (10.51 s) passed, 3/3 in 34.32 s. The warm checks deliberately pan
and zoom before opening; closing now explicitly preserves that camera instead
of fitting the scene. The source-invalidation gate retains its exact bounds,
publication-count, no-calculation and unchanged saved-owner assertions. No
placement solver, persisted format or user-visible string changed. These are
correctness-gate durations, not command latency measurements.

## Source-sharing run

The source-sharing build completed the same full benchmark with all checks
passing. Median open/close times in milliseconds were Point 22,315.3 / 9,099.8,
Point Feature 19,863.0 / 9,628.4, Pattern 19,398.2 / 12,409.3 and Component
21,592.5 / 9,285.8. Publication and upload counts were unchanged. This change
does not improve Properties latency; its separate confirmation/memory benefit
and exact build/log identification are in
[the calculation-source record](20261203-assembly-calculation-sources.md).
The command-local retention and lazy-label changes above were not in that run.

## Component lifecycle and empty-consumer run

The corrected `729e7469...` executable completed the same serial benchmark,
including all 16 open/close pairs and the completed-frame barrier. Logs are
`build/existing-properties-empty-inputs-component-preview-properties.out.log`,
`.err.log` and `.memory.json`. The fixture was not saved; exit status was zero.

| Existing Properties | Median open (ms) | Median close (ms) | Scene publications open / close |
| --- | ---: | ---: | ---: |
| Point | 21,518.9 | 9,418.3 | 1 / 1 |
| Point Feature | 19,307.8 | 9,525.3 | 1 / 1 |
| Pattern | 20,002.6 | 12,533.8 | 1 / 1 |
| Component | 13,262.0 | 9,429.0 | 1 / 1 |

Component opening was 38.58% shorter than the source-sharing run's 21,592.5 ms.
It now publishes one required preview and does not prepare unused reference
labels. Closing still requires about 9.4 s. The one-second target is not met;
the other dialog timings do not establish an improvement.

Separately, new Point Feature confirmation was 234,820 ms versus 260,226 ms
in the preceding run (9.76% shorter). This build combines empty-consumer guards
with the Component lifecycle repair, so that comparison is not an isolated
attribution to one guard. Total verification process time was 1,039.26 s,
including setup and shutdown. Sampled peak working set was 32,012,963,840 bytes
and private allocation 34,026,885,120 bytes. These are one serial run per build,
not repeated statistical estimates. No concurrent build or runtime test ran.
Linux and portable-package execution remain unverified.

## Immutable operation-input run

Executable `b0bc60bf1176932a9e3e7bd3250343526ea97c34e100831f614359df71c00f24`
completed the same serial benchmark. It includes immutable Assembly operation
inputs and source-only datum preparation. All 16 open/close pairs passed,
including the completed-frame barrier, unchanged definitions/revisions, camera,
component data and zero body calculations. Every transition still publishes one
required scene. Pattern transitions upload one changed mesh; the other dialogs
reuse the exact GPU upload inputs. No build or other test ran concurrently.

| Existing Properties | Median open before / after (ms) | Open time reduction | Median close before / after (ms) | Close time reduction |
| --- | ---: | ---: | ---: | ---: |
| Point | 21,518.9 / 16,617.8 | 22.78% | 9,418.3 / 7,806.3 | 17.12% |
| Point Feature | 19,307.8 / 12,391.7 | 35.82% | 9,525.3 / 8,241.9 | 13.47% |
| Pattern | 20,002.6 / 14,062.2 | 29.70% | 12,533.8 / 10,080.2 | 19.58% |
| Component | 13,262.0 / 7,714.2 | 41.83% | 9,429.0 / 7,701.8 | 18.32% |

Each median uses four interactions: twice Cancel and twice unchanged OK.
The before state is the accepted `729e7469...` run above. Timing variability
remains visible in the raw samples, so these results are local observations,
not statistical or cross-machine guarantees. The one-second target remains
unmet. Complete scene/reference preparation and publication remain substantial
costs; the input-ownership change does not eliminate those required transitions.

New Point Feature confirmation was 22,274.9 ms, consistent with the separate
22,468.9 ms correctness run. This is the combined effect of source-only datum
preparation and immutable operation inputs. It is not the unchanged-OK time.
The complete process took 562.18 s versus 1,039.26 s, including fixture setup,
all checks and shutdown. Peak working set decreased from 32,012,963,840 to
18,602,246,144 bytes (41.89%); sampled private allocation decreased from
34,026,885,120 to 20,027,129,856 bytes (41.14%). These whole-process memory
figures have matching test lifecycles, unlike the focused datum-only run.

Logs: `build/existing-properties-immutable-inputs-properties.out.log`, `.err.log`
and `.memory.json`. Parsed samples, medians, build hashes, publication/upload
counts and comparisons are in `build/assembly-immutable-inputs-comparison.json`.
The private fixture was not saved. Windows development-runtime checks passed;
Linux and the final portable package remain unverified.

## Current Pattern opening after scene allocation changes

The focused `pattern-current-scene` run uses executable
`D36A3652FFB71B9E87753D66504037772438ADF30D0D808391EB82390CA34329` and the same
private fixture. All four complete open/close pairs pass. Opening takes
9093.41, 8970.77, 9420.41 and 9439.99 ms; close takes 213.272, 229.380,
240.274 and 219.758 ms. Each opening publishes the actual rollback scene and
uploads one mesh. Each close restores one prepared full-history scene with no
upload. Definitions, revisions, camera and material counts are unchanged;
no body calculation occurs during these interactions. The initial complete
Assembly frame is 55396.5 ms. Opening still misses the one-second target.

Inspection of the preview lifecycle also finds repeated preparation of the same
rollback input on every existing Pattern parameter/reference change. The next
separate check measures successive spacing edits, returning to the original
value before Cancel or unchanged OK. It must preserve the actual input boundary,
updated Origin and preview geometry, reference inspection, source invalidation
and normal full-history restoration. New-Pattern retention alone does not
establish that existing-Pattern editing is efficient.

## Existing Pattern preview retention

The baseline with the extended benchmark is
`9552519DD19229D158A13927F65B64012FF731B098BFCF2089CDDE7DDF254C27`.
`build/pattern-preview-a0-properties.out.log` records four successful opens,
twelve successive spacing previews, two Cancels and two unchanged OKs. Preview
values return to the original before closing. Native definitions, revisions,
dependencies and camera remain unchanged, and there are no body calculations.
Median preview latency is 5410.995 ms (5162.02--5666.50 ms), with one base-scene
publication per edit and no GPU upload. Median open is 8984.08 ms. This baseline
shows that zero GPU uploads alone does not establish a fast preview.

The command-local candidate keeps an existing root Assembly Pattern's actual
published rollback input during linear/circular preview changes. Its transient
Origin follows the same native generator. Reuse checks the owning runtime,
calculated generation, active/displayed document, occurrence context, mesh
publication, inspected object and explicitly visible Origins. The initial
rollback still publishes normally; changed source/presentation inputs take the
full path. Along-Sketch mode and nested/Part editing retain their established
paths. Explicit own-axis entry still publishes real selectable Origin geometry;
the visual-only overlay is not used as a substitute for picking.

The final executable is
`8A94679B22081A9C2F5092ED34C3C5955F309E0209F1CF4D8EA560500EED4D1E`.
The expanded Assembly GUI check passes on `tab-5f1527e3`: repeated linear
translations, independent 90/180-degree circular equations, exact native Point
replacement, byte-equivalent fresh rollback/context packets and equal fresh
framebuffer, eight unchanged restore cycles, changed OK, Undo/Redo and native
reopen. It also arms own-axis entry, offers the actual Origin axis through the
common candidate cycle and selects it with mouse events. The broad Mirror and
Pattern GUI suite passes on `tab-c529ad79`, covering established Part, nested
Assembly, Family, Boolean, linear, circular and path workflows. Logs are
`build/pattern-preview-axis-*`.

The serial large-fixture candidate run `pattern-preview-b0` passes all four
open/close pairs and twelve successive spacing edits, returning to the original
value before closing. Measurements include a completed-frame barrier.

| Complete interaction | Baseline median (ms) | Candidate median (ms) |
| --- | ---: | ---: |
| Open existing Pattern (4 samples) | 8984.080 | 8777.625 |
| Spacing preview (12 samples) | 5410.995 | 186.033 |
| Cancel (2 samples) | 221.781 | 218.3735 |
| Unchanged OK (2 samples) | 228.4715 | 210.5015 |

Preview latency decreases by 96.56% (29.09 times faster) in this fixture.
Each candidate preview publishes no base scene and uploads no mesh, versus
one base publication and no upload before. Candidate previews range from
179.158 to 198.933 ms. Opening still publishes the real rollback input and
uploads one mesh; closing restores the prepared final scene without upload.
All native definitions, revisions, dependencies and camera checks pass, with
no body calculations. The fixture is not saved. Parsed samples are in
`build/pattern-preview-comparison.json`; raw output and sampled memory are
`build/pattern-preview-{a0,b0}-properties.*`. Each build has one independent
process with repeated interactions, not multiple independent process estimates.
No build or other test ran concurrently.

Opening remains about 8.8 seconds and misses the target. Explicit own-axis entry
also retains the full selectable-Origin publication; it is not covered by the
preview speedup. Publication invalidation is tested, but changing source
geometry while this dialog remains open has not received a dedicated GUI test.
Along-Sketch and nested/Part modes do not use this new retention path. No new UI
strings or native fields are introduced. Linux verification remains outstanding.

## Reusing spatial trees across a shortened history prefix

Existing Pattern rollback removes a suffix of the component geometry while
leaving the preceding exact bounds at the same packet indices. The common
PickingIndex can retain an immutable spatial tree for that dense prefix. Every
box is checked bit-for-bit; candidate queries explicitly exclude removed suffix
indices, including nonfinite-ray fallback. Current face identities, dynamic
tails and exact intersections still use the current packet. Sparse, reordered
or changed bounds take the established fresh path.

The measured candidate is
`7796E9A83D2E123C7C2C419FAE77F784387E7ADFBEF2EDF5B8E553A5CAF2D519`, against
the preceding `8A94679B...` build. Four serial processes ran in A0/B0/A1/B1 order;
each performs four complete Pattern open/close pairs and twelve spacing edits.
All definition/revision, camera, no-calculation and unsaved-fixture assertions
pass. Each opening still publishes the real rollback scene and uploads once.

| Run | Median open (ms) | Open samples (ms) |
| --- | ---: | --- |
| A0 (`pattern-preview-b0`) | 8777.625 | 8834.63, 8929.54, 8720.62, 8719.98 |
| B0 (`rollback-index-b0`) | 8384.235 | 8437.69, 8406.29, 8220.70, 8362.18 |
| A1 (`rollback-index-a1`) | 8807.035 | 8848.58, 8765.49, 8659.93, 9091.09 |
| B1 (`rollback-index-b1`) | 8357.365 | 8346.98, 8348.01, 8526.09, 8366.72 |

The eight-sample median decreases from 8800.060 to 8364.450 ms: 4.95%, or
435.61 ms. Each rollback now builds zero display/reference spatial trees instead
of four. The complete opening still misses the one-second target. No build or
other runtime test ran concurrently. Logs are the named prefixes under `build`,
with parsed comparison in `build/rollback-index-comparison.json`.

The native viewer suite passes 4800 complete candidate comparisons over 25
source/identity/tail mutations plus the existing 480 acceleration comparisons.
Actual Assembly rollback, Origin-axis mouse picking, source replacement, changed
OK, Undo/Redo and native reopen pass on `tab-13dfaf07`; appearance/source refresh
passes on `tab-ca521754` (`build/rollback-index-gui-run.log`).

Final memory-lifetime hardening additionally avoids retaining any tree after an
empty publication, and rebuilds when more than half the previous items are
removed. The final bounded-index native check passes all 4992 comparisons,
the existing 480 acceleration comparisons, the complete appearance suite and
144 repeated Sketch presentation/framebuffer/candidate comparisons. Five native
suites pass in 39.56 s, with the separate Sketch presentation run in 15.50 s
(`build/json-retirement-native-*` and `build/json-retirement-sketch-layer-*`).
Final application checks pass on the accepted-code executable
`45BBD2CFF3C8AA5BBEDB1FA569C70C0A5258B7CE83BC14B92392F657199FFE1F`
after removing the rejected JSON-retirement experiment. Assembly command/rollback
checks pass on `tab-5b05121e`, broad derived-copy checks on `tab-f2298e7e` and
source/appearance refresh on `tab-beb1e074` (`build/accepted-picking-gui-run.log`).

Large-scene navigation also passes (`build/accepted-picking-exact-navigation.*`):
24 queries produce the same 64 ordered candidates and distances, identity digest
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Six orbit images and zoom match the historical goldens within the existing
one-channel-level GPU bound; six channels in one shaded frame differ by one,
and the other six images are byte-exact. Three display modes, pan, zoom and
actual mouse orbit preserve the document, camera contract, base scene and
kernel-calculation count, with no navigation uploads or reference rebuilds.
The first run used anchor zero and failed the candidate comparison; the rerun
restores the already documented historical 32.5-pixel camera anchor at 845 by
742 logical pixels and DPR 1.5. No baseline or tolerance changed. The isolated
benchmark wrapper now supplies that anchor by default for these exact goldens.
No native format or user-visible text changes. Linux remains unverified.

## Point Feature preview audit after the picking work

An Assembly Point Feature is an Assembly-owned history feature, unlike the
separate construction Point path. Existing Properties installs an actual history
rollback boundary. In the benchmark, a later Pattern changes the material scene,
so retaining the ordinary final scene would expose the wrong input geometry.
The fast construction-Point opening therefore cannot simply be copied here.

`workspace/primitive_properties.cpp` currently allows base-scene retention only
for a newly created empty Assembly Feature. Existing Feature placement changes
reach `publish_profile_preview_scene()` and its full `refresh_scene()` path.
`workspace/scene.cpp` deliberately excludes an active Assembly-cut rollback from
ordinary scene retention. A possible next change is command-local retention of
the already published, validated rollback input, with the current Origin and
preview kept transient, analogous to the accepted Pattern preview lifecycle.
It must validate document runtime identity, source generation, rollback boundary
and actual viewer publication; merely matching the feature ID is insufficient.

This is a read-only audit, not an implemented optimization. Measure the current
Point Feature lifecycle before editing and verify actual reference selection,
source changes, changed OK, unchanged OK, Cancel, Undo/Redo, reopened definitions
and the correct suppressed downstream history. The initial rollback publication
is a separate opening cost and is not removed by retaining later previews.

## Point Feature implementation experiment (in progress)

The expanded large-scene benchmark now measures two exact native Point reference
replacements during each Cancel cycle, checks their placement equations, and
compares material coordinates/face identities, committed definitions and camera.
Baseline executable `504484A23567B31C3F4F500068E520480457223BF62E3660BFE88EA28BABE5F8`
is retained as `zima-cad-cpp-point-preview-baseline.exe`.
Its four reference edits take 7,880.76, 7,582.91, 9,201.25 and 8,037.59 ms,
each publishing a complete base scene. Opening takes 7,574.25, 7,279.88,
7,851.34 and 8,206.95 ms. Cancel/unchanged OK take 203.496–223.008 ms.
See `build/point-preview-a0-properties.*`.

The first candidate retains only the already published cut-input packet during
root Assembly Point Feature previews. It validates runtime identity, source
generation, exact cut identity/index, viewer publication, visible Origins and
inspection state. It does not retain the ordinary final scene as an input.
Its Origin/work-plane and placement dimensions are transient. Source changes or
a replaced publication invalidate reuse. New Features, Parts, nested editing,
authored profiles and other feature types retain their established paths.
The small GUI check now covers reference replacement, exact point/Origin
equations, inspection, a forced-fresh packet/frame oracle, changed Point OK,
native reference persistence and Undo/Redo in addition to the prior checks.

This first candidate (`DE68E8AD68EBFE109716B149610C438B1A2DE4D268965F1A5756AD650F91A500`)
passes Assembly command checks on `tab-14674507` and source-refresh checks on
`tab-9393b5a6`. Its first large run removes all base publications from reference
replacement, but still takes roughly 3.2–3.5 s (`build/point-preview-b0-properties.*`).
Opt-in phase timings identify another 2.1–2.3 s in resolving the empty work-plane
carrier, which still copies the complete Assembly reference packet.

The second candidate narrows only that private empty Point carrier, preserving
its saved definition/frame, units, precision and parameter/dimension metadata.
It reuses the established exact support index and resolver, as new empty datum
Features already do. External/authored profiles use the complete carrier.
The first isolated-carrier run still used the complete carrier because the
representative Assembly contains `mass = model.mass`; the overly restrictive
empty-relations guard excluded it. Tracing `resolve_constructions()` confirms
that this private placement/work-plane operation does not evaluate relations.
The current candidate preserves the unchanged relation text and all parameter,
unit, precision and dimension metadata without that guard. Ordinary committed
calculation continues to evaluate the complete source document. The corrected
candidate is still under verification; do not attribute a speedup to the first
isolated-carrier run (`build/point-preview-isolated-b0-properties.*`).

### Additional history defect found during tracing

The existing cut-input preparation truncates the `cuts` vector and substitutes
saved component bodies, but leaves later components, Sketches and constructions
in the transient document. Consequently a later component Pattern can remain
visible while editing the preceding Point Feature. The existing GUI's zero
opening-upload check did not establish full history rollback; it only checked
the retained cut-input behavior. The native `history_view_document(cursor)`
already provides the complete history prefix and saved cut inputs. Integrate
that path consistently into presentation and reference preparation, update Tree
rollback feedback, and add an explicit check that downstream occurrence IDs
are absent from both displayed geometry and offered references. This correction
is now implemented but under verification, recorded in
[Assembly Feature rollback](20261203-assembly-feature-rollback.md).
The Point Feature experiment is not release-ready.

### First complete corrected-history measurement

Candidate `A01A4DC0123D3EFAA39F647378FD573694DF4900C97133388FBD4EE26FCD7DEF`
passes the extended command scene and refresh-scope GUI checks, including nested
rollback, real mouse reference entry, native persistence and Undo/Redo. The
first representative run (`build/point-history-final-b0-properties.*`) exits 0:

| Complete action | Observed times (ms) |
| --- | --- |
| Open Point Feature Properties | 13,140.1; 12,937.8; 12,794.1; 12,620.5 |
| Replace Point reference | 1,584.84; 1,550.41; 1,611.75; 1,477.80 |
| Cancel | 283.788; 269.065 |
| Unchanged OK | 266.362; 268.445 |

All reference edits have zero base publications and GPU uploads; the checked
lifecycle performs no body calculation. The private work-plane carrier is now
eligible and resolves in approximately 83–94 ms in the first two edits, rather
than copying the complete reference packet. Exact point placement, unchanged
rollback material/committed definitions and restoration of the camera/full
material pass. This run's initial open/first frame is 66,433 ms, process peak
working set is 18,041,184,256 bytes and sampled peak private bytes 19,045,826,560.

Do not treat these opening times as a like-for-like optimization comparison
with the earlier 7–8-second baseline: that version incorrectly retained the
later Pattern. Correct whole-history rollback uploads its different input once.
Reference edits now take 1.48–1.61 seconds instead of the earlier observed
7.58–9.20 seconds, but the history correction changes the input packet too.
The one-second target is not met. Repeated measurements and dependent checks
are recorded below; opening remains a separate optimization task.

### Accepted Point preview Tree reuse

Baseline `A01A4DC0123D3EFAA39F647378FD573694DF4900C97133388FBD4EE26FCD7DEF`
is retained as `zima-cad-cpp-point-history-baseline.exe`. Candidate
`04A562A8A4F903CE53144BEABE7D9E6F72BA6C94717C19482F8C17DCAC0E9928`
omits the repeated Tree/command rebuild only for a valid current root Point
input whose name, visible Origins and inspection state are unchanged. It still
calls the ordinary authoritative source refresh and rechecks the input stamp.
First publication, changed labels and invalidated sources/presentation keep the
complete path. No shared placement solver or persisted contract changes.

The actual-dialog test now also preserves a persistent Tree model index across
two reference replacements and requires Tree replacement plus the new label
after renaming the Point. The existing exact packet/frame, changed confirmation,
mouse selection, persistence, invalidation and nested-context checks pass.
Windows GUI evidence: command scene `tab-d317d1a0`, refresh scope `tab-fa7ef749`,
reference tools `tab-94d4dbbb`, history cursor `tab-36b8b772`, curved-face Point
`tab-b1bb5651`. The last case covers circular/elliptical Curve/Sweep surfaces,
exact normals, signed offsets, transformed frames, Cancel, save and Undo/Redo.
One misrouted history-cursor run launched general startup verification because
the runner omitted `ZIMA_VERIFY_CONSOLE_ONLY`; its owned process was stopped.
Keep `point-tree-retain-gui-run.log` as a partial run, and use
`point-tree-dependent-gui-run.log` for the corrected dependent checks.

Four representative runs completed in order baseline A0
(`point-history-final-b0` above), candidate B0, baseline A1, candidate B1;
the last three use `point-tree-b0`, `point-tree-a1`, `point-tree-b1` prefixes.
All use the same corrected history behavior and fixture, exit 0, and retain
zero base publications and GPU uploads during reference replacement.
`build/compare-point-tree.py` validates the action counts and produces
`build/point-tree-comparison.json` from the raw records.

| Complete action | Baseline median (ms) | Candidate median (ms) | Assessment |
| --- | ---: | ---: | --- |
| Open Point Feature Properties | 12,799.55 | 12,882.50 | No improvement; separate bottleneck |
| Replace Point reference | 1,564.85 | 1,360.94 | 13.03% faster |
| Cancel | 272.589 | 258.558 | No consistent paired improvement claimed |
| Unchanged OK | 266.9115 | 257.4725 | Already fast; no separate attribution |

Reference replacement improves in both paired run medians:
1,567.625 to 1,396.225 ms and 1,512.045 to 1,352.360 ms. Keep this narrowly
validated Tree reuse. These timings exercise the dialog setter; actual View
mouse entry borrows the exact selected support through a different existing
path. A separate timed field-arm/hover/cycle/click test is being added, with
unchanged camera, exact reference identity/position and rollback material checks.
Do not present the setter timing as a measured mouse-click latency.
The Windows translation and native Assembly history cursor, history command,
and cut-history checks also pass (4/4; `point-history-native-checks.log`).
Linux remains unverified.

### Actual Point Feature mouse entry baseline

The additional GUI benchmark passes on candidate
`32B9B6FEB453DB0B382EBE1CF8E0B326408A193A6AEAD560B4BE968DDA5ADA6B`,
now retained as `zima-cad-cpp-point-open-baseline.exe` before the native-input
reuse experiment. `build/point-mouse-b0-properties.*` exits 0 (314.99 s).

Arming the field takes 401.812, 435.179, 473.119 and 373.838 ms. The complete
move/hover/candidate-cycle/left-click interaction takes 2,993.76, 3,080.30,
2,930.71 and 3,113.07 ms. These timings include selecting the intended candidate,
not only the final confirmation. Exact owner, semantic key, occurrence path and
point position, unchanged camera, document snapshots and rollback material,
and zero base publications/GPU uploads all pass for the four replacements.
The synchronous exact placement/owned-plane phases are below 0.5 ms in this
path, because mouse entry already borrows the selected supports. This does not
establish that the entire confirmation is fast. The next instrumented build
measures hover, cycling and confirmation separately and enables the existing
reference-pick phase profiler. Opening still takes 13,028.5–13,145.1 ms.

### Accepted native opening-input reuse

Reference preparation currently constructs the complete input through
`build_drawing_scene()` just to extract `original_references`. This calls
`build_scene()` and then adds exact surface frames. The first Properties
publication separately calls `active_assembly_display()` over the same history
boundary, rebuilding its native scene before app-owned Sketch/Origin/inspection
overlays. A shared, generation-validated native input may eliminate repeated
preparation, but must preserve those overlays, retained cut-input bodies,
surface frames, nested context and source refresh.

The candidate now retains that command-local native input for one publication
only for an internal Point whose saved and pending owned Sketch are both empty.
Authored/external profiles keep the ordinary reference preparation, avoiding an
unused extra native packet when their complete preview cannot consume it.
It copies its original references through the existing exact surface-frame
preparation, then consumes the display packet only after the root Point source
identity/generation and history boundary are revalidated. Saved input bodies
match the ordinary rollback path. App-owned Sketch, Origin, inspection and
appearance layers still run in the shared scene path; nested editing and other
commands retain ordinary preparation. A consumed or invalidated input falls
back to a fresh native build. No persistent cache, precision, solver or file
format changes. The GUI matrix now requires exactly one consumption per opening
and exact full serialized packet/frame/context equivalence after forcing a fresh
publication.

Candidate `61DE10F231926BDCD3287F8DB77CB5B96CA9AE38A8B9B9EE6047B9C8F40B9EF2`
builds successfully. All five Windows GUI checks pass in
`build/point-native-input-gui-run.log`: command scene `tab-9475b3d8`, refresh
scope `tab-b5d04ccf`, reference tools `tab-342e3197`, history cursor
`tab-e95f0cb7`, and curved-face Point `tab-574c3c09`. This includes the new
exactly-once counter and exact serialized packet/frame/context comparison with
a fresh publication, plus nested history behavior and the existing changed
confirmation/persistence/Undo checks. No user-visible strings changed.
Four large-fixture runs pass, in A0/B0/A1/B1 order. A0 is the mouse baseline
above; the other prefixes are `point-input-b0`, `point-input-a1` and
`point-input-b1`. Candidate B1 is
`F70ADC05E49B3EFEEBB6A0BBE8304AD954273537B47E6687DBDCE2BC1F210EE2`;
its production implementation is unchanged from B0, with corrected diagnostic
mouse-phase instrumentation. `build/compare-point-input.py` verifies all
lifecycle/phase counts and exits, then writes `point-input-comparison.json`.

The median of eight complete openings drops from **12,840.35 to 9,974.12 ms**,
**22.32% faster**. Both paired run medians improve: 13,072.05 to 9,965.29 ms and
12,566.55 to 9,974.12 ms. Keep this exactly-once native-input reuse. Each opening
still publishes/uploads the required rollback input once. References change
with zero base publications/uploads, and all exact point identities, document
snapshots, camera and material checks pass. No initial file-loading or separate
Cancel/OK speedup is attributed to this change. The opening target remains unmet.

B0's mouse phase instrumentation added worker waits/event flushes, so its
whole-mouse timings are diagnostic only. B1 removes these extra boundaries and
measures the unchanged input sequence. B1's final left-click confirmation takes
553.739, 505.224, 525.111 and 590.503 ms, while hover plus candidate cycling
still makes the complete interaction 2,946.90–3,523.63 ms. These are distinct
costs; the subsecond final confirmation is not a subsecond whole selection.
Linux is unverified.

Reference edits also select exact supports separately for placement and the
empty work-plane resolver, then give the complete reference packet to placement
dimensions. Before narrowing dimension inputs, independently compare complete
serialized dimensions from full and selected geometry across the existing
curve/surface reference matrix. Both extended native tests pass (2/2, 3.71 s;
`build/point-dimension-native-checks.log`), comparing complete serialized
placement dimensions for full and indexed geometry. No production dimension-input
optimization was implemented at that checkpoint, and these checks alone do not
establish GUI edit coverage. The following candidate now narrows those inputs.


### Follow-up preview and confirmation trace (verification in progress)

Numeric/dialog edits still reconstruct the same exact selected-support subset
for placement and the owned work plane, then pass the complete source packet to
placement dimensions. The next candidate borrows one selected packet only for
the duration of a current root Point's synchronous empty-profile callback.
Mouse confirmation already borrows its complete requested support set and is
left on that path. The full command packet is restored on return, including
exception exit; there is no cross-callback cache. Authored/external profiles and
other commands retain their existing inputs. The earlier full-versus-subset
serialized dimension checks provide a native prerequisite, not acceptance of
this GUI change. The extended actual-dialog matrix also replaces a vertex
with an exact face and performs three successive signed offset edits, checking
full-source solver equivalence, actual movement by the entered distance and
unchanged input geometry, Tree and committed documents.

New datum confirmation still takes approximately 14–15 seconds in the same
fixture. `commit_assembly_profile()` prepares authoritative sources, then
`calculate_resolved_assembly_cuts()` builds full drawing references, resolves
each owned frame, prepares derived copies/sections and commits the transaction;
the dialog subsequently restores its final display. Opt-in timing boundaries
have been added to distinguish those costs. No native calculation path has
been skipped or changed. New/changed user-visible text: none.

The candidate builds and four native checks pass (exact surface placement,
curve placement contract, Assembly cut history and Assembly profile commands;
`build/point-support-native-checks.log`, 8.25 seconds). The first extended GUI
run stops because its new test replaces a locked vertex reference with a face
without providing the measured offset required by ordinary reference entry.
This is a fixture error: the test now measures that offset from the exact
source, verifies the retained lock and unlocks through the existing GUI action
before successive edits. Production reference assignment is unchanged.
The corrected face/offset sequence passes, but the subsequent retained-versus-
fresh presentation comparison fails (`point-support-fixture`, `tab-3737cc1b`).
Acceptance is withheld while packet, context and image diagnostics identify
that difference. Four companion GUI checks pass (`point-support-companions`):
refresh scope `tab-9cf5c496`, reference tools `tab-13a7910f`, history cursor
`tab-7eef6155`, and curved-face Points `tab-333bf470`. The last case covers
dependent Part Curve/Sweep Point dialogs, not Assembly Point Feature performance.
Representative A/B measurements remain pending.

Diagnostics (`point-support-diagnostic`, `tab-f923bfc3`) show identical native
input and context packets; only the RX dimension image differs. The retained
preview lays out the angle against the current scene bounds, while a forced
fresh publication previously laid it out before restoring those bounds. The
Point callback now publishes its transient dimensions once, after any required
base/context publication; an unchanged retained scene still updates them on
its early-return path. Other commands keep their existing ordering. No model
equation, placement solver or dimension definition changes. The image comparison
remains exact, and this fix is awaiting the complete GUI rerun.

That image check passes in `point-support-layout`, `tab-73fef74f`. The next
close-counter check exposes another fixture setup issue: the newly added Save
occurs after the last ordinary scene publication and can advance the document
generation through physical-metadata refresh. Consequently the existing
conservative retained-scene guard correctly declines that stale generation.
The fixture now saves its native support snapshot before Pattern creation,
whose ordinary publication establishes the current full-history scene. All
restore counters and exact packet/image comparisons remain unchanged. Opening
Properties immediately after a Save remains a separate performance scenario
for the broader command audit; this test does not establish its latency.

Candidate `D04243DC7B747F4EFD47363286B091ABB8D93CDD0183CFAE0C270E82542FF39D`
passes all five GUI cases (`build/point-support-final-gui-run.log`): command
scene `tab-cb9595af`, refresh scope `tab-0bd2017e`, reference tools
`tab-fd3f74d1`, history cursor `tab-7eee73f4`, and curved-face Points
`tab-a996825c`. This includes the added locked face replacement, three signed
offset changes, exact movement/solver/packet/image comparisons, restored input
and Tree, changed confirmation, persistence, Undo/Redo and nested/source guards.
The saved F70 candidate is the direct-dialog A/B baseline. Representative
timings are in progress. No new UI text or format changes; Linux is unverified.

All four frozen A0/B0/A1/B1 runs now pass (`point-support-a0`, `point-support-b0`,
`point-support-a1`, `point-support-b1`). `build/compare-point-support.py` validates
the lifecycle counts, successful checks and zero base publications/GPU uploads
during reference previews; results are in `point-support-comparison.json`.
Eight direct-dialog preview samples per version have medians **1,361.85 to
995.8245 ms**, **26.88% faster**. Both pairs improve (1,335.545 to 995.8245 ms;
1,361.85 to 986.7295 ms). Keep the scoped selected-support reuse and corrected
Point dimension-publication order. These timings do not measure mouse hover or
candidate cycling, which are separate costs described above.

Opening is effectively unchanged (9,837.185 to 9,790.515 ms). Cancel and
unchanged OK remain subsecond, with observed medians 256.845 to 270.0555 ms and
254.7125 to 267.197 ms; do not claim a closing speedup. The small differences
are recorded, not attributed to the preview optimization. All runs preserve
exact reference identities, document/component state, camera and material.
Initial loading is not improved or claimed by this change.

### Origin-only datum calculation (accepted)

The first instrumented large run reports 3,925.998 ms for full component
references, 1,163.372 ms for the owned frame, 813.635 ms for private authoritative
source preparation and 8,132.081 ms for the entire calculation call, including
its remaining lifecycle/disposal work. The native transaction itself takes
0.364 ms. These are one-run diagnostics, not an accepted speedup.

The next candidate omits the component reference scene only when all authored
cuts are internal Point/Axis/Plane datums whose placement references name this
Assembly's own Origin. Construction and standalone Sketch placement, external
Sketch supports, referenced Sketch planes, nested curve Points, Up To and
auxiliary placement branches are checked conservatively. Every unsupported or
external case retains the complete established input path. Own Origin and
construction packets still reach the unchanged resolver. Source handoff, saved
input snapshots, intersections, derived copies, sections, validation and the
native transaction remain in their existing order.

The extended native boundary matrix compares placements and owned Sketches with
an independently prepared complete-source carrier for all three datum kinds,
open/closed authoritative Part sources, successive signed Origin-plane offsets
and later component attachment. It also retains the existing no-material-
calculation, no-implicit-mates, rejected-reference, persistence and Undo/Redo
checks. The preceding frozen preview candidate's A/B runs completed before this
candidate was built; no acceptance or timing improvement is claimed yet.

Candidate `81DE0E80B64F764727ADF129CC79F6AAD41299FF1C3A789942D31183F6EA2CFC`
builds. All four native checks pass (`build/origin-datum-native-checks.log`,
8.21 seconds), including the expanded all-datum-kind boundary matrix with local
construction context and eighteen successive signed plane-offset edits. Four
GUI checks first passed: command scene `tab-70a85dbe`, refresh scope
`tab-c3e08228`, reference tools `tab-40e9c3c8`, history cursor `tab-207ef9a8`.
Curved-face Point GUI also passes (`tab-ac8c42bc`), completing all five cases
in `build/origin-datum-gui-run.log`. Representative confirmation timings remain
pending. The frozen D042 executable is saved as
`zima-cad-cpp-origin-datum-baseline.exe`; its SHA-256 was verified before rebuilding.

Four serial frozen A0/B0/A1/B1 runs now pass, including identical component
material coordinates, triangles, face/occurrence identities and component data,
one native transaction and zero Body calculations. `build/origin-datum-comparison.json`
records complete Point confirmation medians **14,390.85 to 8,937.98 ms**, a
**37.89% reduction**, with both pairs improving (14,002.5 to 8,936.76 ms;
14,779.2 to 8,939.2 ms). The calculation-call median is 7,814.6495 to
2,540.912 ms. Candidate operation counts confirm zero component-reference
scene preparations in this restricted Origin-only case. Keep this optimization;
it does not establish timings for arbitrary referenced datums or improve initial
loading. The ordinary development executable remains unchanged.

### Lazy Assembly failure input serialization (rejected)

The remaining calculation wrapper takes 2,437.101 and 2,644.723 ms in the two
candidate runs, while the actual Origin-only calculation phases total less than
one millisecond. Its confirmation code unconditionally serializes the complete
Assembly before calculation solely to identify a possible failed second OK.

The rejected prototype retained a private native input copy with immutable shared
Body snapshots. It created the exact existing JSON key only if calculation failed, or
when comparing with an existing failed attempt whose source generations still
match. Successful first OK avoids JSON expansion. Changed source generations,
draft comparison, failed result reuse, exception handling and ordinary native
transactions retain their contracts; the Part and FEM overloads are unchanged.
There were no persisted format or UI text changes. Native tests add changed-source and
Cancel invalidation plus successful repair, unchanged repaired OK and Undo/Redo.
An actual Assembly Properties check covers first failure, Cancel, changed input,
second unchanged OK without calculation, native save and Undo/Redo. Linux is unverified.

**Do not keep this prototype.** Further tracing shows that `serialized()` also
calls `build_scene()` and performs structural validation. The first three native
tests passed, but they did not cover malformed candidate structure. An added
negative regression demonstrates that the lazy prototype lets duplicate
occurrence identities reach the calculation callback instead of rejecting them
before it (`build/confirmation-input-validation-negative.log`). Invalid triangle
indices are covered by the same matrix. The prototype was reverted; complete
pre-calculation validation remains in place. No speedup is accepted or measured
for this rejected change. A future optimization must separate reusable structural
validation from scene materialization without weakening either contract.

The new Assembly failure GUI fixture initially asserted an increase in Body
kernel calls for an open profile. That failure occurs before a Body calculation,
so the assertion was incorrect. The GUI check now verifies the real failure
notice, retained draft, unchanged document and second-OK lifecycle; native
`CalculationExecutionScope` checks independently count the calculation attempts.
The expanded checks are being rerun with the original confirmation implementation.
The original negative fixture initially omitted its triangle reference; the
record above uses the corrected, valid starting packet.

After restoration, all three native checks pass in 6.63 seconds, including the
negative structural cases (`confirmation-validation-native-checks.log`). The
Assembly GUI reaches its full confirmation lifecycle but initially compares a
deferred volume scalar against Save's completed physical analysis. Its fixture
now explicitly measures both original and reopened Bodies, checks the independent
box volume of 24,000 mm3, and diagnoses definition/error/material failures
separately. The complete command scene including failed confirmation now passes
in `tab-833be26d`; refresh scope passes in `tab-e99dc5a2`. See
`confirmation-validation-volume-gui-run.log` for the remaining GUI run results.

The next investigation characterizes the scene/serialization preflight in
`assembly_scene_validation_contract.inc` before changing production validation.
It covers duplicate/empty occurrence identity, both display and reference
triangle bounds/alignment, hidden/suppressed inputs, dependency endpoints, cut
ownership/targets and legacy Up To plane/surface identity. Preserve the existing
aggregate alignment behavior; do not silently strengthen it while optimizing.
No separation of validation and display materialization is implemented yet.

All four final GUI cases pass with the original confirmation implementation:
command scene `tab-833be26d`, refresh scope `tab-e99dc5a2`, reference tools
`tab-74b348aa`, and history cursor `tab-2cffef3b`. The resulting private application
is SHA-256 `784622B1387A0D02676FD9A127932110831AB745439389F95CF298F26B0D7533`.
It is frozen as `zima-cad-cpp-scene-validation-baseline.exe` before changing
validation. The added preflight matrix passes on the original code in
`scene-validation-baseline-checks.log` (1.02 seconds); exact acceptance and
diagnostic outcomes are captured in `scene-validation-baseline-outcomes.json`.
Serialization's earlier history checks can diagnose malformed identity before
scene validation; the baseline records those distinct outcomes instead of
assuming one error message for both callers.

### Shared scene validation without materialization (accepted)

The candidate extracts the existing definition, occurrence identity, triangle
index/alignment and legacy cut-target checks into private `scene_validation.hpp`.
`build_scene()` consumes those same checks and keeps its display construction.
`serialized()` runs them directly against the immutable component packets,
including the exact occurrence-prefixed face identities and built-in Part
Origins. It retains authored construction generation and annotation-frame
validation, while omitting component display transforms, allocations and bounds.
All ordinary serialization checks and the original confirmation implementation
remain active. No output fields, native versions or persisted contracts change.

The first four native tests pass in 7.70 seconds (`scene-validation-native-checks.log`),
including exact agreement with all 56 frozen preflight outcomes and diagnostics,
the negative confirmation cases, source invalidation, failed second OK, repair,
native persistence and Undo/Redo. Additional native serialization/import/history
checks and actual GUI checks are running. Representative A/B timings are pending;
this candidate is not yet accepted. Localization review: all diagnostic strings
are moved existing strings; there is no new user-visible text. Linux is unverified.

Seven additional native tests pass in 17.30 seconds, covering native documents,
Assembly reference summaries, import, history editing/cursor, reference curves
and Sketch Properties (`scene-validation-extended-native-checks.log`). Four GUI
checks pass: command scene including failed confirmation `tab-0a0ee2c0`, refresh
scope `tab-37637856`, reference tools `tab-9ad50df5`, and history cursor
`tab-5f14f16e`. The tested candidate is SHA-256
`4546AF25A07FE95D973305A8E187353A9854017E62AB47200B50565EC374A02B`.
Frozen A0/B0/A1/B1 confirmation runs are now in progress with native scene
instrumentation enabled equally for both versions. Acceptance also requires
one input-validation scene in each baseline calculation and zero in each
candidate, in addition to the existing complete material/identity/state checks.

All four frozen runs completed successfully. `build/scene-validation-comparison.json`
records complete Point Feature confirmation at **9,558.480 -> 6,500.495 ms**
(32.0% reduction). The two pairs are 9,220.53 -> 6,636.41 ms and
9,896.43 -> 6,364.58 ms. The calculation wrapper, including preflight, falls from
2,778.990 to 23.615 ms; that phase improvement is not the whole operation's
speedup. Exactly one unused validation scene is materialized in each baseline
calculation and none in either candidate. Both candidates preserve the complete
material coordinates, triangles, face/occurrence identities and component data,
create exactly one ordinary transaction and perform zero Body calculations.
The private benchmark fixture is not saved. Keep the candidate.

Opening the source Assembly was not optimized by this change. Confirmation still
takes several seconds, predominantly to assemble and publish its restored scene.
The next audit measures all existing Properties routes on this accepted binary;
do not infer their speed from this Point confirmation result.

### Follow-up audit on accepted validation binary

`validated-properties-audit-properties` passes four opening/closing cycles each
for Construction Point, Point Feature, Pattern and immediate Component. All
unchanged Cancel/OK cycles preserve the document, camera and material, and
perform zero Body calculations. Construction Point opens in approximately
1.01-1.13 s; the immediate Component opens in approximately 0.28-0.30 s.
Point Feature opens in 9.41-9.95 s and Pattern remains around 9-10 s. Their
unchanged close/restore paths take about 0.24-0.28 s with no GPU upload.
Opening those history features still publishes the real rollback scene and
uploads its geometry. Scene construction, reference preparation, CPU presentation
and shading/connectivity preparation remain measurable costs; the fast close
path does not establish a fast opening. Peak sampled private memory is 19.04 GB
for this complete verification run, so adding large retained geometry copies
also needs a memory justification.
