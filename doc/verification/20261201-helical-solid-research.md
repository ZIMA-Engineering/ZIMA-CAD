# Helical solid investigation

Date: 2026-12-01. Windows, MSVC 14.51, OCCT 8.0.1.

This is experimental evidence, not product acceptance. The production helical
guard remains enabled. No helical command or release is complete yet.

## Construction being investigated

`cpp/research/bounded_screw_surface.hpp` carries an authored rational section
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

## Observations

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

## Remaining work

The subsequent clean-operation check failed. With the optional diagnostic
Common/single-tooth Cut calls disabled, the same positive 40-degree fixture
returned 51660.864019 mm3 instead of the fitted-section integral
41506.611872 mm3 (analytic section: 41506.629948 mm3). The separate section
allowance was 0.357559 mm3 and the screw-motion allowance 0.026160 mm3;
the result exceeded both by orders of magnitude. See `solid-tight-volume.log`.
The earlier successful run is not evidence of a repeatably correct standalone
Boolean. Investigate input mutation, intersection preparation and surface
parameter curves before production integration. Production helical generation
remains disabled.

The high-degree construction needs a defensible floating-point/conditioning
bound, a broader degree/angle/width matrix, and tighter area/volume error
accounting. The research now separates fitted-section and screw-motion volume
allowances; the independent check correctly rejected the clean-operation run.
Multi-span kernel failures are unresolved. Timings do not yet
justify a product performance claim.

Verify opposite-handed pairs over complete phase and axial ranges, fixed-center
14/15 pinions, deliberate interference controls, both end extents and explicit
gear-axis placement. Then integrate native face/edge/vertex ancestry, ordinary
blank/cut/Pattern history, persistence, unchanged OK and GUI. Do not silently
substitute the existing five-degree loft or change the shared placement solver.
The single requested accuracy policy remains the objective.

The implementation establishes no claim about competitors' capabilities.
Sources and normal/transverse equations remain in
[Helical gear research](../HELICAL_GEAR_RESEARCH.md).
