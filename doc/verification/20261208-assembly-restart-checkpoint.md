# Assembly and mechanism development: restart checkpoint

Status: work saved before the user's requested PC restart on 2026-12-08.
This is a development checkpoint, not a release acceptance record.

## Priority agreed with the user

Finish mechanisms and their necessary Assembly repairs, verify them, and publish
the next Windows release on GitHub. Defer the documentation hierarchy rewrite,
general C++ cleanup and further broad performance/data-structure review until
after that release. Flexible Part deformation remains deferred to a later release.

The user closed ZIMA-CAD and saved the robot. Work below uses isolated fixture
copies. Original robot, private manufacturer library and Toyota documents have
not been converted or overwritten. Do not stage private model files or the user's
independently modified `config/config.ini`.

## Verified changes

- Authored Feature Planes expose an exact analytic Plane reference. Assembly
  placement no longer depends on fitting a plane to display triangles. The
  previously rejected robot placement succeeds on the isolated copy.
- An in-memory `ComponentPlacementContext` prepares the component dependency
  graph. Dragging evaluates the selected component; release evaluates its
  downstream branch in dependency order. Changing reference identity or the
  source geometry packet invalidates reuse. This is not a persisted sidecar.
- The native 64-Plane chain matrix verifies reverse component storage order,
  exact offsets, native reopening, missing-reference propagation, last-frame
  retention and repair. A selected branch visits 33 components and agrees with
  the complete solve; preview visits only one. No material calculation occurs.
- First failed component OK preserves a private draft. Unchanged second OK
  saves the unresolved definition; the component retains its last valid frame.
  The shared confirmation source/input guard and ordinary Undo are retained.
- A Tree reference click is consumed once, through `itemClicked`. Previously
  `itemSelectionChanged` consumed it too and automatic advance filled two fields.
- Suppressing a component retains its authored references, placement and validity;
  it does not try to resolve that component from the suppressed picking scene.
- GPU rigid presentation handles component motion without rebuilding the complete
  material packet per mouse event. Retained scene Undo/Redo also accepts immutable
  Assembly mate dimensions, which travel with the retained packet.

The current native property tests passed, including existing behavior and the new
chain/confirmation tests. Logs are in `build/verification/placement-native-1208/`:
`component_property_command.log`, `modeling_confirmation.log`,
`feature_parameters.log`, `construction_command.log` and `unit_input.log`.

`build/verification/reference-flow-1208-c/workspace.log` passed actual GUI input:
Origin reveal, automatic advance through three rows, both entry orders, partially
populated rows, middle-click stop, Cancel, save, unresolved second OK and Undo/Redo.

## Measured robot motion

`build/verification/robot-motion-1208-current-c/workspace.log` passed against the
ordinary complete-scene oracle, preserving identities and coordinates within
1e-8 mm. The fixture has 215,791 vertices, 265,928 triangles, 18,708 display edges
and 19,430 reference edges, in an 861 x 767 viewport at DPR 1.5.

- Press ready: 57.1 ms.
- First movement ready: 70.9 ms.
- Subsequent movement ready: 24.9 and 33.8 ms.
- Release ready: 1,625.4 ms, including final scene publication.
- Undo/Redo/Undo ready: 215.2 / 193.3 / 220.1 ms.
- Zero material calculations during motion/history operations.

These are individual measured events on the robot copy, not a p95 benchmark or
a claim that release is instantaneous. The previous repeated scene path took
approximately a second per movement. No Linux verification has been performed.

## Latest built change still requiring its GUI test

Build `build/verification/plane-placement-build-1208-g.log` completed successfully.
It adds radial mate dragging while Component Properties is open. The gesture owns
a private candidate; release updates the dialog draft and settles followers; only
OK commits. Escape restores the preceding draft. Ordinary radial setup reuses
the displayed arm with the correct owning-Assembly transform instead of building
the complete scene to recover that arm.

`cpp/app/rotation_handle_ui_verification.cpp` now tests private draft, Escape,
Cancel, OK, one-step Undo/Redo and the follower's exact plane normal, in addition
to the existing common-picker, signed-180-degree crossing and limit checks.
**This extended test has not run yet. Run it first after restart:**

```powershell
python build/verification/run-native-check-1208.py rotation-context-1208-b '{"ZIMA_VERIFY_CONSOLE_ONLY":"1","ZIMA_VERIFY_ROTATION_HANDLE_ONLY":"1"}'
```

