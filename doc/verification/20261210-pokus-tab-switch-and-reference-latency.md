# POKUS tab switching and reference latency, 2026-12-10

## Scope and reproducible fixture

Follow-up to `20261210-pokus-active-editing-performance.md`. The user reported
that switching from an unchanged subassembly tab to its parent was still slow,
and that confirming a face for a new Extrusion still delayed the placement table.
Closing a source tab and switching between two open tabs are distinct paths.

The initial private POKUS fixture, machine and native dependencies were unchanged
from the preceding record. The initial fixture was later found incomplete, as
explained below. GUI probes run on a private Windows desktop without concurrent
compilation. All fixtures remain unsaved. Result directories below are under
`build/verification`.

## Open-tab scene retention

Preparing the outgoing Assembly overwrote the single source stamp associated
with the parent's parked viewer packet. The parent then rebuilt its prepared
scene on return. Retention now keeps separate stamps for the parked and outgoing
packets and uses the existing viewer swap operation. The viewer still retains
only one displaced GPU packet. Source runtime identity, current data generation
and scene publication are checked before reuse; source refresh precedes that
check. Reference snapshots, annotation metadata and active-occurrence context
travel with their corresponding stamp.

| Actual mouse tab switch | Before | After |
| --- | ---: | ---: |
| Subassembly to parent, three samples | 1878–1965 ms | 464–583 ms |
| Parent to subassembly, three samples | 590–644 ms | 231–245 ms |

Records: `pokus-tabs-1210-before` and `pokus-tabs-1210-after`. Each unchanged switch
previously uploaded material and rebuilt adjacency once. Afterward, both counts
and reference-mesh rebuild counts remain zero. Some appearance batches are still
prepared after the swap; no claim is made that every remaining operation is
minimal. Exact material vertices, triangles, reference identities and per-tab
cameras match. Three repeated round trips pass.

The same GUI probe changes a child component's name and visibility, returns to
the parent, and checks each Undo. Hidden material disappears from the parent;
Undo restores its exact original material and references. Changed sources use
the ordinary invalidated-scene path. No tested transition invokes a material
calculation. Closing visible/background subassembly tabs and dirty Cancel and
Discard pass again in `pokus-tabs-close-regression-1210`.
`zima_cpp_component_source_tests` also passes (`pokus-tabs-source-contract-1210.log`).

## Reference measurement scope

Earlier reference probes manually armed row 1 before selecting a face. That
changes the command from automatic creation entry to single-reference entry.
The added automatic-entry probe leaves the initial field active and retains
normal inspection and advancement. Its temporary delegate forwards the existing
cell's painting and size calculation unchanged, then timestamps completion of
painting the changed text. A separate model notification records text assignment.
The probe adds no forced repaint or additional event pumping to the timed click.

In `pokus-new-profile-auto-paint-1210`, first-row Extrusion assignment measured
35.5–39.8 ms and completion of cell painting 143.2–170.9 ms. Revolution measured
35.8–41.0 ms for assignment and 157.8–164.7 ms for painting. Both commands were
opened afresh twice in a nested active Part. Exact selected support and placement
equations, unchanged document state, Cancel, and zero material calculations,
base uploads and reference-mesh rebuilds pass.

These initial measurements did **not** reproduce or resolve the user's reported
long delay. `pokus-new-profile-auto-reference-1210` used an older
verification object that did not recognize the automatic-entry flag; it is not
evidence for the automatic-entry measurements above.

## Full-fixture and ordinary-application reproduction

`pokus-user-reference-trace-1210/stderr.log` records the user's actual interaction
in the installed application (EXE SHA-256
`c6ed2c27c638adce9806e7307af6ca61967b588b741d64f2bdf8de22f9e59ce4`).
Three successive new-Extrusion reference confirmations took 7793, 5521 and
5721 ms inside mouse dispatch. Dialog assignment took 35.6, 35.0 and 30.2 ms;
subsequent full-scene completion took 7754, 5471 and 5678 ms. The blocked event
loop prevented the updated row from painting. The trace also retains Sketcher
transitions, changed subtractive OK and return to Assembly. Changed OK's settled
material calculation took 572 ms, followed by 8293 ms of close-scene preparation.

