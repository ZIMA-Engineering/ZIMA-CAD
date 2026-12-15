# Assembly placement preview on Windows, 2026-12-15

## What changed

The reference-face packet copies the original vertex array, filters faces
and appends scaled reference helpers. Inferring ownership from the filtered
faces alone left some vertices without an owner. The viewer then rebuilt a
scene for a translation that the prepared meshes could already represent.

The translation path now carries the checked vertex ownership of the original
mesh into the copied prefix. A different vertex layout or conflicting ownership
still rejects the incremental update. The change concerns display and picking
during translation. It does not change mating, document regeneration, native
files or the placement solver.

## Measurements

One before/after pair using a copy of a working assembly and an inserted native
figure, 2,129,406 displayed triangles. The Windows GUI probe used a non-activating
window, a 1481 × 947 viewport at device pixel ratio 1.5 and an NVIDIA RTX PRO
5000. Times include the first rendered frame and GPU completion.

| Action | Before, ms | After, ms | Full GPU preparations before → after |
| --- | ---: | ---: | ---: |
| Open insertion | 4,623 | 5,125 | 1 → 1 |
| Change position | 6,047 | 1,864 | 1 → 0 |
| Confirm insertion | 4,247 | 4,533 | 0 → 1 |

Each action published one scene and performed no geometry calculations in
both runs. The position change avoided a full GPU preparation. Opening and
confirmation remained expensive. A single pair does not establish typical
latency or a general improvement in assembly regeneration.

## Regression checks

The rigid translation GPU contract previously rejected a copied vertex
without a face. After the change it compared full geometry packets, picking
and rendered frames against fresh scenes for four ownership cases and five
display modes, including repeated translations and the return to the original
position. It also checked ambiguous cases and unchanged source data.

Run the CTest targets `zima_cpp_rigid_translation_gpu_contract`,
`zima_cpp_source_wire_gpu_tests` and `zima_cpp_rigid_motion_view_tests`.
Linux timings and GPU behavior remain unverified.