The earlier ordinary radial test, `rotation-context-1208-a`, passed before this
Properties extension. Do not report the extension as verified until the new test
passes. Inspect the result, rather than weakening a failing assertion.

## STEP and persistence

The approved default-off invalid-STEP option and native state are implemented.
The real copied robot STEP integration test passed default rejection (7 parts,
1 skipped), opt-in import (8 parts, none skipped), save, Undo/Redo and reopening
in a fresh native process:
`build/verification/invalid-step-contract-1208-a/results.json`.

Still verify the per-body invalid diagnostic after reopening, the actual import
checkbox and invalid-part GUI presentation, and material-operation rejection.
The component-count check alone does not establish those properties.

The factory inventory checked 1,548 tracked Part/Assembly assets, with zero STEP
import containers and only two Assembly start templates. Evidence:
`build/verification/native-factory-scope-1208.json`. All six start Part/Skeleton/
Assembly templates were rewritten and reopened with the current serializer:
`build/verification/templates-refresh-1208.log`.
**Actual New-from-template GUI verification is still required.** Use
`ZIMA_VERIFY_NEW_DOCUMENT_OPTIONS_ONLY=1` with the native private-desktop runner;
check both mm/in paths and active editable context. Never use `--all-factory`
against the working directory with private untracked models.

The five-language translation contract passed:
`build/verification/translation-contract-1208.log`.

## Outstanding release work

Do not treat every agreed mechanism feature as complete. In particular,
`doc/ASSEMBLY_MECHANISMS.md` still distinguishes implemented planar preparation
from pending pairwise joint authoring, separate Fix to Assembly / Fix Parts
Together commands, partner inspection and transmission GUI integration.
`zima_mechanisms` has a separately verified spatial transmission mathematical
core; that does not make screw/gear/belt/chain authoring available in the GUI.
Audit actual current code and applicable matrices before marking any item done.

Other earlier requested work retains these gaps:

- Slow Part Save after an authored Feature Plane: the legacy construction-command
  metadata-cache fix passed, but the Feature Plane path and complete GUI Save
  are not yet proven fast. Baseline native Save was roughly 6–7 seconds, mostly
  repeated serialization/pooling/compression of unchanged large geometry.
- File Manager non-native rename and single-file copy-name are implemented;
  GUI verification remains outstanding.
- Assembly hover reference labels and hiding unrelated dimensions need their
  corresponding GUI checks.
- Direct Properties purple-origin translation needs representative GUI timing;
  ordinary View robot dragging does not alone prove that path.

No release commit, push, tag or package was created at this checkpoint. Before
publishing, read the release rules in `AGENTS.md`, `doc/WINDOWS_RUNTIME_AND_BUILD.md`
and `doc/DISTRIBUTION_CLEANUP_PLAN.md`. Release archives must use reviewed committed
Git data and exclude private browser data, settings, untracked models and fixture
copies. Preserve the normal root `zima-cad.bat` development launcher.

## Restart and local tooling

At checkpoint time no native build, test or ZIMA-CAD process remained running.
System RAM was not exhausted (about 104 GiB free); the C: drive had only about
1 GiB free. This does not diagnose the reported desktop stutter, and rebooting
will not itself resolve disk capacity. Further builds/packaging require disk
headroom. Remove only verified disposable build/test artifacts, never user work.

Useful local, ignored runners:

- `build/verification/build-placement-1208.ps1` uses MSVC/Qt and parallelism 12.
  Wait for compilation, linking and runtime-copy completion before running native
  tests or editing the same build inputs.
- `build/verification/run-placement-tests-1208.py` accepts native test name suffixes.
- `build/verification/run-native-check-1208.py` runs actual GUI events on a private
  Windows desktop without switching away from the user's desktop.
- `build/verification/run-robot-motion-1208.py` uses the isolated robot fixture.

All edits remain in the working tree. Preserve unrelated changes and inspect the
explicit file list before staging. No broad reset, stash or private-file cleanup.

## Post-restart continuation (2026-12-08)

The requested cleanup removed two superseded candidate ZIPs and the immutable
`windows/` and `source/` subtrees of three obsolete package staging copies under
`C:/zcb/releases/0701/r/`. The retained final 2026120701 ZIP passed SHA-256 against
its signed-release manifest before deletion. Active development binaries, SDKs,
Git worktrees, private browser profiles, configuration, Projects, model backups,
and recent verification fixtures were excluded from cleanup.

