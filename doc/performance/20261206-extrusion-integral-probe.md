# Extrusion surface integral: feasibility investigation

## Status and scope

This is a read-only diagnostic candidate in
`cpp/tests/step_extrusion_volume_probe.inc`, selected through the STEP contract
executable's `--native-extrusion-volume-profile INPUT.prtz` option. It does not
change the product integrator or the native format. No speed or correctness
claim has been established. The user explicitly allowed builds and measurements
to resume after their STEP trial.

## First rejected result

The compiled first probe completed on the private cut fixture in 171.200 s
including loading; integration took 133.978 s. It evaluated 6,348 faces, including
105 extrusion surfaces over 11,303 pcurve spans. The stored volume is
1,944,825.0482109946 mm3; the probe reports 1,944,816.1362310995 mm3, a difference
of -8.9119798951 mm3 (relative -4.5824e-6). Four spans did not meet the requested
relative convergence. The reported quadrature error alone does not bound the
observed discrepancy. This candidate is rejected for production use.
Evidence: `build/verification/toyota-step-20261205/extrusion-volume-cut-probe.log`.

The second diagnostic retains integration-by-parts endpoint terms instead of
assuming exactly closed imported UV loops, and partitions support U-knot
crossings on line and degree-one spline pcurve spans. It completes in 169.958 s
including loading (133.476 s integration). Its volume is
1,944,825.048214325 mm3, differing from the stored result by 0.0000033304 mm3
(relative 1.71245e-12). Endpoint terms total 8.9119832561 mm3, accounting for
almost all of the first discrepancy. The two changes were measured together,
so this is not an isolated timing or correctness proof for either change.

There are 239 support-knot crossings (maximum U residual 1.35054e-14), 11,541
trim spans, 58 uncertified higher-degree trims and four unconverged intervals.
The reported absolute quadrature error still excludes parts of the error
budget. Matching this fixture is therefore insufficient for production use.
Evidence: `extrusion-volume-cut-probe-v2.log` and `.json` in the same verification
directory. No product integrator has changed.

The representative GUI run found 467.352 s in span-aware volume integration,
with independent full-tensor integration taking 54.708 s concurrently. Native
writing then took 42.269 s. Removing the volume bottleneck requires a different
calculation, not just reducing JSON allocations.

## Inputs, means and output

Inputs are the exact oriented solid faces, their real UV trimming loops, and
the existing common integration reference point O. The expected output is the
signed volume obtained from those solids, including cavities and repeated
occurrences. Display tessellation is not an input.

For a surface of linear extrusion,

    S(u,v) = C(u) + v D
    N(u) = C'(u) x D
    f(u) = (S(u,v) - O) . N(u) / 3

