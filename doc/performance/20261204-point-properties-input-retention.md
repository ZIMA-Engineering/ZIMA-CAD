# Repeated Point Feature Properties input retention

Status: accepted after paired timing, command GUI, native source-handoff and
large-scene navigation checks. Packaged Windows and Linux remain unverified.

## Lifecycle and scope

An edited root Assembly Point Feature with an empty owned reference Sketch
currently builds its complete rollback scene, placement reference packet, picking
indices and GPU buffers on every opening. Closing already restores its retained
full-history presentation. The candidate lets that restoration keep the displaced
input in the same single retained-scene slot. It also moves the command's exact
placement packet into a single optional window-owned entry after its consumers
have been destroyed. Reopening the same unchanged feature moves it back and swaps
the retained input into the View, retaining the current full-history scene for
Cancel or unchanged OK. Cold opening still prepares the real history boundary.

Reuse requires the exact document runtime identity, source generation, feature,
normal publication, root editing context and local/occurrence Origin visibility.
Restoring the input additionally checks its presentation/inspection state and
the existing viewer flags. Source refresh remains before restoration. Changed
definitions, another publication, nested activation, nonempty Sketches and
unsupported preview states use the established preparation path. Owned Sketch
entry cannot retain this command input. The retained GPU buffers must be owned,
not borrowed, and active Sketch/results packets are excluded.

The cache is disposable and bounded to one input and one reference packet. It
introduces no native data or sidecars and changes no placement solver, tolerance,
reference identity or confirmation semantics. Its resident memory cost must be
reported alongside cold and repeated timings. A repeated-opening result does
not establish cold-opening latency.
Each entry records its owning View. Any other scene refresh explicitly retires
that View's retained input and the unused reference packet, including tab changes;
the matching Point command consumes its entry before its own refresh.

## Required acceptance

- Actual Point/Pattern Properties, full rollback packet and reference identities,
  Tree history boundary, repeated previews and mouse reference entry.
- Cold versus reused operation counts; force a fresh packet/upload and compare
  exact geometry, framebuffer, references and camera.
- Cancel, unchanged OK, changed OK, Undo/Redo, save/reopen, source visibility and
  source geometry invalidation, nested activation and transition through Sketcher.
- Viewer/appearance and affected native contracts; five-language localization
  review (no user-visible text is introduced by this candidate).
- Alternating complete large-Assembly measurements with cold and repeated
  openings reported separately, memory sampling and navigation/picking checks.

Windows final command GUI and paired performance checks pass. Linux and
packaged-runtime verification remain unperformed. The user's normal executable
and documents are unchanged.

## First prototype evidence

Before the explicit cross-context retirement follow-up, actual Windows GUI
checks passed: `ASSEMBLY_COMMAND_SCENE` (`tab-c825fff1`),
`ASSEMBLY_HISTORY_CURSOR` (`tab-93fbd00a`) and `EXTERNAL_MIDPOINT_UI`
(`tab-887f0b6c`). The command test requires at least one actual retained input
restoration, zero uploads for that opening, exact fresh-versus-retained rollback
packets/framebuffers, correct downstream suppression, mouse reference selection,
unchanged closes, changed OK, Undo/Redo, native reopening and nested activation.

One isolated large-Assembly exploratory process passed all complete-operation
checks (`build/point-input-retention-probe-properties.*`): cold Point Feature
opening 9255.840 ms, repeated openings 467.497 / 454.465 / 467.202 ms; Cancel
230.070 / 221.335 ms; unchanged OK 240.610 / 259.086 ms. Only cold opening
uploaded geometry. Each transition published one scene and performed zero body
calculations; document, camera and material checks passed without saving the
fixture. Peak working set was 18,071,879,680 bytes and sampled private bytes
19,032,133,632. This single process supports proceeding to paired measurements,
not an accepted before/after speedup percentage or a cold-opening improvement.

Follow-up verification adds actual source geometry editing between sessions and
the Point-to-Sketch private editor transition. Its completed results and final
alternating A/B measurements are recorded below.

The expanded command GUI check (`tab-4f03374e`) passed the private Sketch
transition and rejected reuse after an actual source geometry change, but its
fresh rollback still displayed the older source height. The retained-scene guard
was not the cause: `AssemblyCut::input_component_bodies` retained the earlier
source while ordinary display used the current Part. Source refresh now rebinds
existing rollback input entries to current immutable component snapshots only
where `owns_component_result` is false. Material-cut-owned and derived component
results and their input snapshots remain unchanged until explicit regeneration.
No reference solver or native format changes. Rebinding inserts no occurrence
absent from an existing boundary and runs after recursive source hydration too.
Native tests cover all four datum types, current Part edits, repeated unchanged
refresh, material-owned exclusion, source Undo/Redo and native hydration. Actual
GUI source-edit verification must pass before this candidate is accepted.

