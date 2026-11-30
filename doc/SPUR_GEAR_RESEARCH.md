# Spur gear geometry and pair design research

Date: 2026-11-30. Scope: external, parallel-axis, involute spur gears.

## Decision and present evidence

Use one mathematical definition, one accuracy policy, and an explicit mating
pair calculation. The user's final decision replaces the earlier idea of two
or three selectable accuracy modes. Adapt the number of curve segments to a
bounded error; do not offer a cheap tooth with a different root shape.

This is research and a standalone C++ numerical experiment, not an implemented
CAD command or a manufacturing approval. Pair equations, five undercut examples,
and involute approximation have been checked. General cutter-envelope trimming,
complete solid construction, meshing collision verification and product lifecycle
integration remain to be implemented and verified. No GUI windows were opened
during this follow-up, as requested by the user.

The proposed system has five stages:

1. Resolve the independent gear/pair inputs and solve the operating geometry.
2. Generate each actual tooth boundary from its involute and specified cutter.
3. Check the usable flanks, clearance, backlash and contact of the pair.
4. Create the editable blank, tooth-space cut and circular Pattern.
5. Report dimensions, numerical error and complete-operation cost separately.

## 1. Inputs and ownership

For each gear retain module `m`, integer tooth count `z`, reference pressure
angle `alpha`, profile shift `x`, face width, cutter definition, tooth-thickness
allowance and explicit tip shortening. The cutter definition needs its active
flank, depth, corner radius and any protuberance; a generic fillet radius on the
finished gear does not determine the generated root.

For the pair retain the actual mate's parameters, center distance `a`, desired
backlash and which inputs are fixed. Do not silently modify a fixed existing
wheel to make a replacement pinion fit. The following are calculation routes,
not accuracy modes:

| Fixed inputs | Solved result |
| --- | --- |
| `m, alpha, z1, z2, a`, nominal zero backlash | Required `x1 + x2`; distribution still needs a choice |
| Same inputs and a fixed mate `x2` | Required `x1`, then feasibility checks |
| Both shifts and tooth counts, nominal zero backlash | Working pressure angle and center distance |
| Actual tooth thicknesses and fixed center distance | Actual geometric backlash; compare with the requested value |
| Fixed mate and center distance, candidate pinion tooth counts | A separate feasible/infeasible result and ratio for each integer count |

Profile shift is not a fractional change of tooth count. Changing `z` changes the
ratio and reference diameter. Profile shift does not change `m`, `z`, the
reference diameter or the base diameter. No automatic module change is allowed
when the mate's basic rack is fixed.

Paired design must have one owner for driving parameters or a one-way reference
to a native mate. Never create two Parts that recursively drive each other.
Placement uses the existing protected shared contract. Native persistence design
requires the separate agreement specified in AGENTS.md before product edits.

## 2. Reference and operating geometry

Use radians in equations, millimetres for the examples, and
`inv(alpha) = tan(alpha) - alpha`. Subscripts 1 and 2 identify the pinion and wheel.
The initial implementation uses a common module and reference pressure angle.

```text
reference radius       r_i  = m*z_i/2
base radius            rb_i = r_i*cos(alpha)
base pitch             pb   = pi*m*cos(alpha)
reference center       a0   = m*(z1 + z2)/2
working angle          alpha_w = acos(a0*cos(alpha)/a)
working radii          rw_i = a*z_i/(z1 + z2)
nominal shift sum      x1+x2 = (z1+z2)*(inv(alpha_w)-inv(alpha))/(2*tan(alpha))
ratio magnitude        i = z2/z1
```

