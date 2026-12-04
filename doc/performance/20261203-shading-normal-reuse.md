# Reusing identical referenced-face corner normals

## Accepted change and scope

The completed Properties audit on the large ZE0064 Assembly still records
approximately 9-10 seconds for opening Point Feature and Pattern Properties.
Those operations require a real rollback/input scene. Shaded vertex preparation
alone costs approximately 1.3 seconds during the measured Point Feature upload.
Do not substitute the final body or remove supported reference geometry.

The candidate changes `shaded_triangle_vertices()` to retain one normalized
result per existing geometric-position group while processing one immutable
packet. Reuse requires equality of the complete face identity: owner, semantic
key and occurrence path. A different face replaces that group's entry.
Unreferenced crease normals and degenerate fallbacks retain their original
per-triangle calculation. There is no cross-call cache, required storage or
geometry revision scheme.

For a referenced face, every corner in the group chooses the first nondegenerate
same-face orientation and sums the same ordered angle-weighted normals. Therefore
its successful normalized result is independent of the requesting triangle.
The fallback to the current triangle's face normal is not reused. Keep the
original quantization, hemisphere, summation order and normalization unchanged.
Unused/invalid triangles and partial reference packets retain their behavior.

## Verification

The frozen pre-change application is
`zima-cad-cpp-normal-reuse-baseline.exe`, SHA-256
`4546AF25A07FE95D973305A8E187353A9854017E62AB47200B50565EC374A02B`.
The previous CPU shading function is frozen privately in
`build/shading-before-normal-reuse.hpp` for alternating paired measurements.
The existing byte-exact matrix is extended from 96 to 144 cases with interleaved
face owners/occurrences and valid/invalid references sharing the same vertices.

Compilation, native tests, paired full-Assembly output comparison, complete
Properties A/B timing and framebuffer/navigation checks pass. The change is
**accepted** with the measured limits below. The temporary normal table adds
storage proportional to the existing geometric-position groups. Localization
review: no user-visible strings or native formats change. Linux and the final
packaged Windows runtime remain unverified.

The first native gates pass: appearance contracts in 25.93 seconds and viewer
contracts in 0.93 seconds (`build/normal-reuse-native-checks.log`). The latter
includes all 144 byte-exact matrix cases. No performance acceptance follows from
these small correctness cases alone. Drawing fill uses its separate existing implementation;
this candidate changes the shared 3D viewer's shaded vertex preparation.

Six alternating before/after pairs on the complete native Assembly preserve all
**22,109,076 output floats byte for byte**, with zero Body calculations. CPU
preparation times in milliseconds are 1,287.390/918.722, 1,181.310/899.941,
1,235.820/956.509, 1,272.720/953.861, 1,305.860/979.098 and
1,200.890/942.803 (`normal-reuse-native-benchmark.out.log`). The medians are
**1,254.270 -> 948.332 ms** (24.4% reduction, 305.938 ms saved).
Loading and scene construction are outside that measured CPU function. Actual
GUI output, complete Properties cost and memory checks are recorded below; do
not report this percentage as a complete command or loading speedup.

The separate 144-case editing-layer presentation matrix passes in 15.32 seconds
(`normal-reuse-editing-layer-checks.log`). The rebuilt application also passes
the four actual Assembly GUI checks in `normal-reuse-gui-run.log`: command
rollback/confirmation, refresh scope, reference entry and history cursor.
The tested candidate is SHA-256
`735D07F4DE39D584220D85AD303A6F87F0F818EDB2C01B598C8DBB01929D5B5C`.
Four serial frozen A0/B0/A1/B1 complete Properties runs also pass. Opening Point
Feature Properties improves from median **9,681.770 -> 9,489.020 ms** (**2.0%**).
Paired run medians are 9,735.605 -> 9,545.365 and 9,607.230 -> 9,372.365 ms.
Each opening publishes one real rollback/input scene and performs one upload;
each Cancel/unchanged OK restores one scene with zero uploads. All unchanged
cycles preserve document, camera and material with zero Body calculations.
Cancel and unchanged OK remain around 0.25-0.27 s; their small timing differences
are not attributed to this shading change. See `build/normal-reuse-comparison.json`
and the four `normal-reuse-{a0,b0,a1,b1}-properties.*` log sets.

Final large-Assembly navigation passes at the original 845 x 742 viewport and
1.5 device-pixel ratio. All 64 hover candidate identities retain SHA-256
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Five of seven framebuffer comparisons are exact; the other two differ in one
and six channels by one intensity level, within the existing tolerance. Orbit,
pan and zoom perform no mesh uploads, reference rebuilds or Body calculations,
and preserve the document (`normal-reuse-final-navigation.*`).

Complete-run sampled private-memory peaks remain comparable: baseline
19,047,010,304 / 19,050,131,456 bytes and candidate
18,971,553,792 / 19,016,937,472 bytes. These process peaks do not establish a
memory reduction. No build or competing heavy verification ran alongside timing.

Keep the change. It is a measured, exact-output improvement, but does not bring
Properties opening near the requested one-second target. Native scene assembly,
reference preparation and other presentation work still require optimization.
