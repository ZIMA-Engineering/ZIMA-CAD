# Sketcher confirmation and unified feedback — 2026-12-07

## Scope

Presentation of existing Sketcher actions after the published Windows
2026120701 release. The localized Tree heading receives its Sketch icon and
the existing OK/Cancel actions. Optional transparent 64-pixel View controls
occupy the upper-right corner and use those same QAction objects. The global
`Sketcher/ViewConfirmation` preference defaults to true. Tree controls remain
available when the View controls are disabled or the canvas is too narrow.
Dimension command artwork depicts a dimension line, arrows and extension
lines; its semantic color is yellow. The main constraint command uses green
link artwork. Both follow live application palette changes.

The bottom status strip is removed. The existing message publisher feeds
Vladimir; operation outcomes and errors remain visible when idle hints are
disabled. The update-available link retains its Settings action. The existing
central activity shows only elapsed seconds, following the user's final
refinement during verification. There is no percentage bar, phase label or
spinner in the central overlay. Nested activities share the same monotonic
clock. Completed results appear through Vladimir, including elapsed seconds.
The hidden status publisher retains its exact diagnostic text and existing
operation bookkeeping; presentation does not alter that internal contract.

No geometry, placement, native document format, solver or transaction algorithm
is changed. In particular, ordinary Sketch edits still use their existing
incremental history. Cancel remains enabled where the existing private
Sketch draft supports discarding, including ordinary Sketches opened through
Properties; moving its button does not create
a new rollback contract.

## Verification matrix

| Area | Applicable variants / checks | Status |
| --- | --- | --- |
| Translation catalogs | cs/en/de/fr/ru, matching 3,990 keys, nonempty values, preserved placeholders | Static validation passed |
| Sketcher UI | All five languages, Light/Dark, 18 successive tool transitions per combination, localized heading/icon, matching QAction identities | Passed |
| Confirmation | Actual mouse press/release on View OK in Dark and Tree OK in Light; editing ends; no duplicate right-panel buttons | Passed |
| Layout/navigation | Narrow Tree, controls within canvas, guidance clearance, transparent gap between View buttons | Passed |
| Preference | Actual Settings OK off/on, persistence, Cancel restoration, Tree controls retained | Passed |
| Model invariance | Document revisions and body-calculation counter unchanged by presentation/tool transitions | Passed |
| Feedback | Real missing-reference message, idle preference, mandatory warning visibility, update notice, bottom strip absent, File Manager header without overlap | Passed |
| Dependent editing | Twelve Sketch exit cases with successive dimension edits/drags, Properties Cancel, draft/document Undo/Redo and native reopen | Passed |
| External supports | Owned profile external-reference/projection entry, Cancel, OK persistence and reopen in the existing six-scenario test | Passed |
| Progress | Seconds-only FEM display, determinate/indeterminate work, monotonic nested activity, completion and failure feedback | Passed |
| Platform | Windows Qt 6.11 / OCCT 8.0.1 | Build and focused native checks passed |
| Platform | Linux | Not executed on this Windows host |

Initial Windows build passed. Its Tree/View UI matrix passed all ten
language/theme combinations in 27.160 seconds, including Settings OK/Cancel,
narrow Tree layout, unchanged document revision and no body calculations.
The initial guidance test passed in 7.011 seconds. The existing Sketch exit
matrix passed in 28.770 seconds: XY/XZ/YZ planes, driving radius/diameter,
fixed/free centers, three successive value edits and drags per case, draft and
document Undo/Redo, Properties Cancel and native save/reopen (12 cases).
These are verification run durations, not performance improvement claims.
The refined DPI artwork and non-canvas feedback header passed the toolbar
matrix in 25.515 seconds and guidance in 7.047 seconds. The Sketch exit matrix
passed in 27.765 seconds with actual mouse confirmation/cancellation in both
Tree and View. Visual inspection covered native Czech Light/Dark screenshots.
The final seconds-only build passed the activity lifecycle test (4.25 s),
the guidance GUI test (6.660 s), the FEM Body GUI matrix (106.831 s) and the
owned-profile external-reference test (15.380 s). The FEM matrix covers the
existing load, thermal, measurement, cache, failure, Undo/Redo and native reopen
contracts as well as visible seconds in all five languages and both themes.
Visual inspection of the final Czech Light/Dark FEM captures confirms a small
central seconds label and no percentage bar or bottom status strip.

Evidence is under `build/verification/sketch-confirmation-1207/`:
`toolbar-final`, `exit-final`, `guidance-seconds`, `fem-seconds`,
`owned-profile-scoped` and `activity-seconds.log`. The final build log is
`build/verification/sketch-ui-build-seconds-only.log`.

During intermediate FEM verification, the styled parent's separate label paint
was not observed by the previous whole-progress-bar paint spy. A standalone Qt
probe confirmed this observation mismatch. The user's later explicit removal of
the percentage bar superseded that presentation and its percentage paint check;
the final test now requires visible, localized seconds and an absent bar.
Another intermediate check caught elapsed presentation being appended to the
shared diagnostic publisher. The publisher now retains the original diagnostic;
only Vladimir adds the elapsed duration. The original exact-diagnostic and
unchanged-revision assertions remain, with an additional visible-result check.
The first owned-profile invocation accidentally combined the full-console flag
with the dedicated owned-profile flag. The earlier full-console dispatch took
precedence; that isolated run was stopped and is not acceptance evidence. The
dedicated flag alone passed in `owned-profile-scoped`.

The UI matrix is not a new verification of every solver constraint. Geometry
types, driving/reference states, locked/unlocked states, selection order,
contact sides, native/external supports and trimming retain their existing
implementations. The checks above cover the affected presentation and established
circle/edit/exit and owned-profile reference scenarios. They do not establish
exhaustive solver coverage for all geometry or reverify every trimming/contact
combination. No native document or solver contract was changed.

## Release boundary

The published Windows 2026120701 archive remains immutable. These source changes
belong to subsequent development and are not represented as already included
in that release. PDF viewing/printing remains recorded follow-up work; Print
belongs in the future PDF Tree header, without a right command panel.

## Local development delivery

The implementation was committed as `731e803b8` and the accepted GUI copied to
`build/cpp-windows-release/zima-cad-cpp.exe`, the unchanged root BAT target.
Installed SHA-256:
`5929d26c76760c061744bf32aeff7a9b43303d04b070c183c47f82e469cf4e35`.
All 224 DLLs carried by the tested GUI runtime matched the installed copies.
The prior GUI was backed up and hash-checked. The BAT, user configuration,
`qt.conf`, CLI and updater were hash-checked unchanged. No user process was
terminated for delivery. The actual installed GUI then passed the isolated
guidance/seconds/Settings test in 7.363 seconds (exit 0).

Private delivery receipt, prior GUI and installed-runtime smoke evidence:
`build/verification/postrelease-sketch-ui-delivery-20261207/`.
The local executable was built from the reviewed working changes before the
commit; its embedded base build identity is not a new signed release identity.
No public tag, published package or website was changed by this delivery.
