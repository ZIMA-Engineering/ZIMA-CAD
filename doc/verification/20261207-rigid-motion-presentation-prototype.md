# Rigid motion presentation prototype — 2026-12-07

## Scope and implementation

This checkpoint prepares a measured shared-source motion path. It does **not**
enable a mechanism command, replace the production MeshView renderer or establish
pointer-to-presented-frame performance on a real Assembly.

- `kernel::RigidTransform` is the shared double-precision proper rigid transform
  for the native planar adapter, inverse queries and display preparation. It
  rejects nonfinite, scaled, reflected and sheared poses; nested transforms
  compose without converting runtime angles back to native Euler placement.
- `RigidSceneGeometry` holds an immutable calculated publication and one existing
  `PickingIndex`. Repeated occurrences share both. No source mesh is copied by
  this layer. The caller must retire preparation when the source changes and
  relinquish mutable aliases to its publication.
- `RigidScene` holds a fixed instance layout and a preallocated vector of poses.
  An invalid update is atomic; unchanged publication/Reset does not increment
  the revision. Bounds are conservative transformed source bounds, not a physical
  measurement or an exact reference definition.
- Primitive queries inverse-transform the ray and reuse the ordinary face,
  edge, point and axis routines. Ray parameter and world tolerance are retained.
  Native source identity and full nested occurrence path remain separate.
  The shared face routine now accepts an optional occurrence prefix, so an
  anonymous display surface can select its occurrence without becoming a valid
  native topology reference. Its default ordinary behavior is unchanged.
- `RigidSceneGpuInstances` groups identical prepared sources. It uploads one
  column-major matrix per occurrence at preparation and only changed matrix
  ranges afterward. A matrix occupies 64 bytes. It rejects drawing stale poses;
  it does not own or upload the source vertices. Its scene/layout must outlive
  it, and GL work requires the owning context.

The production viewer still owns materials, clipping, silhouette, annotation,
selection and command filters. Primitive motion hits deliberately retain hidden
surfaces; they are an input to the common candidate/visibility policy, not a
parallel command picker. No hover/click handler is connected to this prototype.
No native document format, default template, user configuration or launcher
changes are included. The installed GUI remains the tangent-mate checkpoint.

## Verification

Final build: `build/verification/rigid-scene-build-1207-c.log`.
Final results: `build/verification/rigid-scene-tests-1207-c.json`.
All six checks passed on Windows:

| Check | Result | Elapsed |
| --- | --- | ---: |
| `zima_cpp_rigid_scene_tests` | 5,400 rays over 360 poses; four primitive kinds; rotated/nested/repeated instances; independent flattened-coordinate oracle; bounds; composition/inverse; invalid-pose atomicity; no-op; anonymous display identity | 0.171 s |
| `zima_cpp_rigid_scene_gpu_tests` | 24 raster comparisons and Reset; transformed normals and depth; two source batches; no geometry reupload; stale-pose rejection; matrix byte counts; 18 performance cases | 1.539 s |
| `zima_cpp_planar_motion_tests` | Existing 2,304 native poses, lifecycle, slider, limits, source invalidation and nested ownership after sharing transform math | 1.614 s |
| `zima_cpp_viewer_contract_tests` | Existing common picking/shading contracts | 2.264 s |
| `zima_cpp_source_wire_gpu_tests` | Actual mouse hover/cycling/click and wire-only highlight, five modes, theme changes and retained GPU batches | 8.239 s |
| Translation contract | Existing five-language coverage/catalog/UI validation | 22.858 s |

Translation review: no new user-facing text. New exceptions are low-level native
diagnostics; a future UI must map them to shared localized messages. No Sketcher
behavior or dimension solver was modified. The existing ordinary source-wire
regression was rebuilt against the changed shared picking signature.

Native raster capture `build/verification/rigid-scene-raster-1207.png` was inspected.
The GPU oracle compares a matrix-instanced draw with independently CPU-transformed
vertices and normals. It allows only small raster border differences (mean RGB
error below 0.5 and fewer than 0.2% materially different pixels). Rays exactly on
a triangle border are checked by edge picking rather than assuming an invariant
triangle inside/outside decision under floating-point transforms.

One verification wrapper initially addressed the translation binary in the wrong
runtime directory and inherited the preceding exit code. That entry was removed;
the actual `fastener-runtime/zima_cpp_ui_contract_tests.exe` was then run with
`ZIMA_VERIFY_TRANSLATIONS_ONLY=1`, and the final receipt records that successful run.

## Measured prototype cost and limits

Device: NVIDIA RTX PRO 5000 Blackwell Generation Laptop GPU. OpenGL 3.3 core,
640 x 480 offscreen framebuffer, 60 warmed frames per case. Timings include pose
publication, changed-matrix transfer, instanced shaded drawing and `glFinish`.
They do **not** include OS presentation, real pointer dispatch, a mechanism solve,
Tree/UI callbacks, materials/textures, edges or silhouettes. Initial scene/source
loading and shader compilation are outside warmed measurements.

The matrix spans 100/1,000/10,000 occurrences, 5/20/100 moving instances scattered
through the layout, and 4 or 1,024 triangles per repeated source. At 10,000
instances the dense fixture submits 10,240,000 triangles, sharing one source
vertex buffer and one instanced draw:

| Moving instances | Pose bytes/frame | Warm p50 | Warm p95 | Maximum | First prepared frame |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 5 | 320 | 1.983 ms | 3.437 ms | 4.573 ms | 7.452 ms |
| 20 | 1,280 | 2.025 ms | 3.676 ms | 6.942 ms | 6.602 ms |
| 100 | 6,400 | 1.989 ms | 3.021 ms | 3.440 ms | 7.488 ms |

First prepared frame includes instance grouping/buffer allocation and the first
completed draw. The prepared source is reused between cases; only its first case
uploads the source vertex buffer. These subdivided tetrahedra stress instance and
triangle counts, not arbitrary CAD material complexity or curved silhouettes.
No speedup versus the production renderer is claimed.

The separate CPU primitive benchmark at 10,000 occurrences measured mean full
pose publication 0.126 ms and one face ray 0.748 ms. It still visits instance
headers linearly, reusing per-source BVHs. Query result vectors/path composition
can allocate; this is not a claim of allocation-free complete interaction.

Remaining gates: prepare native Assembly packets without flattening per frame;
connect pose deltas to those packets; integrate all ordinary display modes,
appearance, normals, silhouettes, clipping, annotation and wire-only selection;
retain one ordered hover/click/cycling list; source loss/visibility/Cancel and
exact reset; benchmark complete user-visible interaction on representative
private Assembly copies; then expose authoring and manual controls. Linux and
other GPU backends have not been verified. Flexibility deformation remains a
separate future feature.