The original Assembly and initial copy had identical native bytes, but loading
the original produced 1,570,767 triangles versus the copy's 324,466. The fixture
script scanned uncompressed JSON only; compressed `zima-shared-cache-v2`
subassemblies hid additional native source paths. Correct preparation expands
their `zstd-base64` envelopes, recursively copies dependencies and verifies every
copied file's SHA-256. The corrected closure contains 263 files (133,785,863
bytes). Its first displayed scene matches the original counts: 1,526,753 vertices,
1,570,767 triangles, 155,489 display edges and 162,981 reference edges.

`pokus-complete-auto-baseline-1210` reproduces the delay on that full private
fixture. First-row text assignment is about 7–8 ms, but text painting takes
17.6–18.3 seconds on the larger automatically selected Part. This is a different
active Part from the user's live trace; the two timings are not an A/B comparison.
The probe passes exact selected-support equations, draft/Cancel state, camera
and material counts, and performs no material calculation. These are baseline
observations, not a completed performance fix. Earlier tab and Sketch timings
must also be rechecked against the corrected fixture before generalizing them.

Localization review: no user-visible strings changed. No document format,
placement solving contract or stored reference representation changed. Linux
and other GPUs were not tested in this follow-up.

## Native dimensions and full-scene command retention

The full fixture has two persisted `placement-reference:` dimensions belonging
to passive descendants. They are ordinary scene data, with visibility controlled
by the existing Assembly dimension filter. The command/activation gates treated
any base dimension as an active inspection and disabled material retention.
They now permit these native dimensions when no construction inspection is
active. Actual input generation, full-history, rollback, Origin and preview
guards remain unchanged. The new GUI checks compare the persisted dimensions
exactly, in addition to material and reference identities.

`pokus-complete-input-diagnostic-1210` confirms this gate on nested Part 60:
all other input-retention conditions pass, but two base dimensions prevent reuse.
Its Extrusion first-row paint baseline is 15169–15311 ms. The fixed candidate
in `pokus-complete-reference-rows-1210` paints the first row in 214.7 ms and the
second in 249.9 ms, with zero base publications, uploads or reference rebuilds.
These are preliminary observations: that run stops at an incorrect test
expectation of exactly two combined rows. Automatic FRONT/TOP rows are also
present. The corrected probe compares the two exact support identities including
their occurrence paths, rather than counting combined positional/orientation
rows. An earlier diagnostic run's access violation was in the timing probe:
the table temporarily has no second row while rebuilding preceding rows. The
probe now guards the absent item. Neither issue changed product placement code.

The owned-profile lifecycle probe also identified a verification assumption:
passive native mate dimensions need not belong to the active Part. The full-scene
oracle now retains and compares their world frames and exact occurrence paths;
its active-occurrence assertion still applies to command-owned dimensions.

## Remaining tab appearance work

`pokus-complete-tabs-1210` passes all material/reference/camera and source
invalidation checks on the full fixture, but unchanged parent returns still
take 1564–2419 ms. Appearance preparation spends about one second flattening the
whole Assembly merely to inventory occurrence paths. Subsequent swaps also
rebuild surface batches because the outgoing packet is stamped with the
destination's already-published styles.

The follow-up retains the small appearance path inventory beside each tab's
existing runtime/generation stamp; current styles are still read normally.
Viewer swaps preserve the outgoing style stamp and batch validity captured by
`retain_scene_on_replacement`, instead of assigning the destination styles to
the outgoing packet. The unchanged-tab probe now additionally requires zero
surface-batch rebuilds.

## Full-fixture validation of the corrected candidate

Candidate EXE SHA-256:
`412125ba8548358e7d433215ac4d608825a8d45086e2f6951276dd18ad921e14`.
The following Windows GUI runs were serial, without a concurrent build, using
the complete 263-file private fixture and unchanged original source files.

