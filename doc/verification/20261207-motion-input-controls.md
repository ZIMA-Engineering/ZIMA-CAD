# Native pointer input and View control checkpoint

Date: 2026-12-07. Baseline: `880ad0224`. Windows release build, shared C++ code.

## Scope and lifecycle

The user accepted the simple relation-entry proposal and delegated its detailed
design. Manual mechanism operation in the existing View remains the active task.
This checkpoint implements its pointer input and control lifecycle; it does not
deliver the workspace command, relation editor or moving material presentation.

Inputs are a prepared native planar mechanism, exact joint anchors, its display
parent frame and rays from the ordinary View camera. Outputs are accepted transient
poses, a light-green guide and purple control, with construction state untouched.
The existing planar solve, source generation guard and source scene publication
remain authoritative. No new document format, native mate kind or template is
introduced. Screw/gear/belt/chain couplings and Part flexibility remain future work.

`PlanarMotionInput` uses ray/plane intersection for angular input and the closest
point on the exact directed guide for linear input. Its drag frame is frozen on
press; input is incremental and retains unwrapped turns. Reversed support order
keeps the handle on the moving support when the other support is grounded and
preserves the native relative-coordinate sign. End-on, backward, zero, nonfinite
and near-center ambiguous rays are rejected. After an undefined direction, the
next valid sample reacquires without a jump. An exactly opposite angular sample
does not guess a winding direction.

Only explicit drive-coordinate limits are clamped. The existing solver continues
to reject other invalid configurations atomically. Pointer sampling advances at
a limit, so reversal acts immediately without hidden accumulated overshoot.
An opaque accepted-pose checkpoint belongs to its originating preparation.
Cancel copies that exact state back; it does not solve a return trajectory.
Foreign or source-stale checkpoint restoration is rejected.

`MeshView` owns a separate transient motion-control callback interface. It uses
the existing camera ray, ordinary drag threshold and marker presentation. No
container-placement callbacks or solving contracts changed. A short click does
not move; release ends input; Escape cancels. Window deactivation, mouse ungrab,
lost-button motion, Hide, wheel navigation, callback retirement and scene
replacement cancel an active gesture once. Double-clicking the control does not
fall through to ordinary dimension inspection. Helpers are display strokes,
not native reference geometry. The command owner must retire callbacks before
destroying their session/controller. The control provider is read once per paint.

## Verification

Final build: `build/verification/motion-controls-build-1207-e.log`, exit 0.
Build and Qt DLL deployment completed before the following serial checks.

| Check | Result | Observed elapsed time |
| --- | --- | --- |
| `zima_cpp_planar_motion_input_tests` | 4,608 accepted pointer-driven poses, 32 combinations of branch, point/axis support, scale/frame, support order and orthographic/perspective rays; exact Cancel, limits, reacquisition and stale source rejection | 1.088 s |
| `zima_cpp_motion_control_gui_tests` | Real `MeshView` mouse/key/window events in both projections and two control palettes; repeated accept/Cancel, eight interruption cases, camera movement, live Light/Dark/Light palette changes | 2.559 s |
| `zima_cpp_planar_motion_tests` | Existing 2,304-pose native adapter and source scene publication matrix, nested/repeated occurrences and lifecycle | 1.678 s |
| `zima_cpp_planar_mechanism_tests` | Existing kinematics, equation, rank, branch, limit and atomic failure checks | 0.163 s |
| `zima_cpp_source_wire_gpu_tests` | Existing ordinary wire selection, metadata replacement, five display modes and theme regressions | 6.967 s |
| Five-language catalog/coverage check | `ZIMA_VERIFY_TRANSLATIONS_ONLY=1`, exit 0 | Separate translation receipt |

The pointer tests independently compare native link positions with the analytic
circle-intersection four-bar oracle. Slider tests cover both support orders and
both ray types. They assert unchanged serialized construction, Undo state and
body-calculation counters. The mean native ray/solve/source-pose publication cost
was 0.030531 ms in this small fixture matrix. This excludes rasterization, GUI
dispatch and OS presentation; it is not a user-visible latency claim.

The View tests intersect the actual float-camera ray independently with the
native plane and check its resulting angle to `1e-10` radians. They separately
bound projection/unprojection error to `1e-4` radians. Treating a projected
double-precision world point as an exact inverse of the View's float matrix was
an incorrect initial test assumption; it was corrected without relaxing the
native ray/solve equations. The initial slider fixture also omitted its required
mechanism name; validation correctly rejected it before motion.

No material buffer upload occurs during control manipulation or palette/camera
changes. Replacing the scene with its identical existing input also correctly
reuses the established upload; the initial expectation of an additional upload
was corrected. Ordinary geometry is static in this control harness, while the
native mechanism poses and control position change. This distinction is essential:
the test is not evidence that production material rendering follows those poses.

The dark control framebuffer was inspected at
`build/verification/motion-control-view-1207.png`. The two control palettes and
live changes are tested on the actual View widget, not the complete application's
theme/settings workflow. Existing source-wire regressions cover their own full
display-mode/theme matrix. Logs and timing receipts remain under
`build/verification/*motion*1207-e*`.

## Remaining work and boundaries

- Connect accepted transforms to ordinary material rendering, preserving materials,
  transparent ordering, silhouettes, clipping, authored helper visibility and
  passive/nested context. Keep exact source/occurrence identities and the common
  selection contract; never present stationary construction geometry as moving.
- Install the preparation/manual-operation command and native definition editor.
  The new controls are not yet exposed by the workspace toolbar or normal launcher.
- Verify moving-driver-support usability, full command activation/retirement,
  native reopening and Undo/Redo through the authoring GUI, and representative
  pointer-to-presented-frame cost. The present input matrix uses a grounded drive
  support on either side; it is not exhaustive spatial mechanism coverage.
- Linux and complete application theme/language lifecycle remain unverified for
  the eventual command. This change adds no user-visible strings; native internal
  diagnostics require localized mapping when exposed by that command. Existing
  five-language catalogs and coverage passed unchanged.

The installed GUI/CLI, root launcher, public release and native templates were not
replaced. User projects were not used as writable fixtures. No Sketcher behavior
was modified. All build/test processes finished before this checkpoint.
