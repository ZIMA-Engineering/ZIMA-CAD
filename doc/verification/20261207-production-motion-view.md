# Production View rigid motion verification — 2026-12-07

## Scope

`MeshView` now presents transient rigid occurrence poses through its production
material pipeline. A command prepares disjoint native occurrence paths once,
then publishes proper rigid deltas in construction-scene coordinates. The base
mesh, exact references and native construction placements remain unchanged.
Only changed matrix texture rows are transferred during motion. Current bounds,
transparent ordering, smooth/faceted silhouettes, authored texture coordinates
and embedded surface images follow each occurrence. Passive context stays fixed.

Manual mode owns control-only input and temporarily hides construction inspection
overlays. Ending it restores ordinary selection and construction presentation.
Source replacement, command-reference entry and GL reinitialization retire the
mode. This does not change ordinary placement or reference-picking contracts.

## Verification

Final build: `build/verification/rigid-motion-view-build-1207-d.log`.
Serial check receipt: `build/verification/production-motion-checks-1207-d.json`.
All four checks exited zero after build and runtime copying finished:

- `zima_cpp_rigid_motion_view_tests`: 360 four-bar frames across both branches,
  orthographic/perspective cameras, five display modes and Light/Dark/Light;
  another 50 frames cover curved repeated components, a nested moving group,
  passive repeated source, textures and an embedded surface image.
- Each frame is compared with an independently assembled construction scene.
  Mean RGB-channel error stays below 0.5/255; fewer than 0.2% of pixels have
  summed RGB error above 30. Repeated publication, rejected nonrigid transforms,
  Reset/retirement and native revision/Undo/body-calculation invariants are checked.
- `zima_cpp_motion_control_gui_tests`: actual pointer drag and cancellation now
  publish material transforms, in both projections and both palettes. Four
  combinations cover click, four drags and eight interruption routes each.
- `zima_cpp_source_wire_gpu_tests`: ordinary authored preview and exact face-wire
  selection regression, including sheet state and theme/display-mode changes.
- The final check validates localization coverage and all five catalogs. This
  renderer change adds no user-visible strings.

The small four-bar fixture measured solve, matrix publication and synchronous
`grabFramebuffer` together: p50 2.29–2.31 ms, p95 3.10–5.70 ms across four
branch/camera combinations. These measurements include readback, not OS
presentation, and do not establish large-Assembly interaction latency.
Source material vertices are not reuploaded during the measured motion frames.

The actual control screenshot
`build/verification/motion-control-moving-view-1207.png` was visually inspected:
material and purple grip move together with light-green guidance.

## Remaining work

At this checkpoint the workspace toolbar does not expose a manual command and no
new GUI executable was installed. Native authoring, coupling relations, full
workspace lifecycle and representative user-Assembly performance remain separate
work. Windows is verified; Linux is not verified. Native formats, templates,
private models and the root development launcher were unchanged.
