# Planar mechanism calculation core — 2026-12-07

## Scope and implementation

Baseline: `ba8e5db5b`, after the verified local Sketcher/feedback delivery.
New `zima_mechanisms` library and two native test targets; no product GUI,
ordinary placement, document format, template or Sketcher implementation changes.
The first calculation core consumes exact planar body-local anchors and publishes
transient rigid poses. CAD reference resolution and binding are not implemented
by this coordinate-level interface.

Revolute joints enforce coincident points. Prismatic joints enforce transverse
coincidence and relative orientation; a scalar drive fixes a joint angle or axial
distance. Translation variables and residuals use an explicit characteristic
length. Rotations use unwrapped radians. The Newton correction uses an analytic
Jacobian and column-pivoted Householder QR, without normal equations. Rank failure
is rejected. Consistent redundant equations may remain when the columns retain
full rank; nominal constraint counts alone do not establish mobility.

Input continuation is bounded to 0.04 rad or 0.02 times characteristic length
per substep, with at most 10,000 substeps per request. Newton corrections use
bounded translation/rotation and backtracking. The entire requested path is
private until accepted. Failure restores the prior state by leaving it untouched.
`NoConvergence` does not claim that a geometric solution is impossible.

Default equation tolerances: 1e-8 mm and 1e-10 rad. Revolute position checks use
the Euclidean point gap. Iteration seeks a tenfold residual margin before
acceptance. A first independent slider-crank check caught an output-coordinate
error of 1.0014972e-8 mm at the old stopping threshold; the tolerance-edge stop
was corrected and the unchanged independent oracle then passed. This margin
does not constitute a universal global-pose error bound near singularities.
Construction branch triangles retain signed orientation and reject collinearity.

## Completed numerical checks

Windows MSVC 14.51, C++20 Release, shared standard C++ implementation:

| Check | Result |
| --- | --- |
| Single revolute link | Positive/negative multi-turn angles, fixed pivot and unwrapped coordinate passed |
| Single prismatic slider | Rotated non-unit axis, positive/negative travel, exact boundaries and invalid inputs passed |
| Four-bar 80/20/70/60 mm | Both branches, scales 0.01/1/100, rotations 0/0.9 rad, translated frames, 17,292 poses over forward/reverse double cycles passed |
| Independent four-bar oracle | Maximum observed point/length error 1.21243e-9 mm |
| Offset slider-crank 25/100 mm, e=12 mm | Both branches, two full crank revolutions including dead centres passed |
| Rotating slotted lever | Both branches, moving prismatic frame, offset anchors, relative angle, reversed support order and reordered joints passed |
| Limits and failure | Active/passive limits, non-Grashof inaccessible input, previous-pose retention and subsequent recovery passed |
| Definition validation | Duplicate IDs, unavailable body addresses, disconnected bodies, underconstraint, merged branch and inconsistent construction rejected |
| Redundant equations | Consistent duplicate geometric constraint accepted with unchanged physical solution |
| Reset/no-op | Exact construction restoration; unchanged input performs zero iterations/substeps |

Observed synthetic solve-only timings for 2,000 warm four-bar moves: median
6.4 microseconds, p95 8.3 microseconds, maximum 13.1 microseconds. These exclude
CAD preparation, picking, copies/uploads, rendering and presented-frame latency.
They are not a user-visible speedup or a large-Assembly performance claim.

Logs: `build/verification/planar-mechanism-build-1207.log` and
`build/verification/planar-mechanism-test-1207.log`.

## Native construction/source check

The separate native test creates four independent authored Parts and an ordinary
current-format Assembly in an isolated directory. It verifies reopening, rigid
motion with unchanged construction placements, occurrence IDs, shared source
snapshots, document revision and Undo state, and zero body calculations per frame.
Windows execution passed: four Parts and the Assembly reopened, followed by 720
accepted transient poses with all checks above passing. This is a calculation/
document-isolation check, not an implemented GUI adapter or animation test.
The independent construction-only example is preserved under
`build/verification/planar-mechanism-native-1207-v1/`; its motion definition is
supplied by the test and is not yet persisted in that Assembly.
Log: `build/verification/planar-mechanism-native-test-1207.log`.

The first native build exposed missing diagnostic declarations and an incorrect
snapshot comparison in the new test; both were corrected. A linker disk-full
failure required restoring space and rebuilding the affected static library.
Lossless NTFS compression of completed build libraries restored approximately
1.8 GB free, with unchanged file SHA-256 values; no user files were deleted.
The subsequent native build and execution passed.

## Limits and remaining work

- No GUI mechanism editor, manual mouse drag, playback, GPU motion or picking
  integration has been added; no end-to-end performance claim is made.
- No general 3D joints, redundant spatial-arm IK, collision/contact or dynamics.
- The first evaluator has one drive and a dense system. Large/multiple independent
  mechanisms and arbitrary singular continuation are not established.
- Native mechanism definitions, stable placement-row binding and reference repair
  are next. The user explicitly approved the scope in
  `doc/ASSEMBLY_MECHANISMS.md` on 2026-12-07 after these checks.
- The existing installed development GUI and immutable public release remain
  unchanged. Linux compilation/execution has not run on this Windows host.
- Localization review: no product UI text was added. Diagnostic strings belong
  to the currently internal calculation/test API; future UI must map structured
  statuses to all five language catalogs rather than expose these raw strings.
