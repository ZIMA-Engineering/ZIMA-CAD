# Native mechanism scene bridge — 2026-12-07

## Scope

`PreparedPlanarMotionScene` connects the verified native planar controller to
`RigidScene` and its GPU matrix publisher. This is a shared C++ library checkpoint,
not an enabled production MeshView command. No document format, template, ordinary
placement solver, source Part, installed executable or user configuration changed.

Visible, unsuppressed immediate components retain their current calculated
`BodySnapshot` packets. Aliasing shared ownership keeps each packet alive without
copying its vertices. Repeated source snapshots share one geometry/BVH preparation.
Nested Assembly packets remain authoritative, including their leaf reference paths
and any already calculated Assembly-owned result; the bridge does not reconstruct
a nested result from potentially stale child metadata. A lazy source scene can be
composed once during preparation, never during pose publication.

Each displayed pose is `display_parent * motion_delta * construction_placement`.
Passive components omit the motion delta. Full native occurrence prefixes remain
separate from the source reference owner and side. An unchanged update preserves
the display revision. A different controller or changed source/definition rejects
reuse and retains the last accepted display. Appearance-only publications preserve
the geometry preparation; production appearance refresh remains a separate View
responsibility. Session and controller must outlive the preparation.

The owning Assembly's authored helpers, built-in immediate Part origins, parent
passive context, materials, silhouettes, annotations, clipping and the common
ordered selection policy remain production View integration work. Primitive motion
ray hits are not a second command picker. Preparation does not authorize modeling
against a stale or transient motion result.

## Verification

Windows Release, MSVC 14.51.36231, Qt 6.11.0, OCCT 8.0.1. Starting implementation
checkpoint: `ee2fae910`. Final build log:
`build/verification/native-motion-scene-build-1207-f.log`.

| Check | Result |
| --- | --- |
| Native adapter and scene bridge | 2,304 forward/reverse poses across 16 point/axis, branch, scale and 3D-frame cases passed; unchanged source addresses and pose storage, independent circle-intersection vertex oracle, exact Reset, no native transaction or material calculation |
| Nested ownership and picking | 24 poses and 144 face rays with nonidentity child and ancestor transforms passed against the ordinary flattened Assembly scene; full leaf owner/side/path and corresponding depths retained |
| Repeated source lifecycle | One source packet shared by moving and passive occurrences; hidden occurrence excluded; wrong controller rejected; appearance-only reuse and source-loss invalidation passed |
| Native CAD-to-GPU chain | 384 independently expected raster frames over both branches, two plane orientations and point/axis supports; limits, unchanged repaint, actual material movement and Reset passed |
| GPU transfer counts | Exactly three changed matrices / 192 bytes per frame; four prepared native source buffers; no source vertex reupload or static-ground matrix transfer |
| Existing GPU prototype | All original raster comparisons and synthetic matrix benchmarks passed after extracting the shared test harness |
| Localization | No new user-visible strings; existing five-language catalog/coverage contract passed |

Final native test elapsed 1.707 s; existing GPU regression elapsed 1.531 s. Receipts:
`build/verification/native-motion-scene-regression-1207-f.json` and the corresponding
per-target logs. Native bridge preparation averaged 0.0712 ms for four calculated
components, and pose publication averaged 0.000171 ms. These isolated library
measurements exclude rendering and do not establish user-visible responsiveness.

The native GPU suite elapsed 7.086 s on NVIDIA RTX PRO 5000 Blackwell Generation
Laptop GPU. Across its eight small linkage cases, 48-frame solve/publication/
draw/`glFinish` samples had p50 0.265–0.319 ms, p95 0.638–2.548 ms and maximum
0.786–3.798 ms. The first prepared GPU frame took 2.204–6.963 ms after native
fixtures were already loaded/calculated. This includes motion/reference/scene/GPU
preparation and drawing, not file loading, OS presentation or application UI.
Correctness readback and independent oracle rebuilding were outside these timing
samples. No speedup against the production renderer is claimed.

GPU evidence: `build/verification/native-motion-scene-gpu-1207-f.log`.
The actual native capture `build/verification/native-motion-raster-1207.png` was
visually inspected. The minimal harness tests solid positions, normals and depth,
not production materials, edges, selection highlights or silhouettes. Test-only
fixture and raster helpers are shared with the existing checks rather than copied
into a separate mechanism model or production renderer.

## Findings and remaining gates

The first nested test incorrectly assumed that a reoriented parent retained the
same initial drive coordinate as its child. It now advances relative to the
prepared initial phase and independently checks the resulting physical angle.
The next comparison exposed floating-point ordering differences between coplanar
overlapping faces at equal depth. All exact identities and depths were retained.
The oracle now compares identity-specific depths and the ordered depth sequence;
it does not require the ordinary primitive routine's numerical tie ordering.
The rigid primitive's stable instance tie policy remains unchanged. The production
common candidate ordering still needs actual hover/click/cycling GUI verification.

Linux, other GPUs, large native user Assemblies, pointer-to-presented-frame cost,
full production rendering and interactive command lifecycle remain unverified.
No GUI/CLI delivery or public release was made for this checkpoint. The local
launcher continues to use the previously verified tangent implementation.