the last expression is independent of v because D . (C' x D) = 0. The ordinary
divergence-theorem volume flux can therefore be integrated over v analytically.
Green's theorem gives the equivalent oriented boundary integral

    V_face = - integral_boundary (v - v0) f(u) du

for any constant v0. The probe uses the middle of the face's V bounds to limit
intermediate magnitudes. OCCT supplies the exact pcurve, its derivative and
the oriented surface normal. Hole loops retain their authored orientation.
Other surface kinds retain the original GK calculation in the diagnostic.

For an individual pcurve, integration by parts gives

    integral F(u) dv = [(v-v0) F(u)]_start^end
                       - integral (v-v0) f(u) du,   F'(u) = f(u).

The endpoint terms cancel for exactly closed UV loops. A diagnostic comparing
the existing calculation must also check this closure assumption for imported
trims, including numerical gaps and periodic charts. The follow-up computes
F at endpoints with shared span integrals and retains the boundary terms.

The pinned [OCCT 8.0.1 face integrator](https://github.com/Open-Cascade-SAS/OCCT/blob/V8_0_1/src/ModelingAlgorithms/TKTopAlgo/BRepGProp/BRepGProp_VinertGK.cxx)
uses a nested surface/boundary integration. This candidate replaces that
structure only where extrusion mathematics eliminates one dimension exactly.
The diagnostic uses `LKnots` to preserve pcurve spans: the pinned `GetTKnots`
path does not extract them for a SurfaceOfExtrusion.

## Required verification before any promotion

The first independent analytic matrix now passes nine cases: a rectangular
prism, rational annular extrusion, reversed orientation, rigidly transformed,
scaled and mirrored annuli, a polynomial generator with independently known
area, the same polynomial after inserting 39 knots, and repeated located
solids. Acceptance is max(1e-9 mm3, 1e-12 times absolute expected volume).
Evidence: `extrusion-volume-analytic.log`. Oblique/curved trimming, the full
tensor and end-to-end lifecycle remain unverified for a production candidate.

- Partition or otherwise certify all crossings of support U knots by curved
  trimming curves. Pcurve knots alone do not prove this. Retain the original
  path for unsupported cases; do not silently smooth across a discontinuity.
- Check the integration error in physical units as well as relative error,
  especially for near-zero signed face contributions and cancellation between
  opposite faces. A matching final rounded mass is insufficient.
- Use independent analytic prisms and curved profiles, rational and polynomial
  generators, holes and oblique trims, mirrored/reversed faces, translated and
  scaled occurrences, and cavities. Vary support-knot density, trim complexity
  and coordinate scale independently.
- Compare the original GK result and a separate analytic/independent reference
  where available. Check volume, centroid and the complete inertia tensor
  before replacing a whole physical-analysis path. This probe measures volume
  only and must not be presented as complete physical analysis.
- Exercise changed geometry, repeated Save, regeneration, native reopen and
  Undo/Redo. Keep exact references and all current precision requirements.

The probe reports differences and convergence diagnostics even for a rejected
candidate; exit success is not a production correctness certificate. Do not
publish its code as an enabled optimization without these checks and measured
end-to-end improvement. The current product calculation remains authoritative.

Localization review: diagnostic/test code and development documentation only;
no new product UI strings. Windows compilation and both diagnostic runs
completed, as did the nine-case analytic matrix above. Linux has not been run.

## Separate incremental-integral investigation

A read-only comparison of actual GK inputs (support, rigid transform, bounds
and ordered oriented pcurves) finds 5,571 unchanged faces, with 773 removed and
777 added, in 6.925 s. Full BRep archive comparison previously found only 2,877
unchanged faces and took 47.350 s because it includes unrelated edge/support
metadata. Geometry text is compared completely, with retained ownership of
generated planar pcurves; hashes and pointer identity alone are insufficient.

The changed supports are planes (229/233), cylinders (482/482), spheres (4/4)
and tori (58/58). Integrating just these takes 12.525 s, but the reconstructed
volume differs from full analysis by 0.0191862851 mm3. This candidate is not
accepted. In particular, preserving a previous aggregate while changing the
integration reference point needs verification for imported UV loops with
numerical gaps; mathematically closed-volume cancellation cannot be assumed.
Evidence: `native-integral-input-delta-v2.log` and `.json`; total process 81.186 s.
No product incremental physical cache has been added.

## Guarded integration candidate

`cpp/modules/kernel_occt/src/extrusion_volume_integral.hpp` contains a restricted
shared candidate. It accepts only extrusion surfaces with finite bounds and
line/degree-one spline trims; these have monotone U spans on which support-knot
crossings can be bracketed. It retains all endpoint terms, requires quadrature
convergence and checks an accumulated numerical error estimate. Rejected faces
keep the existing GK path and curve-task scheduling. The nine analytic cases
also pass against this helper (`extrusion-volume-guarded-analytic.log`).

The existing STEP volume path invokes it only under the test flag
`ZIMA_CPP_TEST_EXTRUSION_VOLUME`. It is not enabled for ordinary execution.
Full tensor/centroid integration remains unchanged. A follow-up build adds
compensated span summation (Windows long double is not wider than double) and
an opt-in native whole-body comparison of volume, tensor, area and complete
packed geometric data. Its large result and end-to-end benefit remain pending.

The first guarded large run accepted only 18 simple faces and left all 15
expensive split faces on the original path. This own read-only diagnostic was
stopped after 150.597 s; it is not a completed correctness or performance gate.
The next candidate certifies monotone U spans on higher-degree pcurves using
their exact rational Bezier decomposition. For positive weights and ordered U
poles, the rational derivative numerator is a sum of terms proportional to
`w_i*w_j*(u_j-u_i)*(j-i)*B_i*B_j/(t*(1-t))` for i<j, so its sign is fixed.
No refitting, tolerance increase or surface replacement is involved.

The first extended matrix failed on an obliquely cut rational annulus: it
incorrectly treated the Boolean's approximated intersection pcurves as the
ideal analytic solid. The reduced volume differs from that ideal by
3.78934601e-7 mm3; original GK at 1e-12 differs by 3.96033101e-7 mm3.
Tightening original GK to 1e-14 leaves a -1.92385414e-8 mm3 difference between
the two integration methods. This alone is not evidence against the reduction.

A separate test oracle now retains the original nested surface integral and
explicitly partitions pcurve and surface knots, using fixed 24- and 48-point
Gauss rules instead of integration by parts. On the two curved extrusion faces
of the same Boolean result, the reduction differs from the converged 48-point
oracle by -6.82e-12 and +2.67e-12 mm3. Their 24/48 convergence differences are
-4.37e-11 and -6.59e-12 mm3. Evidence:
`extrusion-volume-oblique-nested-oracle.log`. The earlier near-U-minimum skip
hypothesis is not supported by this fixture: its seams are exactly at U=0.

Both Boolean cases remain in the test, now compared face by face against this
independent integral of their actual authored BRep at the original strict
max(1e-9 mm3, 1e-12 relative) acceptance. Ideal-solid differences remain reported
but are not misrepresented as integration errors. Four additional exactly
authored tests use C=(18u,30u(1-u),0), D=(0,0,1) and either straight or quadratic
upper UV trims, with both face orientations and 39 inserted generator knots.
Their independently integrated flux is -402 or -420 mm3 (sign reversed for the
opposite orientation), checked to 1e-9 mm3. The nine original ideal-solid tests
remain unchanged. All 15 cases pass in `extrusion-volume-exact-trim-oracle.log`.
The opt-in large native physical comparison now passes. GK volume takes
344.657 s, the concurrent unchanged tensor path 50.469 s, and complete physical
analysis 351.170 s. Volume differs from the stored original by 3.54275107e-6 mm3
(relative 1.82163e-12), within the combined 2e-12 comparison. Tensor, area and
surface centroid are exactly unchanged; the complete packed native-data hash
also matches after restoring the compared scalar volume. Evidence:
`guarded-extrusion-v3-native-physical.log`/`.json`. This is a useful but inadequate
reduction from the preceding 467.352 s GK measurement. GUI lifecycle and enabled
production promotion remain pending; normal execution still uses the old path.

## Cached-prefix alternative under investigation

The expanded monotone-span candidate accepts only 22 of 105 extrusions in the
large cut. It declines 70 at `trim_outside_bounds` and 13 at `non_monotone_trim`;
11 costly faces still use the original split integration. A separate read-only
trim-bound probe has been added to quantify those rejections. Do not remove
the guards on assumption or widen tolerances to force eligibility.

A second opt-in candidate retains the original boundary integral `F(u)*dv`,
where `F(u)=integral from u0 to u of f(s) ds`. It lazily caches complete exact
generator-span integrals and integrates only the final partial span for each
boundary query. This removes repeated prefix integration without requiring
monotone trims or assuming cancellation of endpoint terms. It uses actual
pcurve knots, convergence checks, an accumulated numerical-error estimate and
compensated sums; unsupported or failed cases retain GK. Periodic charts
outside their fundamental interval are rejected pending explicit repeated-knot
handling. No geometric refitting, mesh integration or changed tolerance is used.

This alternative is selected only when both `ZIMA_CPP_TEST_EXTRUSION_VOLUME`
and `ZIMA_CPP_TEST_EXTRUSION_PREFIX_CACHE` are set. It builds and passes all 15
independent analytic/actual-BRep cases (`build-extrusion-prefix-cache.log`,
`extrusion-prefix-cache-analytic.log`). The large native physical comparison
passes and accepts all 105 extrusions, leaving no split extrusion faces.
Volume integration takes 47.088 s, tensor 49.029 s concurrently, and full
physical analysis 55.326 s. Volume differs from the original stored analysis
by 3.33040953e-6 mm3 (relative 1.71244685e-12), within the combined 2e-12 bound.
The entire tensor, area and surface centroid are exactly equal. The complete
packed native-data comparison also passes after restoring only that scalar
volume. Whole process time, including load and before/after hashes, is 109.078 s.
Evidence: `extrusion-prefix-cache-native-physical.log`/`.json`.
This is not a GUI Save measurement. GUI/CLI rebuilding and the sixteenth analytic
case with an exact non-monotone polynomial trim now pass, followed by all five
STEP/analytic/parallel-property/Save gates (12.10 s total). The non-monotone test
uses u(t)=3.9t-8.7t^2+5.8t^3, v(t)=4+3.6t and independently expects flux
-735603/1750 mm3, within 1e-9 mm3. It also checks that the monotone-only candidate
rejects this input. Evidence: `build-prefix-cache-gui-gates.log`,
`prefix-cache-gates.log`. The independent STEP property suite is additionally
being run with both opt-in flags; its scheduling-only run retains bitwise
baseline equality, while the new algorithm must meet the combined 2e-12 volume
tolerance and exact tensor/area/persistence checks. The first candidate's large
measurement finished before compilation, avoiding CPU contention.

Both baseline and opt-in STEP property suites now pass (8.33 s); both small
drawn-feature/cut GUI checks pass (9.56 s). Evidence: `prefix-properties-gates.log`
and `prefix-cache-small-gui.log`. The representative GUI run completed successfully:
Cut OK 32.971 s, first Save 88.822 s, including 52.597 s overlapped integration
and 24.844 s native serialization/write. Undo/Redo took 1.731/1.458 s; their
subsequent Saves took 6.120/6.423 s. Complete result equality, exact references,
material removal and native reopening pass. Final reopen/presentation took
68.030 s. The source SHA-256 is unchanged. The full diagnostic took 607.534 s
and peaked at 29,562,875,904 bytes; its expanded result hashes account for
substantial diagnostic memory/time, separate from ordinary Save. Evidence:
`gui-cut-prefix-cache/run.log`, `receipt.json`, and visually inspected
`completed.png`. The next build replaces those read-only hashes with the same
losslessly packed native data, preserving complete result comparison.

The scheduling-only eight-worker tensor experiment passes the complete native
comparison. Tensor time is 37.414 s versus 49.029 s with four workers; volume
remains 48.100 s and complete analysis is 54.646 s. The volume is identical to
the previous candidate and tensor/area/centroid plus full packed data are exactly
unchanged. The slowest tensor face takes 20.128 s. Evidence:
`prefix-tensor-eight-native-physical.log`/`.json`. The preceding GUI measurement
uses the four-worker binary, without concurrent compilation.

The following build promotes cached-prefix integration for imported STEP without
opt-in flags and experimentally runs its independent face integrations on four
workers, with eight tensor workers on this host. All eight native/analytic/Save
and small GUI gates pass (24.93 s). The native comparison passes again with
exactly the same volume and independent data, but complete analysis takes
55.525 s (tensor 37.906 s, volume 49.129 s). Thus additional concurrency has no
demonstrated end-to-end benefit over the simpler serial-prefix/four-tensor path.
It is removed from the final source. The `gui-cut-default-prefix` GUI run passes
with the scheduling experiment and packed comparison oracle: Cut OK 31.157 s,
first Save 86.549 s, Undo/Redo 1.565/1.581 s, subsequent Saves 5.745/6.551 s,
final reopen 77.061 s. Complete result equality, exact references and unchanged
source hash pass. Whole diagnostic time is 474.913 s, peak working set
23,759,024,128 bytes, including multiple loaded verification copies. Rebuild
and verify the final simpler implementation before local delivery.

## Verified default implementation and local delivery

The final serial-prefix/four-tensor build passes all eight focused native and
small GUI gates (26.55 s). Its large GUI lifecycle passes without opt-in flags:
Cut OK 31.934 s, first Save 89.042 s, Undo/Redo 1.586/1.416 s, subsequent Saves
5.725/7.271 s, close 9.396 s, final reopen 66.218 s. The volume phase takes
50.268 s, tensor 53.258 s concurrently. Full native serialization/write takes
25.011 s. Exact references, complete Undo/Redo result equality, material removal
and reopening pass; the original file hash is unchanged. The full diagnostic
takes 468.410 s and peaks at 23.76 GB, including multiple verification copies.
Evidence: `final-prefix-gates.log`, `gui-cut-final-prefix/run.log`/`receipt.json`.
The completed screenshot was inspected.

The GUI and CLI were installed into the normal local development runtime at
05:37 on 2026-12-06. All 224 adjacent/recursive runtime DLL hashes match the
candidate; the installed GUI modeling smoke passes. The launcher and user
configuration hashes are unchanged. GUI SHA-256:
`8BC0DD70C2DF19B681B6D74BD71D8922ABA053AE3866181DA5959ACD57712584`;
CLI SHA-256: `7E7964863A44A4F34B15CF8F49E91FD36155A0D6C831774BF050A9AF667B69EC`.
Receipt: `local-delivery-final-prefix/manifest.json`. This is a personal local
build, not a committed/public Windows release. No Linux verification was run.

The earlier monotone integration-by-parts helper has moved into a test-only
oracle header. Only a diagnostic original-GK switch remains, used by the
bitwise scheduling regression test. The final default path retains cached
exact prefix integrals and the previously established worker caps. No
user-visible text, native format or geometry/reference contract changes.

The read-only bound diagnostic confirms 70 extrusion faces with pcurve endpoint
coordinates outside the face U bounds. Maximum lower/upper excesses are
3.82418e-8/1.50992e-8 parameter units. Those are not automatically distances in
millimetres. The expensive 6,774-span face and most other complex trims are in
bounds; their non-monotone U was the other candidate's limiting guard.

## Why aggregate before/after subtraction is not accepted yet

A read-only follow-up now isolates the previous 0.019186 mm3 discrepancy. The
complete cut solid was integrated at the original solid's vertex-average
reference point, using the current cached-prefix/GK definitions. It gives
1944825.0674003162 mm3. The changed-face estimate at that same point gives
1944825.0673972797 mm3, a difference of -3.0365773e-6 mm3 (within the combined
2e-12 relative bound). The stored complete result, calculated at its own
vertex-average point, differs from the common-point result by 0.0191859913 mm3.

The original point is (2230.4331966898135, 4.9237687036107891,
945.88392616173815); the cut point is (2230.0746387447903,
4.4937384532073041, 945.89699934176838). Thus retaining aggregate volume while
changing the integration reference point is not equivalent on these actual
trimmed STEP surfaces. This isolates an input dependency; it does not prove a
specific defect in STEP topology or authorize repairing it or relaxing accuracy.
Any incremental implementation must preserve the actual integration inputs and
handle reference-point terms as well as centroid, inertia and area. No product
incremental cache was added.

Evidence: `integral-common-origin.log` and `.json` in
`build/verification/toyota-step-20261205`. The complete diagnostic takes 212.03 s;
its extra full integration is a serial correctness probe, not Save performance.
Both input native SHA-256 values remain unchanged.

The original saved solid was independently reanalyzed twice. Volume changes by
3.3499673e-6 mm3 (relative 1.72247e-12), within the stated bound. The strict
bitwise independent-property check fails on this original archive: area differs
by approximately 9.3e-10 mm2, surface-centroid coordinates by at most 5.9e-12 mm,
and the largest absolute inertia component difference is approximately
0.02930 mm5. Full before/after values are recorded in `base-physical-v2.log`;
the test was not relaxed. That read-only probe is not a passed bitwise-equivalence
gate. The already passed post-cut checks and the installed calculation path are
unchanged. The next physical-analysis optimization must distinguish reference
point dependence from these much smaller original-archive roundoff differences.

## Rejected scheduling estimate experiment

The cut's read-only structure inventory identifies tensor diagnostic face 5046
as an extrusion with 3,388 pcurve spans. The two next expensive faces, 3958/3139,
have degree-5 BSpline supports with 143x57 / 110x69 spans. The source remains
byte-identical (`surface-structure-cut-faces.log/.json`).

An imported-STEP-only experiment scheduled dense support grids and long trims
first, retaining task slots, quadrature tolerances, worker count and the original
ordered reduction. The baseline switch restored the original task order in
the same binary. Both runs passed exact volume, tensor, area, surface centroid
and complete packed native-data equality on the saved cut; no oracle was relaxed.

| Stage | Original order (s) | Estimated-work order (s) |
| --- | ---: | ---: |
| Tensor | 49.637 | 42.760 |
| Volume GK | 48.038 | 48.431 |
| Complete physical analysis | 56.045 | 54.830 |
| Entire probe including load and data comparison | 108.742 | 111.327 |

This does not establish a worthwhile overall improvement. The experiment and
its baseline switch were removed rather than adding scheduling complexity for
a 2.2% analysis difference. Volume integration remains the limiting parallel
branch. No GUI or installed runtime received this experiment. Evidence:
`physical-task-order-baseline.log/.json` and
`physical-task-order-candidate.log/.json` under the same verification directory.
The restored application and native test targets rebuilt successfully. All five
STEP, analytic-volume and physical-property gates pass in 13.98 s
(`physical-work-order-restored-contracts.log`).