The inventory contains 80,441 files and 13,109,259,438 logical bytes. Measured
drive free space increased from 26,904,244,224 to 34,170,380,288 bytes during
cleanup (6.77 GiB); logical file sizes are not the measured space recovered.
Evidence: `build/verification/cleanup-1208/removed-target-inventory.json`,
`result.json`, and `preservation-check.json`. The working-tree path/status list
was unchanged, and hashes of existing modified tracked files, the normal launcher,
and its GUI/CLI binaries were unchanged except for the intentional test edit below.

The first resumed radial GUI run (`rotation-context-1208-b`) failed on reopening
Properties after Cancel. Its synchronous event pump had not dispatched Qt's
deferred deletion, so the prior dialog still owned the editing session. The test
now dispatches `QEvent::DeferredDelete`, matching the existing reference-flow
verification pump. No production dialog or placement behavior changed.

The rebuilt test passed in `rotation-context-1208-c` (7.357 s), including the
private Properties draft, Escape restoring the prior draft, Cancel, OK, one-step
Undo/Redo, follower plane-normal agreement, native save and zero material
calculations during the Properties sequence. The existing common-picker, angle
limit and signed-180-degree crossing checks also passed. This supersedes the
unverified Properties-extension status above.

Actual New-from-template GUI verification also passed against the repository's
current `config/templates` and `config/formats`, for both `mm` (62.448 s) and
`in` (56.365 s), each in cs/en/de/fr/ru. It checks active empty Part/Skeleton
Bodies, enabled modeling and Assembly insertion commands, native save/reopen,
Drawing defaults, naming, and live Light/Dark/Light changes. Logs are in
`new-templates-mm-1208` and `new-templates-in-1208` under `build/verification`.
No template or native format was changed during this continuation.

Localization review at this stage: the only code change was test event
dispatch; it added no user-visible strings. The five-language translation contract
passed (1/1, 34.94 s), recorded in
`build/verification/translation-restart-1208.log`.

These are Windows development checks. Linux remains unverified, and the remaining
mechanism authoring, STEP diagnostics and release gates listed above remain open.
No release commit, tag, package or publication was created by this continuation.

The broader Assembly/mechanism GUI matrix subsequently passed in 103.394 s:
`build/verification/assembly-mechanisms-restart-1208/workspace.log`. It covers
15 four-bar/nested/limited-slider cases, five languages, Light/Dark/Light,
dialog-free preparation/drag/reset/Escape, selected-mechanism ownership, source
invalidation, planar authoring, native persistence and unchanged construction
state during transient motion. It does not cover the still-pending pairwise joint
and transmission authoring commands.

The local CMake runtime-output override had left the normal development EXEs older
than the tested `command-audit-runtime` executables. The override was removed and
the normal GUI/CLI targets rebuilt, preserving the root `zima-cad.bat`. Previous
development EXEs and CMake cache are retained under
`build/verification/cleanup-1208/previous-development-runtime/`. The radial GUI
contract passed again against the normal launcher target (7.038 s):
`build/verification/rotation-normal-runtime-1208/`. CLI build information reports
the existing development identity 2026120701, commit 7497f17a, modified sources,
Qt 6.11.0 and OCCT 8.0.1. This is a local development update, not a new release.

### Invalid STEP and Save regression

Further development used `command-audit-runtime` again, leaving the verified
normal GUI/CLI executables available for user testing. The normal launcher was
not redirected. Candidate verification below completed before starting the
normal runtime update; previous normal EXEs are retained under
`build/verification/cleanup-1208/before-invalid-step-fix/`.

The optional direct-import GUI matrix now accepts the isolated eight-Part robot
fixture through `ZIMA_VERIFY_INVALID_STEP_SOURCE` and
`ZIMA_VERIFY_INVALID_STEP_PART_COUNT=8`. It covers the five-language opt-in
checkbox, default rejection, Cancel, direct insertion, one-step Undo/Redo,
native reopening, per-Part diagnostics, unavailable physical properties, and
the native shared confirmation guard rejecting additive/subtractive calculations
without document changes. The accepted
invalid occurrence's Tree label and explanation are checked in five languages.