Native follow-up checks pass (`point-input-retention-native-checks.log`):
appearance 25.91 s, five-language translations and actual controls 21.29 s,
viewer 1.32 s, Assembly contracts 0.94 s and exact midpoint placement 1.94 s
(51.81 s total). The separate 144-case editing-layer presentation matrix passes
in 15.54 s (`point-input-retention-editing-layer-checks.log`). This includes the
original midpoint implementation restored after the rejected storage experiment.

Source-handoff and GL follow-up native checks pass: component-source opening
0.33 s, Assembly history cursor 0.43 s and cut history 0.61 s
(`point-input-source-native-checks.log`); final appearance/owned-and-borrowed
buffer exchange 29.74 s and Assembly profile/source-handoff contracts 6.79 s
(`point-input-source-native-rechecks.log`). The first new framebuffer fixture
sampled the camera before its 850 ms animation had ended; it now waits for the
ordinary completed camera state before taking its oracle. The existing immutable
input test still requires the retained old copy and its serialized data to remain
exact, but now requires the live reference input to share the current source
instead of requiring historical geometry to remain pinned in the live datum.

Final Windows command verification passes after the handoff fix:
`ASSEMBLY_COMMAND_SCENE` (`tab-14ae578b`), `ASSEMBLY_HISTORY_CURSOR`
(`tab-8fd247e4`), `EXTERNAL_MIDPOINT_UI` (`tab-435510be`) and `REFRESH_SCOPE`
(`tab-fcf10951`). The previously failing actual source-height/rollback check,
source Undo, private Sketch round-trip, edited Pattern, native reopen and nested
activation all complete. See `build/point-input-source-final-gui-checks.log`.
The further native case for a closed intermediate Assembly's datum input passes
within the final Assembly profile suite (5.87 s,
`build/point-input-source-nested-checks.log`). It refreshes a still-closed nested
Assembly, promotes its cached definition to an open source and verifies its
datum input shares the exact current Part, without opening or calculating that
Part. The original copies/Undo snapshots and material-owned cut inputs remain
covered separately.

## Alternating complete-operation measurements

Four fresh processes used the representative ZE0064 Assembly in A0/B0/A1/B1
order, serially without concurrent builds or test runs. Each process measured four
actual Point Feature Properties openings, two Cancels and two unchanged OKs.
The benchmark saved no fixture edits. Baseline SHA-256 is
`671A6C90716DA9619FFBE965B380010EB61ED4E14CE915F629950D009BF71E5A`;
candidate SHA-256 is
`846E7F1E3FB496503FEE7CAC5E92C159BC04E1E4E2FF7832C5BF971183630BDF`.
Both executable hashes stayed unchanged throughout measurement.

| Complete operation | Baseline median (ms) | Candidate median (ms) |
| --- | ---: | ---: |
| First opening in each process | 9487.110 | 9521.115 |
| Subsequent openings of the unchanged Point | 9737.475 | 442.570 |
| Cancel | 262.620 | 235.574 |
| Unchanged OK | 271.444 | 225.799 |

Repeated opening improves **95.45%** (about 22 times faster), with both pairs
improving: 9670.130 to 457.687 ms and 9804.820 to 431.706 ms. First opening shows
no established improvement: one pair is slower and the other faster; the pooled
median increases 34.005 ms (0.36%). The cache does not remove its initial work.
Closing improves in these runs, but this evidence does not isolate a separate
close-speed mechanism. Do not extrapolate these timings to all commands.

Each opening publishes one correct rollback scene. Baseline uploads material on
all four openings; candidate uploads only on the first. Every close publishes
one normal scene and uploads no material. All measured operations preserve exact
material, camera, authoring state and zero body-calculation counts.

| Run | Peak working set (bytes) | Peak sampled private bytes |
| --- | ---: | ---: |
| A0 | 18,041,094,144 | 18,962,120,704 |
| B0 | 18,045,882,368 | 18,967,719,936 |
| A1 | 18,078,875,648 | 19,014,561,792 |
| B1 | 17,995,223,040 | 18,893,307,904 |

Observed peaks are comparable; one-second sampling is not an allocation-peak or
exact retained-memory measurement. The bounded input remains disposable when its
source, context or publication changes. Machine-readable evidence is
`build/point-input-retention-comparison.json`; raw operation/native-I/O logs and
memory samples use `point-input-retention-<a0,b0,a1,b1>-properties.*`.

## Final navigation and retained baseline

`point-input-retention-final-navigation` passes with the same 64 ordered hover
candidates and identity SHA-256
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Six of seven golden frames are byte-identical; the remaining shaded frame differs
in 12 channels by one level, within the established tolerance. Twelve orbit
frames in each of three display modes, three pans, three zooms and actual mouse
rotation retain document state and body-calculation count, with zero material
uploads; pan and zoom also require zero reference rebuilds.
The tested executable is frozen as `zima-cad-cpp-point-input-accepted.exe` with
the candidate digest above. The ordinary development launcher/runtime has not
been replaced, and this result does not complete the broader release backlog.
