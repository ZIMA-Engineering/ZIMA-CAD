# Reusing geometric-position indices while preparing shading

## Change

`shaded_triangle_vertices()` used to round and hash a corner's position again
while finding its orientation and accumulating its normal. It now resolves each
used mesh vertex to its existing geometric-position group once and uses that
group's adjacency vector thereafter. Duplicate vertices still join the same
quantized display group. Triangle order, corner weights, face/occurrence matching,
crease handling, hemisphere orientation and all floating-point sums are unchanged.
Unused vertices are not evaluated. This is operation-local reuse, with no cache
invalidation or native geometry changes.

## Correctness

- `zima_cpp_viewer_contract_tests` passed in 0.97 seconds. The added matrix compares
  every output float byte against a frozen copy of the previous algorithm in
  `cpp/tests/shading_reference.hpp`: 96 combinations of indexed/duplicated vertices,
  face and occurrence identities, partial reference packets, reversed triangles,
  degenerate/invalid triangles, incomplete index tails, unused invalid coordinates,
  quantized coincident positions and translated geometry.
- Existing independent checks for planar normals, smooth radius fans, unequal fan
  subdivision, sharp face boundaries, result meshes and picking also pass.
- Three paired measurements on the large native Assembly compare all **22,109,076
  output floats byte for byte**. No kernel calculation or model publication occurs
  during these comparisons.

## Measured cost

Windows release build, NVIDIA RTX PRO 5000 Blackwell laptop GPU, driver 596.58.
Fixture: isolated `ZE-CAD-01/ZE0064-0000-0000.asmz`, 1,228,282 triangles and
1,289,386 vertices. The measured function is CPU preparation of shaded vertices,
not GPU rendering. Baseline and changed functions run serially in the same process,
with their execution order alternated. Timings include output allocation and
temporary-index destruction, and exclude loading the Assembly.

| Sample | Previous algorithm (ms) | Reused index (ms) |
| --- | ---: | ---: |
| 1 | 1342.72 | 1024.14 |
| 2 | 1294.91 | 1010.02 |
| 3 | 1329.80 | 1123.87 |
| Median | 1329.80 | 1024.14 |

The median saves **305.66 ms (23.0%, 1.30x)** for this preparation step.

The same run completed actual Point/Feature/Pattern opening and Cancel, source-tab
switching, source appearance preview/Cancel/OK/unchanged OK and Undo. Opening a
source Part took 830.97 ms initially and 691.60 ms on reuse. Returning to the large
Assembly still took 10,974.1 and 10,931.8 ms; returning after a color edit took
11,103.5 ms. Those operations still exceed the one-second target. This isolated
shading improvement is not a claim that the complete return operation is fixed.
The viewport was 861 x 742 at DPR 1.5, compared with 845 x 742 in the preceding
command measurement, so the complete timings are observations rather than a
controlled before/after comparison.

Logs: `build/shading-index-assembly-benchmark.out.log` and `.err.log`.
Enable the paired comparison with `ZIMA_VERIFY_ASSEMBLY_SHADING=1` alongside the
existing `ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE` fixture and
`ZIMA_VERIFY_ASSEMBLY_COMMANDS=1` lifecycle test. Unit log:
`build/sheet-revolution-shading-gates.log` (the viewer gate passed; the separate
Sheet Revolution gate in that earlier combined run exposed an unrelated no-op
confirmation defect and did not pass).

Localization review: no user-visible strings changed. Linux and the final
packaged Windows runtime remain unverified. No precision, hidden geometry,
selection capability or native document information is removed.
