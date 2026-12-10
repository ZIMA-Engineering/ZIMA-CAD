# Hypoid gear geometry: research in progress

## Status

Hypoid authoring is not implemented or released. The implemented straight bevel,
worm and worm-wheel commands do not establish this capability. An offset applied
to the existing bevel model is not a conjugate hypoid pair. No factory document
or native parameter contract is changed by this research record.

## Primary sources and coordinate checks

- F. L. Litvin, *Theory of Gearing*, NASA RP-1212, section 14.4:
  <https://ntrs.nasa.gov/citations/19900010277>. Its perpendicular-axis pitch-cone
  construction relates apex positions, cone angles, offset and the common pitch
  point. The two pitch cone angles sum to less than 90 degrees at nonzero offset.
  The tooth's longitudinal tangent follows the relative velocity at that point.
  These conditions locate pitch geometry; they do not define both tooth flanks.
- T. Nishino, *Computerized Modeling and Loaded Tooth Contact Analysis of Hypoid
  Gears Manufactured by Face Hobbing Process*, 2009, equations 3–21:
  <https://doi.org/10.1299/jamdsm.3.224>. The generating surface includes continuous
  cutter indexing and, for generated members, cradle rolling. Its envelope obeys
  the normal/relative-velocity meshing equation. Section 4 constructs an exactly
  conjugate pinion from the gear surface and the prescribed angular ratio. This
  construction is distinct from claiming a particular production machine's
  settings or the loaded performance of a manufactured pair. PDF page 4 was
  visually checked against extracted equations; equations in extracted text
  must not be trusted without checking their layout.
