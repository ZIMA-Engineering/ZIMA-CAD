# Helical solid investigation

Date: 2026-12-01. Windows, MSVC 14.51, OCCT 8.0.1.

This records research evidence and its failures separately from native/GUI
acceptance. The complete-wheel and mating-pair checks below now pass for the
stated cases. Native command integration is under verification; no new release
is claimed here.

## Construction being investigated

`cpp/modules/kernel_occt/src/bounded_screw_surface.hpp` carries an authored rational section
through a constant-pitch screw motion about an explicit gear axis. Positive
section weights are retained. The axial polynomial matches endpoint derivatives;
its degree is chosen from the rotational Hermite remainder. The original U
section and semantic curve boundaries are retained. All side surfaces use a
common radial bound so that interval divisions agree at shared edges.

`cpp/research/helical_gear_solid_research.cpp` reuses the established spur
research profile, generated root, independent area integral and curve checks.
It sews the side surfaces and exact end caps, subtracts all tooth-space cutters
from a cylinder, and checks closure, one solid, validity, volume and signed
axial bounds. Diagnostic intersections and BOP argument checks are included in
the measured times. This program is independent of product history/persistence.

## Earlier observations

- Fixed quintic, one motion interval: nine 14-tooth fixtures passed, using
  helix angles 1, 25 and -25 degrees with positive/negative widths `(0.7,0.3)`,
  `(7,3)` and `(0,10)` mm. For the 25-degree, 10-mm case, sampled motion error
  was 0.000000289439 mm against a 0.000000294556 mm motion bound. Gear volume
  was 7361.380226 versus the independent 7361.389081 mm3 integral; full cuts
  were approximately 3 seconds on this machine.
- Wider 40-degree, 40-mm fixtures exposed a kernel-intersection problem:
  closed, valid cutters with several axial spans could return zero Common
  with an analytic cylinder. A nonempty valid solid alone would not have
  caught the unchanged blank; the independent volume check rejected it.
- Splitting the axial spans into separate faces and expressing the same
  cylinder exactly as rational surfaces allowed both 40-degree hands to pass.
  This representation had 26 cutter faces and approximately 53 seconds of
  full-cut time for the positive hand. Continuous multi-span surfaces with
  the rational cylinder still produced an incorrect partial cut. Exact
  cylinder conversion alone is therefore not a general solution.
- The current adaptive-degree prototype uses one degree-9 axial interval for
  14 teeth, +/-40 degrees and `(30,10)` mm widths. Both hands passed with ten
  cutter faces and the ordinary analytic cylinder. Sampled motion error was
  0.000002329540 mm against a 0.000002442335 mm motion bound. Volume was
  41506.609420 versus 41506.629948 mm3. Calculation including diagnostic
  intersections took 74.627 and 67.798 seconds respectively; preparation took
  1.70 and 1.43 seconds, validation about 0.397 seconds.

Logs are in `build/helical-20261201`: `solid-quintic.log`,
`solid-wide.log`, `solid-wide-c1.log`, `solid-analyze.log`,
`solid-patches.log`, `solid-classify.log`, `solid-fuzzy.log`,
`solid-nurbs.log`, `solid-nurbs-continuous.log` and
`solid-adaptive-degree.log`. Earlier logs intentionally retain failed evidence.
The current executable is built by the local `research.ps1` in that directory.

## Rejected approach and subsequent correction

The subsequent clean-operation check failed. With the optional diagnostic
Common/single-tooth Cut calls disabled, the same positive 40-degree fixture
returned 51660.864019 mm3 instead of the fitted-section integral
41506.611872 mm3 (analytic section: 41506.629948 mm3). The separate section
allowance was 0.357559 mm3 and the screw-motion allowance 0.026160 mm3;
the result exceeded both by orders of magnitude. See `solid-tight-volume.log`.
The earlier successful run is not evidence of a repeatably correct standalone
Boolean. It was rejected.

The corrected route constructs a closed screw cutter, takes its non-destructive
Common with the finite analytic tip cylinder, performs the first native-style
Cut, then subtracts the remaining rotated instances. No Glue mode is used.
This isolates the tooth-space operand and avoids relying on diagnostic operations
to prepare or mutate a later operand. Independent analytic-section, fitted-section
and screw-motion volume allowances remain separate.

`solid-clipped-sequential.log` passes both 14-tooth +/-40-degree `(30,10)` mm
wheels: measured volume 41506.609290 mm3, fitted-section integral 41506.611872 mm3,
analytic integral 41506.629948 mm3, separate section/motion bounds 0.357559 and
0.027498 mm3. Full Boolean construction took approximately 55 seconds per wheel;
validity checks took approximately 40 ms. A concurrent build means these are
observations, not a serial performance comparison or speedup claim.

`pair-final.log`, repeated with the final shared surface implementation in
`pair-production-source.log`, passes the same 40-tooth, -25-degree wheel against 14- and
15-tooth +25-degree pinions at **61 mm center distance**, module 2 mm and
widths `(7,3)` mm. The 14-tooth pinion uses tip shortening 0.1. Both loaded
flanks pass 181 phases; analytic conjugacy is checked at five axial heights.
Maximum axial contact residuals are 2.775e-14 and 2.420e-14 mm. Three actual
BRep intersections per pair report zero interference volume; deliberate reduced
center-distance controls detect interference. STEP roundtrips retain two solids.
These finite checks do not certify every possible pair or a manufacturing grade.

The 15-tooth optimal bounding box overran the high end by 1.12e-6 mm despite
vertices and sampled edge curves ending at exactly 7 mm. Its stored edge
tolerance was 5e-6 mm. The oracle now verifies exact end planes and actual
geometry separately, and compares the box with the stored topology tolerance.
This changes the box oracle, not the geometry or requested surface tolerance.

`bounded_screw_surface_tests.cpp` independently checks 48 rational quarter-circle
surfaces at scales 0.01, 1 and 1000, signed motions up to 30 radians, and translated/
rotated axes. Six cases span multiple intervals. Position and endpoint derivative
checks pass; the maximum measured position error is 0.265165 of the requested
tolerance. See `screw-tests.log`. The earlier over-aggressive high-order knot
removal failed this matrix and was replaced by the sufficient C2 removal.

The extreme 8-tooth, 45-degree, `(200,100)` mm wheel still exposed a multi-turn
intersection failure with a single trimmed screw face. `multispan.log` retains
that failure. Exact subdivision of the same fitted surface, a rational cylinder
boundary and a degree-9 multi-span variant also failed the independent solid
checks (`multispan-patches.log`, `multispan-rational-boundary.log`,
`multispan-degree9.log`). These experiments are not production fallbacks. This
extreme multi-turn complete-wheel case remains a known kernel limitation and
must be rejected without publishing fabricated material. Surface accuracy alone
is not evidence of valid Boolean output. Ordinary-width wheels and the verified
pair fixtures are unaffected by this deliberately extreme test.

The [native/GUI acceptance](20261201-helical-native.md) establishes face/edge
ancestry, signed widths, explicit gear-axis placement, persistence, unchanged OK,
Undo/Redo and the existing spur behavior. The shared placement solver and generic
Twist remain unchanged.

The implementation establishes no claim about competitors' capabilities.
Sources and normal/transverse equations remain in
[Helical gear research](../HELICAL_GEAR_RESEARCH.md).