- `pokus-complete-reference-validated-1210` passes two fresh Extrusion and two
  fresh Revolution sessions, with two actual automatic-entry face picks in each.
  Extrusion row 1 paints in 165–195 ms and row 2 in 187–209 ms. Revolution rows
  paint in 165–176 ms. Text assignment alone takes 3.5–9.1 ms. Each confirmation
  has zero base publications, uploads, reference rebuilds and history evaluations.
  Exact support identities and occurrence paths, placement equations, persisted
  passive dimensions, draft state and unchanged Cancel all pass. On this same
  nested Part, the diagnostic baseline's first Extrusion row took 15.2–15.3 s.
- `pokus-complete-tabs-appearance-1210` passes three real mouse round trips:
  subassembly to root 179–216 ms, root to subassembly 113–115 ms. The destination
  is first presented in 14–16 ms; the longer numbers include completion. Every
  unchanged switch has zero GPU uploads, adjacency/reference builds and surface
  batch rebuilds. Exact geometry, identities and cameras pass. Subassembly rename,
  visibility changes and their Undo correctly invalidate reuse and update the
  root; those changed-source refreshes still take 7.7–8.8 s and remain a separate
  optimization opportunity. No geometry calculation or fixture save occurs.

These results establish the reference-click and unchanged-tab improvements.
Changed Part confirmation/return and the full Sketch lifecycle are separate
checks; these numbers do not establish that the entire editing route is fast.

## Current edited material and return to Assembly

An ordinary complete single material Body with no displayed idle Sketch,
construction, rollback or inspection now consumes the refreshed native root
packet directly. Its visual active Body Origin uses the existing activation
overlay. Exact Origin references already belong to the native packet. Hidden,
derived, linked or scaled Bodies and other editing contexts keep the established
override. The root must have no local authored Sketch/construction/cut/symbol
presentation and a complete history cursor for this conservative path.

The native publication explicitly prepares root references even while the Part
owns editing. Ordinary root-only reference consumers retain their original
ownership predicate. Return validates the same runtime, generation and publication
before reusing material; changed sources still require a fresh publication.

`pokus-complete-active-hole-baseline-1210` passes changed Hole, all repeated source
occurrences, exact root/nested analytic references and Undo/Redo, but returns take
7149.9, 5091.1 and 7436.1 ms. `pokus-complete-active-hole-native-1210` passes the
same fixture and operations at 149.8, 155.3 and 158.4 ms, respectively, and asserts
zero publications, uploads and reference rebuilds on all three returns. Its EXE
SHA-256 is `aea0fc3e4391c349e8313fc992057c83ae81f25f88c3695d680830b983d5fb0c`.

`pokus-complete-subtractive-ok-1210` additionally seeds a small native circle as
a private new Extrusion draft and uses the real subtractive Properties OK. It
passes confirmation, every repeated source occurrence, return, exact analytic
references and Undo/Redo. Draft construction is fixture setup, not evidence for
mouse drawing. OK is still 8132 ms, including 627 ms of settled calculation and
4779 ms of scene closing/publication; return is 164 ms. This is not an instant OK
claim. EXE: `ab7baacb4a63c5bf5448d5fc4511456ab49dfd22158eb9e600147c6d556b5839`.

## Full-fixture Sketch follow-up

`pokus-complete-owned-rectangle-1210` passes actual four-sided mouse drawing in
new Extrusion, native shared corners and orthogonal nondegenerate sides, finish,
reentry with identical definition/frame, Cancel and the complete scene/work-plane
oracles. Second click is 145 ms; finish/return is 410 ms. Entry is 1184–1222 ms,
including 909–910 ms of normal camera alignment. Forced full-scene oracle work
after those timings is a correctness comparison, not normal command latency.