The first run, `invalid-step-gui-1208-a` (230.538 s), failed when closing after
Save in the default-rejection case: the live document still reported unsaved
changes. Checkbox localization, Cancel/default reset, seven-Part insertion,
warning, Undo and Redo had passed. A separate CLI reopen/Save/close of that same
native file passed (`cli-save-check.json`); the remaining GUI checks had not run.
Code inspection identified a possible competing idle physical-analysis
publication during Save's nested event loop. The candidate defers idle analysis
and refuses its publication while an explicit operation owns the activity
scope; revision/generation/runtime-identity guards remain unchanged.

The Assembly Tree also lacked the invalid-source explanation. The candidate
passes the existing validity diagnostic through runtime occurrence snapshots,
including nested snapshots, without serializing a new field. The Tree consumes
that flag without calculating geometry or materializing a deferred scene. The
new short label is translated in cs/en/de/fr/ru; the explanation reuses the
existing shared translations.

The first candidate rebuild exposed a compile-time use of PartOccurrence data
on an OccurrenceSnapshot; this was corrected before the next build. The
translation contract run during compilation (`translation-invalid-step-1208.log`)
passed its translation checks in all five languages but failed the existing
Russian material-directory loading check, which has a one-second wait. The
repeat on an isolated desktop without concurrent compilation passed all five
languages and material-directory checks (21.815 s):
`translation-invalid-step-1208-b/`. No material-manager code was changed.

The rebuilt native Save regression passed:
`build/verification/save-properties-invalid-step-1208.log`. It covers physical
analysis, Relations, unchanged Save, concurrency guards, Undo/Redo, nested mass
and Family variants. Its small-fixture timings are not a performance result for
the robot or the outstanding large Feature Plane Save case.

The complete robot run `invalid-step-gui-1208-b` (436.828 s) passed import,
Cancel, warning policy, seven/eight-Part counts, Undo/Redo, Save/close/reopen and
physical-property rejection. It then failed the test's material-operation
assertion: the test had called a bare native recovery command instead of the
Properties confirmation scope. The diagnostic replay
`invalid-step-gui-reopen-1208-a` confirmed that distinction. Bare native commands
may retain unresolved definitions; the shared interactive confirmation scope
owns first-failure privacy. Production material behavior was not changed.

The corrected check uses `ModelingConfirmationAttempt`, as Properties does, and
passed for both additive and subtractive calculations with unchanged document
and revision. The remainder of the matrix passed against the already saved
eight-Part fixture in `invalid-step-gui-reopen-1208-b` (177.073 s): exact invalid
Part count, persisted permission/diagnostics/display geometry, unavailable
physical properties, Assembly and source-Part Tree diagnostics, and visible
localized Assembly labels/tooltips in cs/en/de/fr/ru. Images are in that run's
`work/` directory. `ZIMA_VERIFY_INVALID_STEP_REOPEN` selects this diagnostic-only
replay; it does not claim to rerun import/Undo/Redo. Combined coverage comes from
these runs, not from a single uninterrupted green run.

The material rejection checks exercise the native confirmation mechanism, not
mouse-driven creation of an Extrusion over this robot. An invalid leaf inside a
closed nested Assembly has not received a dedicated GUI diagnostic check here.
Linux remains unverified. A separate performance follow-up is the Part idle
analysis admission check: unlike the worker and native Save checks, it still
admits invalid final boundaries; investigate unnecessary snapshot work without
changing the unavailable physical-property state.

The normal GUI and CLI runtime update completed successfully after those checks
(`build/verification/finish-dev-runtime-1208.log`). The normal runtime then passed
the standard STEP/IGES wrapped/direct GUI import matrix (6.518 s,
`direct-import-normal-1208/`) and radial View/Properties/Undo/Redo matrix (6.540 s,
`rotation-final-normal-1208/`). These two smoke checks ran concurrently on
separate private desktops; their durations are not performance comparisons.
The root `zima-cad.bat` remains unchanged and selects the current normal EXE.
Build identity remains local modified-source 2026120701 / 7497f17a, Qt 6.11.0,
OCCT 8.0.1. No release was published.

`cleanup-1208/continuation-preservation-check.json` confirms the launcher and
user settings retain their original hashes and all changed previously dirty
files belong to the explicit continuation edit list. The two already deleted
manual-mechanism dialog files remain deleted, as recorded before cleanup; they
were not removed by this continuation. No unrelated dirty file was replaced.