The last shift equation assumes nominal tooth thickness and zero backlash.
Its inverse solves `inv(alpha_w)` first and then
`a = a0*cos(alpha)/cos(alpha_w)`. In particular, `a0 + m*(x1+x2)` is not an exact
general formula. A real working angle and nondegenerate contact geometry are
required; clamping an invalid `acos` input would conceal an impossible request.
These conventions are consistent with [KG's profile-shift equations and worked
example](https://www.kggear.co.jp/en/wp-content/themes/bizvektor-global-edition/pdf/1.8_Rack-shift-of-the-gear_TechnicalData_KGSTOCKGEARS.pdf).

An independent thickness check follows directly from the involute:

```text
alpha_R = acos(rb/R), for R >= rb
s(R) = 2*R*[pi/(2*z) + 2*x*tan(alpha)/z + inv(alpha) - inv(alpha_R)]
pw = 2*pi*a/(z1+z2)
j_tw = pw - sw1 - sw2
```

If `Delta_s_i` is a positive tooth-thickness reduction at the reference circle,
its reduction at the operating circle is
`Delta_s_i*cos(alpha)/cos(alpha_w)`. Consequently:

```text
j_tw = 2*a*[inv(alpha_w)-inv(alpha)-2*tan(alpha)*(x1+x2)/(z1+z2)]
       + (Delta_s1+Delta_s2)*cos(alpha)/cos(alpha_w)
```

Keep radial profile shift, thickness allowance/backlash, tip shortening and tip
relief as separate quantities. A zero-backlash algebra example does not specify
a suitable working clearance. [KG's backlash chapter](https://www.kggear.co.jp/en/wp-content/themes/bizvektor-global-edition/pdf/1.7_Backlash_TechnicalData_KGSTOCKGEARS.pdf)
describes center-distance and tooth-thickness contributions. Selection of the
actual allowance also needs manufacturing and operating requirements.

## 3. Generated root and undercut

Manufacturing undercut removes part of the root/flank during generation.
Interference is unwanted penetration of the actual mating profiles during
operation. They are related but require different checks. An undercut tooth can
be a valid CAD solid; that alone proves neither acceptable contact nor strength.

For the basic straight-flank rack screen with active addendum coefficient 1:

```text
x_min = 1 - z*sin(alpha)^2/2
z_limit at x=0 = 2/sin(alpha)^2
```

At 20 degrees the strict limit is approximately 17.0973 teeth, so 18 is the first
integer above it. For 14 and 15 teeth the corresponding shift screens are
0.181156 and 0.122667. Do not turn a rounded "17 teeth" rule into a universal
validator. The [SDP/SI technical reference](https://www.sdp-si.com/D815/D815-Technical-Section.pdf)
connects generation undercut with base-circle/contact limits. The abstract of
[Alipiev, Antonov and Grozeva (2013)](https://doi.org/10.1016/j.mechmachtheory.2013.01.012)
also identifies cutter-fillet-induced undercut modes beyond the traditional
straight-flank condition; its full paper was not available for this review.

The root must be the envelope of the moving cutter boundary. For a rounded rack
corner, the corner center's trajectory alone is not the root curve. The cutter
radius must be included. This distinction is explicit in
[Fetvaci and Senturk (2024)](https://www.jstage.jst.go.jp/article/jamdsm/18/8/18_2024jamdsm0098/_article/-char/en).
The following independently derived planar formulation is the research basis:

```text
cutter point (u(s), v(s)); gear rotation phi; gear reference radius r
Q(s, phi) = Rot(-phi) * (u(s)-r*phi, r+x*m+v(s))
envelope condition: det(Q_s, Q_phi) = 0
where u'(s) != 0:
phi(s) = [u(s) + (v'(s)/u'(s))*(x*m+v(s))]/r
```

Use the determinant form near singular denominators. A straight cutter flank
generates the involute. A circular cutter corner generates the root envelope.
This avoids treating thousands of incremental solid subtractions as the
mathematical definition.

For the numerical fixtures, the cutter uses depth `h=1.25*m` and
`rho=0.25*m/(1-sin(alpha))`, tangent to the active flank at `v=-m`:

```text
vc = -h + rho
vt = vc - rho*sin(alpha)
uc = pi*m/4 + vt*tan(alpha) - rho*cos(alpha)
u(theta) = uc + rho*cos(theta)
v(theta) = vc + rho*sin(theta),  -pi/2 <= theta <= -alpha
```

The production algorithm must split envelope candidates at singularities,
cusps, intersections and cutter-segment transitions. Determine which pieces
bound the remaining material using the swept-cutter side, discard internal
loops, and join only the retained branches. Do not force a smooth artificial
fillet across a real undercut intersection. Normal uncut root/flank transitions
should retain their generated tangent continuity.

The experiment intersects the root with the positive involute branch in five
specific undercut cases. It then independently checks membership in the swept
periodic rack by inverse rigid motion. With `m=2`, `alpha=20 degrees`, `x=0`:

| Teeth | Base radius, mm | Retained involute start radius, mm |
| --- | ---: | ---: |
| 8 | 7.517541 | 7.613563 |
| 12 | 11.276311 | 11.302707 |
| 14 | 13.155697 | 13.164978 |
| 15 | 14.095389 | 14.099555 |
| 17 | 15.974775 | 15.974783 |

These fixtures demonstrate removal of a positive involute interval. They do not
implement arbitrary cutter profiles or a general envelope arrangement. The
sweep oracle is sampled; the tiny discarded interval for 17 teeth is below its
resolution, so that case verifies the intersection and retained boundary only.

## 4. Pair checks and the 14/15-tooth example

For untruncated active involutes, the transverse contact ratio is

```text
epsilon_alpha = [sqrt(ra1^2-rb1^2)+sqrt(ra2^2-rb2^2)-a*sin(alpha_w)]/pb
```

See [KG's contact-ratio chapter](https://www.kggear.co.jp/en/wp-content/themes/bizvektor-global-edition/pdf/1.9_Contact-ratio-and-Specific-sliding_TechnicalData_KGSTOCKGEARS.pdf).
Continuous ideal spur contact requires at least one tooth pair throughout the
cycle; a design needs margin beyond the limiting ratio 1.

Our proposed checker must use the *retained* involute intervals. Let `qFi` and
`qAi` be their starting and tip distances along the tangent from the base circle,
and `L=a*sin(alpha_w)`. Intersect the two admissible intervals:

```text
q1_low  = max(qF1, L-qA2)
q1_high = min(qA1, L-qF2)
usable contact ratio = max(0, q1_high-q1_low)/pb
```

This interval check does not replace collision testing of the remaining roots,
tips and inactive flanks. Positive radial root clearance alone is insufficient.

The following is an original illustrative calculation, not a reconstruction of
the customer's unspecified gears. Fix the same wheel at `z2=40`, `x2=0`,
`m=2 mm`, `alpha=20 degrees`, tip diameter 84 mm and root diameter 75 mm.
Keep the center distance **55.3 mm** for both pinions:

| Quantity | 14-tooth pinion | 15-tooth pinion |
| --- | ---: | ---: |
| Required `x1`, nominal zero backlash | 0.704663419 | 0.153030690 |
| Working pressure angle | 23.421981 degrees | 20.837215 degrees |
| Pinion working pitch diameter | 28.674074 mm | 30.163636 mm |
| Wheel working pitch diameter | 81.925926 mm | 80.436364 mm |
| Pinion tip diameter | 34.618654 mm | 34.612123 mm |
| Pinion root diameter | 25.818654 mm | 25.612123 mm |
| Pinion tip arc thickness | 0.557514 mm | 1.165248 mm |
| Contact ratio | 1.356080 | 1.542834 |
| Minimum of the two radial clearances | 0.390673 mm | 0.493939 mm |
| Ratio magnitude | 2.857143 | 2.666667 |

For the 14-tooth pinion, shorten the tip **radially by 0.1 mm** (`k=0.05` in
`ra=m*(z/2+1+x-k)`). Without it the tip arc thickness is only 0.388059 mm.
The example chooses `0.2*m=0.4 mm` as a top-land screen, not a universal standard
minimum. The stated contact ratio includes the shortening. Root radii use
`rf=m*(z/2-1.25+x)` for this cutter only.

Both examples pass the basic undercut screen and place their calculated contact
endpoints on the retained involutes. The wheel itself is unchanged, although its
*working* pitch circle changes between the two pairs. The speed ratio changes.
Margins near the active root are small. Full-cycle collision, manufacturing
allowances, center-distance variation and load capacity remain unverified.

The numerical program separately checks allocating 0.05 mm transverse backlash
through pinion tooth-thickness reduction while holding the nominal shifts and
mate fixed. That is an algebra check, not a second fully generated pair. Avoid
trying to obtain every desired backlash by changing `x`: that can reintroduce
undercut or thin the tip.

## 5. One accuracy policy with measured error

Proposed total geometric error budget:
`epsilon_total = min(0.001 mm, 0.0005*m)`, with `m` expressed in millimetres.
Allocate at most a quarter to curve approximation; reserve the remainder for
root solving, boundary construction and solid/export operations. This is a
candidate engineering budget, not an already verified whole-solid guarantee.
Smaller feature clearances may require automatic refinement. Failure to meet
the budget must be reported, not silently accepted or hidden by display settings.
Classify undercut from the analytic geometry even when its depth is below the
ordinary representation budget. Preserve real branch intersections; if the
required topology is below the supported numerical resolution, report that
limitation instead of silently deleting the undercut.

The authored involute remains analytic:

```text
C(t) = rb*(cos(t)+t*sin(t), sin(t)-t*cos(t)), t >= 0
C'(t) = rb*t*(cos(t), sin(t))
|C''''(t)| = rb*sqrt(9+t^2)
```

On `[a,b]`, cubic Hermite interpolation has Bezier control points
`C(a)`, `C(a)+C'(a)*(b-a)/3`, `C(b)-C'(b)*(b-a)/3`, `C(b)`.
A conservative position-error bound, derived coordinate by coordinate, is

```text
E <= sqrt(2)*rb*sqrt(9+b^2)*(b-a)^4/384
```

Bisect until the bound meets the curve budget. It bounds corresponding-parameter
position error, and therefore also gives a positional Hausdorff bound for the
two complete parameterized arcs. Floating-point evaluation and topology still
need their own checks. At `t=0`, the parameter derivative vanishes; use the
analytic limiting tangent, never normalize that zero vector.

The standalone experiment checks this bound against 401 samples per segment.
It sweeps tolerances to investigate cost; those test values are **not product
accuracy options**. At the proposed quarter-budget, all six fixtures need only
4 or 8 cubic segments per untrimmed flank. The root requires its own certified
approximation and singularity-aware splitting before applying this policy to
the complete tooth.

Display tessellation remains separate. Manufacturing flank tolerance classes in
[ISO 1328-1:2013](https://www.iso.org/standard/45309.html) are also separate from
CAD approximation error. There is no claim that a 1-micrometre CAD budget grants
a particular manufacturing quality grade.

## 6. Editable CAD construction and performance

Preserve the requested history: selected plane/frame, cylindrical Extrusion,
one parametric tooth-space removal, and ordinary circular Pattern with count
linked to `z`. A cut-only definition needs its blank to contain the tooth tips;
an arbitrary smaller existing cylinder cannot produce the same finished gear.
Both sides of a space, root transitions and tip intersections must have stable
semantic ownership before the solid calculation.

Store the gear/cutter parameters, retained branch intervals and necessary native
reference geometry in the Part. Reference/base/working circles and the gear axis
must be real dimensionable references. A working circle belongs to a particular
pair configuration. Do not present it as an invariant property of the wheel.
Do not derive dimensions from display polylines or OCCT edge numbering.

Following [the feature performance guide](FEATURE_PERFORMANCE_GUIDE.md), use
native math for transient wire/dimension previews. Opening Properties installs
one rollback/input scene. Preview updates own only their transient overlays;
unchanged OK performs no geometry calculation and creates no Undo transaction.
Changed OK calculates privately, validates and commits through the shared
confirmation path. Cancel restores ordinary history and selection.

Calculate one tooth-space operand, reuse exact rotated instances, and benchmark
the established Pattern path and permissible batching. The editable history
does not imply `z` independent approximations or repeated unrelated scene loads.
Reuse requires identical actual inputs; changes to module, count, shift, cutter,
allowances or source frame invalidate the affected calculations. Keep ordinary
wire-only selection and double-click dimension inspection.

The numerical benchmark measures only creation of the cubic flank segments,
including vector allocations and consumption of every control point. It excludes
root calculation, solid Boolean operations, Pattern, tessellation, persistence,
GUI and export. Runs use MSVC `/O2`, Windows x64, Intel Core Ultra 9 285HX,
31 measured batches of 2,000 calls after one warm-up batch. Times are observations,
not pass/fail thresholds. See the [raw numerical record](verification/20261130-spur-gear-research.txt).
At the proposed quarter-budget, median isolated-flank times across the six
fixtures were 0.324 to 0.665 microseconds; the full observed batch range was
larger. This shared-PC measurement is not a controlled whole-application benchmark.
Do not extrapolate sub-microsecond flank timings into a promised whole-gear time.

## 7. Verification and implementation gates

Completed by [the standalone C++ program](../cpp/research/spur_gear_research.cpp):

- KG's `m=2, z1=20, z2=60, a=80.5` worked example: the direct shift sum is
  0.255772353; the printed 0.2557 uses rounded intermediate values. The working
  angle matches 20.955894 degrees within the printed precision.
- Independent bisection inversion of the involute function versus the
  center-distance angle, working tooth-thickness closure, and backlash allocation.
- Two fixed-mate 14/15 examples: top-land screen, radial clearances, contact
  endpoints, cutter radius, envelope determinant residuals and generated flank
  thickness versus the independent involute thickness equation.
- Five actual undercut branch intersections and independent sampled cutter
  sweeps, with the 17-tooth resolution limit stated above.
- Six scale/count/shift fixtures at four experimental tolerances, error bounds,
  sampled errors and repeated timings. No timing threshold hides a slow case.

Build in an x64 MSVC developer shell from the repository root, using an existing
or newly created scratch directory under `build/gear-research-20261130`:

```powershell
cl /nologo /std:c++20 /O2 /EHsc /W4 cpp/research/spur_gear_research.cpp /Fe:build/gear-research-20261130/spur_gear_research.exe /Fo:build/gear-research-20261130/spur_gear_research.obj
& build/gear-research-20261130/spur_gear_research.exe
```

The source uses only standard C++20. Linux compilation/execution has not been
verified on this Windows host. No product files, document formats, factory
models or GUI strings changed; the localization review found no product text
requiring catalog updates. No new Windows release is required for this research.

Next gates, in order:

1. Generalize cutter-envelope branch selection. Cover negative/positive shift,
   shallow and deep undercut, near-limit teeth, cutter corner variations and
   protuberance. Independently bound both root and flank errors, tangent error
   where smooth, closure and self-intersections. Keep real non-smooth transitions.
2. Check actual pair geometry over a complete tooth-pitch cycle for identical
   teeth, both loaded flank directions, backlash and center-distance extremes.
   Include pattern seams and tooth-specific variations where present. Separate
   tangential contact from penetration using the error budgets of both profiles.
3. Verify measurements: reference/base/tip/root/working diameters, tooth thickness,
   retained involute start, contact ratio, span over teeth and over-pin dimensions.
   The last two measurement implementations are not present in this experiment.
4. Build one space and the whole solid; verify manifold material and convergence
   of volume/mass and exported geometry. Benchmark root, one cut, Pattern and
   complete cold/warm creation separately on representative modules and counts.
5. Agree persisted contracts before product integration; then cover references,
   real GUI editing, unchanged/changed OK, failure confirmation, Cancel,
   Undo/Redo, save/reopen, drawings, start templates and affected library assets.
   GUI testing remains deferred while the user's no-window request is active.

## Standards and source limits

Official metadata identifies [ISO 21771-1:2024](https://www.iso.org/standard/84949.html)
for cylindrical gear geometry and [ISO 21771-2:2025](https://www.iso.org/standard/78378.html)
for thickness/backlash calculation and measurement. The former has a replacement
draft under development. Normative full texts were not reviewed; this research
does not assert ISO conformity. Load-capacity validation is a separate task;
[ISO 6336-1:2019](https://www.iso.org/standard/63819.html) is a relevant entry point.
Material, heat treatment, torque, speed, lubrication and load spectrum cannot be
inferred from successful geometry.

The manufacturer's chapters and the open research paper provide the cited
technical starting points. Equations were implemented independently, and the
example, error-bound derivation and numerical results above are original project
work. No third-party diagrams, implementation code or standards tables were
copied into the repository.