- The 2023 face-hobbing/pitch-cone study, DOI
  <https://doi.org/10.1016/j.mechmachtheory.2022.105115>, and its associated data,
  <https://doi.org/10.5281/zenodo.8065786>, are further validation candidates.
  Its full 18-page paper is now available through the university's public
  [repository](https://repositorio.upct.es/server/api/core/bitstreams/289f63b9-8044-48b8-a691-8ffc0808ddec/content).
- The 2024 uniform-depth face-milling study, DOI
  <https://doi.org/10.1016/j.mechmachtheory.2024.105629>, is available through the
  [same repository](https://repositorio.upct.es/server/api/core/bitstreams/13dd9c3d-d5e2-4e1e-b0e5-b6403b716f80/content).
  Its [published coordinates](https://doi.org/10.5281/zenodo.10820254) supply an
  independent numerical oracle for both generated members. Equations and the
  cutter/machine diagrams were visually checked against the PDF. These research
  downloads remain outside distributable source and factory assets.

NASA CR-4757 (1996) describes uniform-height spiral bevel synthesis. It must not
be treated as a general nonzero-offset hypoid solution.

## Independent analytic envelope reduction to verify

Choose a stationary frame with wheel axis Z and pinion axis parallel to Y through
`(E,0,0)`. Let the signed pinion/wheel angular speed ratio be `k`. For a point
`p=(x,y,z)` and a normal `n=(a,b,c)` on the wheel's authored surface, both rotate
by `Rz(phi)`. No normalization of `n` is required. The relative velocity is

```
v = (0,k,0) cross (Rz(phi)*p - (E,0,0))
    - (0,0,1) cross Rz(phi)*p
```

Expanding `(Rz(phi)*n) dot v = 0` gives

```
A*cos(phi) + B*sin(phi) + D = 0
A = k*(z*a - c*x)
B = k*(-z*b + c*y)
D = k*c*E + a*y - b*x
```

The associated pinion point is
`Ry(-k*phi) * (Rz(phi)*p - (E,0,0))`. This is a proposed analytic reduction for
the perpendicular-axis case, not a validated gear algorithm. Verification must
compare it with independent matrix/velocity evaluation, both phase solutions,
handedness and finite-difference tangents. Selecting a root also requires a
continuous branch and singularity/undercut checks; satisfying this scalar
equation alone does not establish a usable or noninterfering pair.

A local independent probe passed 5,000 deterministic random matrix/velocity
comparisons (maximum scaled error 1.06e-15) and 8,988 phase-root residual checks
(1.18e-15). A displaced analytic cone supplied 200 local envelope checks covering
both signed offsets, speed directions and roots. Central-difference tangent
normals agreed with independently transported source normals to 1.59e-10 in sine
of the angle. The initial local probe exposed the principal `atan2` phase jump:
phases must remain unwrapped around the selected branch before multiplication
by a nonintegral speed ratio. The corrected probe keeps that continuous phase;
it does not relax the error threshold. Evidence is under
`build/verification/gears/hypoid-envelope-probe.py` and its JSON result. This cone
is a mathematical fixture, not a tooth/blank definition or a valid hypoid pair.

## Common generating frame: independently reproduced surfaces

The subsequent face-milling probe derives both members in one common pitch
plane. Its wheel apex is the origin; the common pitch point is `(R2,0,0)`.
Let `b = beta1-beta2`, `x1=(cos(b),-sin(b),0)`, and `x2=(1,0,0)`.
The pinion apex is `O1=(R2,0,0)-R1*x1`. Unit axes are
`w1=cos(delta1)*x1-sin(delta1)*Z` and
`w2=cos(delta2)*x2+sin(delta2)*Z`. Independent checks enforce their perpendicularity,
the specified shortest axis distance and equal normal circular pitches.

Normal pitch requires `rm1*cos(beta1)/z1 = rm2*cos(beta2)/z2`.
The visually checked printed equation (1) interchanges the tooth-count factors
after cross multiplication. The independently derived equality reproduces the
published principal case: `delta1=9.582348260813305 deg`,
`delta2=78.77123688014517 deg`, `beta2=33.251382275231634 deg`,
`R1=105.2506068588696 mm`, `R2=173.31773050762033 mm`, and
`mn=2.96179995294723 mm`. All six tested cutter radii retain a 90 mm shortest
axis distance to about 2e-13 mm. Some other printed table digits differ from
these equation-derived results; they are not silently used as exact values.

The common cutter center is
`C=(R2-rc*sin(beta2),rc*cos(beta2),0)`. Wheel and pinion rolling ratios relative
to the common cradle are `k2=1/sin(delta2)` and `k1=-k2*z2/z1`.
For any authored cutter point `q`, normal `n`, member axis `w`, apex `O` and
ratio `k`, put `h=q cross n` and `v=w cross O`. Its meshing condition reduces to

```
A*cos(psi)+B*sin(psi)+D = 0
A = k*(-wx*hx-wy*hy+vx*nx+vy*ny)
B = k*(-wy*hx+wx*hy+vy*nx-vx*ny)
D = (1-k*wz)*hz+k*vz*nz
```

The selected root is continuous from the pitch region. Transform
`Rz(psi)*q-O` into the member's axis frame, then rotate it by `-k*psi` about
local Z. The normal follows the same rotations. This derivation uses analytic
cone flanks and circular cutter corners, not a fit to the published point cloud.
Finite-difference tangents at 252 points agree with transported normals within
3.45e-9 in sine of angle; independently evaluated velocity/normal residuals are
below 2.63e-14.

The two `rc_95_25` datasets contain 9,292 points in total: 6,060 working-flank
points and 3,232 root-corner points. Comparing all of them against the independently
generated surfaces gives a maximum distance of 8.202e-6 mm, below the 8.661e-6 mm
Euclidean uncertainty of coordinates rounded to five decimal places. The comparison
uses the prescribed wheel tooth phase of half a pitch and no fitted free rotation.
It also identified a dataset/description discrepancy: these files reproduce a
2.1 mm cutter point width, whereas the paper's table gives 2.4 mm. The corner
radius is `0.38*mn=1.1254839821199474 mm`, consistent with its rounded table value.
These are explicit fixture inputs/inferences, not changed acceptance tolerances.
The point-to-surface solver needed a bounded active-set step at root endpoints;
its original unconstrained inversions could select a different envelope branch.

An independent common-contact solve at 34 cradle phases on both flanks reproduced
coincident positions and aligned normals under the specified member rotations.
Some phases extend past the finite working-height domain, so this alone is not
a complete contact-ratio or solid-interference acceptance. The probes and JSON
results are under `build/verification/gears/hypoid-generation-probe*`,
`hypoid-dataset-3d-probe*` and `hypoid-contact-probe*`.

## Shared C++ arithmetic verification, 2026-12-04

The draft `kernel_api/hypoid_gear_geometry.hpp` is now compiled and exercised by
`zima_cpp_hypoid_gear_geometry_tests`. An unsigned tooth count was negated before
conversion to floating point in the pinion rolling ratio. This wrapped the
negative count and produced incorrect pinion positions and very large
derivatives. Convert the count before negation. The independent tooth-count
ratio assertion detects this error directly; do not infer correct motion from
the normal-velocity equation alone, since a root can be solved for a wrong ratio.

The Windows matrix covers the six independent pitch fixtures at scales 0.01,
1 and 100: 18 pitch solutions, 1,944 surface samples over both members, both
flanks and all three cutter branches, 87,480 derivative-interval inclusion
checks, 216 floor/corner/flank joins, and 12 invalid parameter cases. It checks
perpendicular axes, exact authored offset, equal normal circular pitches,
right-handed orthonormal member frames, direct relative normal velocities,
finite-difference tangents and first derivatives, and sampled enclosure of
derivatives through order four. Observed maxima are 2.110e-15 radians against
independent pitch angles, 4.499e-13 module-normalized velocity residual,
3.420e-9 tangent/normal sine error, and 6.635e-8 normalized first-derivative error.
Sampled interval inclusion is a regression check, not by itself a proof of a
bounded complete surface approximation.

Thirty-four independently solved common-contact roots from the earlier Python
research fixture are committed as test data. C++ retains their selected phases
within 1e-10 radians and reproduces shared positions within 3.455e-10 mm and
normal sine within 1.474e-11. All 34 deliberately phase-shifted pinion controls
are rejected by the contact-position check. Only 20 roots lie within both
members' finite working-height ranges; all 34 are reported, and none is used
to claim a complete physical contact ratio or freedom from solid interference.

The final native matrix takes approximately 0.24 seconds on the Windows host.
The existing bevel and worm geometry suites also passed (0.15 and 94.08 seconds)
in `build/verification/gears/hypoid-native-target-tests.log`; final contact
results are in `hypoid-contact-native.log` in that directory. This work changes
no native schema or factory assets, adds no user-visible controls/text, and
does not yet connect the hypoid evaluator to a product command. Linux execution,
bounded native surface construction, complete solids and GUI acceptance remain
unverified. The ordinary bevel and worm implementations are unchanged.

## Bounded surface patches, 2026-12-04

`gearing_surface.hpp` now owns the existing tensor cubic Hermite construction
and interval derivative bound used by the worm wheel. `WormSurfaceGrid` retains
its public types and subdivision decisions through aliases and forwarding
methods; the arithmetic expressions are unchanged. `HypoidSurfaceGrid` consumes
that implementation for the three exact cutter branches and both flanks, with
one shared azimuth grid. This is a bounded rectangular generating domain, not
yet a trimmed gear blank or a solid gear.

The hypoid phase evaluator rejects a nonregular contact root and any interval
crossing its selected unwrapped rolling branch. A failed bound causes subdivision,
never acceptance of a NaN error. Precision and cell-count limits reject an
unresolved domain. A negative-control interval crossing the phase cut is rejected.

For the principal fixture over cutter azimuth `beta2-pi/2 +/- 0.025` radians,
with a `0.0005*module` approximation budget, the Windows tests produced:

| Member | Cubic patches | Sample checks | Maximum sampled error, mm | Maximum interval bound, mm | Maximum joined-pole gap, mm |
| --- | ---: | ---: | ---: | ---: | ---: |
| Pinion | 2,912 | 104,832 | 1.10905e-5 | 1.47986e-3 | 6.70325e-14 |
| Wheel | 128 | 4,608 | 1.34577e-6 | 1.01560e-3 | 8.88178e-16 |

The joined-pole comparison covers 288 floor/corner/flank boundary poles.
Another 3,456 sampled patch checks cover all six pitch fixtures, three size
scales, both members, both flanks and all cutter branches. The final log is
`build/verification/gears/hypoid-surface-final-tests.log`. The complete bounded
fixture checks took 20.86 seconds for the pinion and 1.12 seconds for the wheel,
including repeated derivative bounds, patch construction, sample evaluation and
seam checks. These are test costs, not product-command or full-solid timings.

The unchanged bevel and worm regression suites passed after the shared helper
extraction (0.11 and 91.30 seconds); see
`build/verification/gears/hypoid-shared-surface-regression.log`. This change adds
no UI text, persisted contract or factory asset. Linux execution remains
unverified. Interval bounds retain the existing documented libm rounding guard;
sampled agreement alone is not a formal platform-wide rounding proof.

## Remaining acceptance

Define the generating tooth surface and its blank boundaries, derive complete
pitch placement from the chosen user inputs, and preserve the selected branch.
Trim the bounded native surface domains to those exact blank boundaries. Verify independently
predicted contact, clearance and noninterference over rotation, including
negative controls, before adding a product command. Then apply the ordinary
native history, reference-point, editing, persistence, failed-confirmation,
Undo/Redo, five-language GUI and factory/template requirements. The existing
straight-bevel reference-circle placement must remain unchanged.