The broader independent Sketch probe `pokus-complete-sketch-nested-1210` exposed
the same passive-dimension gate in standalone Sketch Properties. Before its fix,
opening took 10844 ms, entry 8379 ms, rectangle second click 7530 ms, and dragging
15371–15834 ms. The diagnostic was intentionally terminated after collecting
these baselines (122 seconds); it is not a completed correctness result. The
new Sketch/return/inspection gates now share the native-dimension predicate;
source, context and publication guards remain in place. The completed full-fixture
reruns are recorded below.


## Final five-context matrix and changed-OK comparison

All five full-fixture GUI matrix runs pass with EXE SHA-256
`504eca5df83cc32ddc744df831df7606369312b0cddb2507047a2a5e402d6df3`.
The real mouse rectangle, repeated corner dragging and driving-dimension edits,
locked dimensions, private and document Undo/Redo, existing Sketch inspection,
unchanged OK and Cancel retain their native equations and source identities.
Times below include completion and the first rendered result, in milliseconds.
Entry includes approximately 0.9 seconds of the established camera animation.

| Context | Open Properties | Enter Sketch | Rectangle second click | Return to Properties | Confirm new Sketch |
| --- | ---: | ---: | ---: | ---: | ---: |
| Nested Part | 485 | 1177 | 168 | 370 | 2599 |
| Immediate Part | 344 | 1144 | 191 | 306 | 1899 |
| Active subassembly | 402 | 1160 | 188 | 323 | 1254 |
| Root Assembly | 1033 | 1175 | 191 | 399 | 1250 |
| Separate Part tab | 783 | 1534 | 533 | 532 | 849 |

The Assembly-context interactive steps retain material and exact references with
zero base uploads and no material calculation. The separate-Part path remains a
separate implementation route: it may publish annotations/reference packets;
its timing is a measured comparator, not a claim that every context performs
identical work. The native dimension matrix and finite GUI coverage described
in [the earlier record](20261210-pokus-active-editing-performance.md#correctness-matrix-and-limits)
remain applicable; not every dimension kind was repeated in the large GUI fixture.

The same executable and unchanged full fixture provide a controlled changed-OK
comparison. `pokus-complete-subtractive-ok-override-1210` forces only the former
active-Part occurrence-override presentation; it passes all correctness checks.
`pokus-complete-subtractive-ok-final-1210` exercises the new native packet path
and additionally requires zero rebuilds on return. Both runs were serial.

| Operation | Former occurrence override | Current native packet |
| --- | ---: | ---: |
| Real subtractive Extrusion OK | 17727 ms | 9007 ms |
| Settled geometry calculation within OK | 790 ms | 705 ms |
| Closing scene preparation/publication within OK | 12248 ms | 5442 ms |
| Return after changed Part | See baseline log | 175 ms |
| Return after Undo / Redo | See baseline log | 250 / 215 ms |

This reduces the measured complete OK by about 49%; it does not make changed
material confirmation instant. Changed geometry still requires preparing and
uploading the full 1.57-million-triangle scene. Further work on that cost is
separate from the now-retained unchanged and draft interaction paths. No
precision, display geometry or persisted reference data was reduced.

Final regression runs on the same candidate also pass:

- `pokus-complete-close-final-1210`: unchanged subassembly closing 317 ms,
  background close 409 ms, dirty Cancel 65 ms; exact material/reference and
  camera checks pass. Dirty Discard correctly reloads source state and remains
  10.7 s, with no fixture writes.
- `pokus-complete-appearance-final-1210`: actual Ctrl selection, batch source
  appearance and five-language UI checks pass (16.042 s total).
- `pokus-native-final-1210.log`: all five native dimension/dragging, component
  source and Sketch Properties contracts pass (6.22 s total).
- All 263 original user source files still match their recorded SHA-256 values.
  Localization coverage again passes all five languages, 6048 keys and 5589
  source calls, with zero missing translations. There are no new UI strings.

These are pre-release development candidate results. Exact committed release
provenance and packaged acceptance must be recorded separately before delivery.
Linux, other GPUs/DPI settings, arbitrary multi-Body/history combinations and
all dimension kinds through the large-fixture GUI remain unverified here.
