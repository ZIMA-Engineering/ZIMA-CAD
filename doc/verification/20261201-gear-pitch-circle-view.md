# Gear reference circle in the model View

Date: 2026-12-01

The requested datum is a dash-dot reference circle in the gear's local XY plane,
controlled by the existing Axes visibility action. It is derived from the native
gear parameters and resolved placement; it is not another history object.

## Implementation

- The radius is `module * teeth / (2 * cos(helix_angle))`. This is the reference
  circle, not a mating pair's working pitch circle. Profile shift does not change
  this reference diameter.
- A native rational circle supplies exact reference geometry. The 192 display
  segments are presentation only. The circle has a stable gear-owned semantic
  identity, and its exact curve follows feature, Body and occurrence placement.
- Creation and Properties publish the pending circle through the existing
  construction overlay. Normal display and component snapshots use the same
  generator. Suppression and rollback exclude the appropriate feature.
- Drawing Show/Erase retains its existing analytic `gear:pitch-circle`
  annotation. Its source collection filters the model-View presentation, also
  when it arrives in a component snapshot, to avoid duplicate axes.
- No native format, shared placement solver, tooth geometry or calculation
  policy changes. No new UI strings; the existing Axes translations apply in
  Czech, English, German, French and Russian.

## Verification results

Windows local development build and targeted acceptance passed. This is a local
feature checkpoint, not a new signed Windows distribution.

- Existing translation coverage/catalog contract: passed, 27.66 seconds.
- Native geometry test passed (68.83 seconds), and compound test passed (19.68
  seconds). Checks include exact circle equations at three module scales and three
  helix angles, spatial placement, closure, suppression, rollback exclusion,
  parameter edits, native reopen, two Assembly occurrences and Drawing
  non-duplication, with no solid calculation for datum construction.
- GUI contract passed (47.65 seconds): one circle during creation and after confirmation, Axes
  toggle without a document transaction or OCCT, and framebuffer comparisons
  of the actual axis painter in light/dark/light themes. Existing gear command,
  placement, widths, inspection, Undo/Redo and Drawing checks remain included.
  Measured creation: 2,790 ms; unchanged Properties: 458 ms with no OCCT or
  document transaction. These are operation observations, not speedup claims.
- Visually inspected the actual model capture and isolated light/dark circle
  captures. The dash-dot circle remains visible through the solid as an axis.
- Personal settings, custom bending catalogue and library index retained their
  pre-GUI SHA-256 values. The ordinary root development BAT remains unchanged.
- Build initially reached linking but the post-build Qt DLL copy overlapped a
  running native test and hit a file lock. After the test exited, the ordinary
  build completed successfully. No runtime or build checks were bypassed.
- Logs: `build/gear-view-20261201/{build-final,native-tests,gui-tests,gui-detail,translations}.log`.
  Images: `build/cpp-windows-release/mech-gear-ui-contract/gear-pitch-circle-{light,dark}.png`
  and `mech-gear-result.png` in the same directory.
- Linux runtime verification is not available in this Windows session;
  implementation remains shared C++. No native format or factory assets changed.
