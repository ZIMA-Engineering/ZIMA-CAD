# Herringbone manufacturing geometry

## Accepted scope and current status

On 2026-12-11 the user clarified that the new herringbone command must represent
CNC machining by an end/form finger mill. The central transition must follow
the cutter's swept boundary. Joining opposite helical solids at a sharp seam,
or applying a cosmetic edge fillet afterward, does not satisfy this request.
The user also requested an optional central tool-relief groove. Both variants
remain symmetric about the placed local XY plane, with one total face width.

The initial unreleased implementation was an ideal piecewise screw surface.
Its earlier native/GUI tests establish that mathematical model and its lifecycle,
not cutter accessibility. The continuous variant now uses the three-pass form
mill described below; the separated groove variant retains the ordinary helical
construction. Application integration and acceptance are still in progress.
No revised binary has been installed or released.

## Sources and their limits

- [Moroşanu et al., Review on Study Methods for Reciprocally Enwrapping Surfaces,
  Inventions 7(1), 10 (2022)](https://www.mdpi.com/2411-5134/7/1/10),
  sections 2.8.2 and 2.10: a finger tool can be profiled from a helical surface
  by its characteristic curve and surface of revolution. The normal must be
  perpendicular to relative velocity. This is a local envelope condition;
  boundary selection and global interference still require checks.
- [Deckel Maho, US9014839B2](https://patents.google.com/patent/US9014839B2/en):
  describes multi-axis end milling with a smooth central transition and
  distinguishes it from conventional machining requiring tool runout space.
  It constructs a target transition before its machining paths. It is not
  evidence that an arbitrary post-model fillet is the envelope of our cutter.
- [Modern green and hard machining of double helical gears,
  Gear Solutions](https://gearsolutions.com/features/modern-green-and-hard-machining-of-double-helical-gears/):
  production-method comparison for separated and continuous teeth.
- [User-supplied visual example](https://www.usk-sachy.cz/2016/05/jak-budu-ridit-kolobezku/):
  photographs show the desired continuous rounded tooth trace. They do not
  identify a cutter diameter, machine setup, tooth equations or tolerances.
- [Böttcher, US1709835A, description](https://patents.google.com/patent/US1709835A/en):
  distinguishes the concave rounding left by a profiled end mill from the
  corresponding convex-side finishing required on its mate. That discussion
  also identifies the relieved centre as a non-bearing region. It is historical
  manufacturing context, not verification of the present CNC geometry.

## Independent radial finger-tool formulation

The following is our derivation, not a quoted algorithm. Its implementation and
verification status are recorded below. Coordinates use the gear axis Z and the tool axis local
Y. A tool meridian is `(H(u), rho(u))`. Its instantaneous rotational surface is

```
T(u,v) = (rho(u)*cos(v), H(u), rho(u)*sin(v))
S(u,v,t) = Rz(theta(t))*T(u,v) + (0,0,t).
```

For regular `H'(u)`, the characteristic equation reduces to

```
tan(v) = theta'(t) * (H + rho*rho'/H').
```

Both azimuth branches must be considered. A differential solution can lie
inside another tool position and therefore need not belong to the swept
boundary. Singular meridians, the cutter nose, holder accessibility, branch
trimming and self-intersection are not resolved by this equation alone.

Inverse tool profiling starts from the authored helical flank
`P(u,s) = (Rz(k*s)*p(u), s)`. Solve the radial-axis contact equation
`s*Nx - X*Nz = 0`, then set `H=Y` and `rho=hypot(X,s)`.
The research probe differentiates this implicit equation to obtain meridian
derivatives. It checks reconstruction against the existing analytic involute
and generated root, rather than a tessellated reference.

One candidate CNC reversal path has a tangent circular blend in developed
pitch-cylinder coordinates `(t, q=r*theta)`, with tool-path radius `Rc`:

```
a = Rc*sin(abs(beta))
q(t) = sign(beta)*(Rc - sqrt(Rc*Rc-t*t))                 for abs(t)<=a
q(t) = sign(beta)*(tan(abs(beta))*abs(t)+Rc*(1-sec(beta))) otherwise.
```

This is a commanded path of the cutter, not a tooth-fillet radius. The resulting
tooth transition depends on its full meridian and its motion. The pitch-plane
path is symmetric, but different tools on different wheels do not automatically
produce conjugate central flanks. Both members require contact/interference
verification before this candidate can be accepted.

## Preliminary evidence

`build/verification/herringbone-finger-envelope-1211.cpp` is an isolated research
probe, not a product kernel. It tests 20/40 teeth and helix angles ±25/±35 degrees,
both flanks and retained root/involute branches. The 20,064 sampled contacts
passed inverse helical-section reconstruction (maximum 3.90e-14 mm), independent
finite-difference cutter-normal/velocity orthogonality (1.89e-9), envelope tangent
agreement (2.08e-9), and XY reflection (7.17e-15 mm).

These are local differential checks only. Global cutter membership, cutter nose
closure, opposite-flank gouging, paired rolling contact, bounded surface fitting,
valid closed BRep construction and complete native/GUI lifecycle remain required.
The current result must not be described as a completed manufacturable gear.

## Complete-tool membership investigation

Directly inverting the entire rack-generated root produced a folded tool
meridian. It is therefore not a usable monotone finger nose. The retained
involute flank passes a separate monotonicity check (16,383 inverse samples)
and sampled global membership, but that result alone excludes the cutter nose.

The second isolated probe, `herringbone-global-envelope-1211.cpp`, retains the
inverse involute, adds its tangent conical extension, and joins a circular nose
to a flat cutter front. Radius at a specified tool height is solved from the
analytic inverse flank, not interpolated from a display polyline. At a fixed
gear radius and axial station, the swept cut is the union of the angular
intervals occupied by all relevant cutter positions. The probe solves each
radial intersection and searches for the two outer angular extrema. This also
handles a local characteristic buried by another cutter position.

For 20/40 teeth and both 25-degree helix signs, 3,200 boundary points were
checked against 513 independent poses each. Maximum sampled intrusion is
3.30e-13 mm, contact residual 8.39e-13 mm and XY mirror error 4.14e-14 mm.
The inverse, radial solves and tool equations have explicit tolerances, but
the extremum search currently uses sampled brackets. These results are not
an interval proof over the continuous domain and no BRep has been accepted.

Pair testing exposed real centre interference: the one-pass prototype's worst
sampled angular penetration is about 0.400 mm at Z=0, falling to 0.136 mm at
Z=3 mm. At Z=5/8 mm the sampled helical portions have no penetration. The first
pair probe incorrectly wrapped periodic angles around zero rather than the
current space centre; `herringbone-global-pair2-1211.log` is the corrected
evidence. The centre collision remained after this oracle correction.

A research-only two-pass finishing path adds opposite angular offsets

```
delta(t) = a/r * max(0, 1-(t/L)^2)^3,
L = reversal_path_join + tool_radius_at_gear_tip.
```

The constant `a=0.3 mm` is an explicit prototype experiment, not an accepted
automatic allowance or a product default. The two cutter paths, including their
full tool volumes, then define the relieved centre. Sampled paired checks at
Z=0/1/2/3/5/8 mm found no interference; the minimum angular clearances range
from 0.225 mm at the centre to 5.80e-7 mm in the unchanged helical region.
Independent pose checks for both finishing passes also pass. Evidence:
`herringbone-global-finishing-1211.log` and
`herringbone-global-pair-finishing-1211.log`.

This experiment demonstrates the need for mate-aware centre relief; it does
not establish automatic sizing, contact ratio, usable load-bearing width,
holder clearance or a valid closed solid. In particular, a narrow gear may
have no untouched helical region. Those limitations must be resolved rather
than hidden behind a large global backlash or a post-model cosmetic fillet.

Two finishing boundary passes alone do not prove that the entire intervening
tooth space is removed. Near the flat tool front their radial intersections
can be disjoint. A machining strategy must also clear the interior; treating
the outer two extrema as a filled interval implicitly assumes this additional
clearing motion. Neither the sampled boundary membership nor the paired
clearance test verifies that missing interior coverage.

The first finite-surface experiment is isolated in
`herringbone-finger-solid-1211.cpp`. Interpolated left/right envelope patches
and bounded caps form a closed, self-interference-free research tooth-space
solid, but its measured midpoint deviation was 0.0140 mm at a 32-by-64 grid.
A denser grid still failed the required accuracy near the root, so those
surfaces are rejected as production geometry. The long whole-gear Boolean
trial was stopped after this accuracy failure; it is not a successful gear
result or a performance claim. The current investigation also improves
conditioning of the radial intersection solve by solving its angle directly,
with a bracket tolerance, instead of recovering a small angle from a fixed
absolute height tolerance. All earlier acceptance evidence must be rerun after
that numerical change before reuse.

## Separate cutter roles and finite clearing passes

The angular global search now also refines endpoint brackets: a narrow interior
maximum can lie next to the feasible endpoint without a sampled interior local
maximum. After that correction, the 3,200-point check has maximum intrusion
4.44e-12 mm and mirror error 3.22e-12 mm. Merely concentrating a rectangular
interpolation grid near the root still fails: the flat-front/nose boundary is
a real patch boundary. The 64-by-64 positive-half experiment has 0.001735 mm
error and is rejected. Shortening the finishing support to the reversal join
also fails paired contact; the 0.23 mm / 8 mm experiment has 0.127 mm sampled
penetration at Z=2 mm (`herringbone-global-pair-short8-1211.log`).

A separate candidate uses a ball-ended form cutter tangent to the inverse
flank's conical extension. Its ball radius is derived by setting the front-flat
radius to zero; it is not an edge fillet applied to the gear. The tool has four
explicit meridian roles: spherical nose, cone, retained inverse involute, and
the continuation outside the blank. For nose angle gamma,

```
H = rf + c*(1-cos(gamma)), rho = c*sin(gamma),
Q = H + rho*rho'/H' = rf+c.
```

The resulting characteristic is regular at the tip. With side s and cutter
station t it is

```
v = atan(theta'(t)*Q)
P = Rz(theta(t)) * (-s*rho*cos(v), H, t-s*rho*sin(v)).
```

The revised research reversal is a C3 commanded motion. For x=abs(t)/L <= 1,
`theta = k*L*(15*x^2-5*x^4+x^6)/16`; outside it is
`k*(abs(t)-5*L/16)`, where `k=tan(beta)/r`. Finishing uses the earlier compact
angular offset with half-width 7 mm and amplitude 0.3 mm. The tested reversal
half-width is 5 mm. These remain explicit experimental settings, not automatic
manufacturing defaults. The two test cutters' ball radii are 1.12076 mm and
1.03222 mm for 20/40 teeth, normal module 2 mm and opposite 25-degree helices.

`herringbone-characteristic-1211.hpp/.cpp` checks 17,056 characteristic points
against 513 poses of both outer finishing paths. Maximum intrusion is
6.00e-14 mm, contact residual 4.37e-13 mm, mirror error zero; minimum sampled
axial derivative is 0.5335. Separate meridian patches achieve midpoint/quarter
point errors below 0.000025 mm in the initial outer-boundary prototype. Its
closed 20-tooth solid takes 125.410 s including validation and has volume
30027.3 mm3, but **its filled cylindrical floor is not the final manufacturing
model**. It assumes interior clearing and must not be used as evidence that
two boundary passes remove that whole volume.

The manufacturing candidate therefore uses three actual passes, with offsets
minus, zero and plus the finishing law. Each pass has both of its own flank
envelopes meeting at the cutter-tip path. Their union retains the real ridges
between passes at the tooth-space floor; it does not fill the outer extrema
with an invented cylinder. A bidirectional analytic pair check considers every
unburied boundary of all three spaces, checks membership in the union of the
mate's three intervals, and explicitly checks the mate's root core. The 20/40
pair passes 33 rolling phases at Z=0/1/2/3/5/8/10 mm, with no buried witnesses
or root-core penetration. A deliberate 0.05 rad wheel phase error produces
collisions at every tested Z. Evidence:
`herringbone-characteristic-actual-pair1-1211.log`. This remains sampled analytic
evidence; the final BRep pair still requires verification.

The first three-pass BRep union fails despite each individual swept space
passing validity/self-interference checks. Its global-in-Z interpolants do not
share exactly identical outer helical patches. The current isolated experiment
therefore parameterizes surfaces directly by cutter station, splits at motion
boundaries, and shares the unchanged outer surfaces across passes. Final union,
material membership, pair testing and performance remain open. No CNC version
has been installed in the application or released.

Sharing the stationary helical patches allowed that research union to finish
and pass self-interference checks after 214.885 s. The subsequent whole-gear
operation was stopped; no valid whole three-pass gear was obtained. A separate
sector experiment passed its first subtraction after 10.852 s, but the second
pass produced self-interference and was rejected. Neither result was accepted
by omitting checks or increasing the Boolean tolerance.

The next isolated construction directly trims the actual three-pass boundary.
Each pair of neighbouring swept spaces has a spherical-nose intersection
ridge. The two outer flank envelopes and four bounded nose patches describe
the union, retaining both physical floor ridges. Near the cutter tip, the
radial equation uses `sqrt(R^2-rf^2)` evaluated from the small nose height and
transverse displacement, avoiding subtraction of nearly equal large radii.
The two matched ridge points must agree within 1e-9 mm. These calculations are
in `herringbone-pass-floor-1211.hpp`.

The first general surface interpolator passed all grid points but failed an
independent intermediate-point check by 0.138 mm. It was rejected. A separate
coordinate-wise clamped cubic tensor interpolator preserves the explicit
uniform parameters and constant/linear coordinates. Its prototype has a
maximum sampled surface error of 2.993e-6 mm, floor errors below 6.13e-8 mm,
and sews with no free or multiple edges at 1e-7 mm. The subsequently completed
checks are recorded below. Files with `.unchecked` in their names remain
explicitly distinguished from a completed full-gear self-interference test.
No performance or finished-gear claim follows from closure alone.
Files: `herringbone-tensor-fit-1211.hpp` and
`herringbone-direct-space-1211.cpp`.

## Completed three-pass research checks

The directly constructed 20/40-tooth spaces pass ordinary validity and full
self-interference checks. Parallel complete-space verification took 65.017 s
and 96.542 s; the 20-tooth serial run took 528.359 s. The maximum independent
sampled surface errors were 3.0373e-6 and 1.8792e-6 mm. These include creation
and validation, not application command timings.

The tensor interpolator preserves constant, linear and bicubic test functions
to 2.35001e-13 mm on an independent 71 by 79 grid. Independently differentiated
characteristic normals pass 672 witnesses with residual 1.24e-10. Solid-classifier
checks compare the three real cutter intervals with BRep membership at nine
axial stations, including radial distances only 1e-5 mm above the root. The
20-tooth space passes 1,380 inside and 534 outside witnesses, including 24 real
floor gaps; the 40-tooth space passes 1,364 inside and 558 outside witnesses,
including 32 gaps. This specifically rejects filling the floor between the
outer finishing paths with an invented cylindrical removal volume.

One bounded angular sector is cut by all periodic tooth spaces. Each sector
passes a full self-interference test. Its exterior faces are then replicated,
the radial interfaces omitted, and the complete gear sewn with no free or
multiple edges. Both complete gears pass ordinary BRep validity. Adaptive
volume integration gives 30,034.997544569214 and 121,333.69205601266 mm3;
whole-versus-periodic-sector relative errors are 6.02e-10 and 6.48e-10.
The initial nonadaptive integral failed an unnecessarily strict comparison;
adaptive integration resolved that numerical integration discrepancy.

The complete 20/40 BRep pair passes 17 rolling phases with zero Common volume.
A deliberately incorrect wheel phase of 0.05 rad yields 283.67883273250408 mm3.
This verifies the tested pair, not every possible cutter/path setting, contact
stress, durability or a full machine/tool-holder collision envelope.

Evidence is in `build/verification/herringbone-space-check20-1211.log`,
`herringbone-space-check40-1211.log`, `herringbone-volume20-1211.log`,
`herringbone-volume40-1211.log` and `herringbone-brep-pair17-1211.log`.
The much larger full-gear BRepAlgoAPI_Check run was stopped after more than
10,877 CPU seconds and about 16 GB private memory. It produced no result.
The accepted evidence above must not be described as a completed global
self-interference check. The independent adjacent-sector product check below
covers the periodic sewing interface without repeating every equivalent sector.

## Product implementation and current kernel results

The shared analytic code is `kernel/cnc_herringbone_geometry.hpp`. It consumes
the existing exact involute/rack equations, extracted without equation changes
into `kernel/cylindrical_gear_profile.hpp`. The form mill has a spherical nose,
a tangent straight land and the inverse-profiled working flank. When the
original rack join lies below the nose tangency, the retained involute begins
at the first point supporting a real land of 0.05 normal module. This avoids a
reversed cone; it does not fill the floor or add a cosmetic fillet afterward.
The resulting root shape must be checked with the actual pair.

The header-only matrix passes 12/20/40/60 teeth with both 25-degree hands,
normal modules 1/2/4, and the corrected 35-degree case. Contact and global
sampled intrusion residuals are approximately 1e-11/1e-13 mm; independently
differentiated normal residuals are at most 1.07e-9, with exact axial mirror
symmetry in these samples. The 20/40 and 30/60 pairs pass the analytic rolling
test. At 35 degrees, 0.3 mm centre relief fails (872 collision witnesses);
0.5 mm passes. That failed case remains a required negative control. A single
universal centre-relief value is not a validated automatic pairing rule.

Native machining version 1 persists full reversal width, full finishing width
and transverse pitch-circle relief arc. The initial values are 10/14/0.3 mm.
The continuous command uses one generated material child, with an owned blank
Sketch, and calculates the cutter envelope directly. Groove switching rebuilds
the appropriate ordinary blank/cut/Pattern group and removes obsolete owned
data. Creation, editing and ordinary selection use wires from the same analytic
law without invoking OCCT. Shared placement is unchanged.

The kernel constructs bicubic tensor surfaces with adaptive common boundary
grids, checks nine independent quarter/midpoint samples per cell against the
analytic equation, and requires their error below one fifth of the requested
0.00025 mm surface tolerance. It sews at 1e-7 mm and cuts one periodic sector,
then replicates its exterior with authored face/edge roles. Sampled fitting
evidence is not a formal global approximation-error proof.

`cnc-herringbone-kernel1-{default,short,wheel}-1211.log` passes 20-tooth widths
20 and 10 mm, and a 40-tooth width-20 mm gear; the latter two use the opposite
hand in a rotated/translating frame. All are one valid solid. Thirty independent
working-flank/floor witnesses per case have maximum errors of 7.45e-7 mm;
inside/outside checks retain the correct material side. Unchanged calculation
reuses the existing result, and cold replay of the default gear preserves its
volume, fingerprint and reference identities. Material evaluation took
88.390/31.195/154.569 s respectively. These local runs were not an isolated
benchmark. Application interaction checks remain in progress.

The actual product BReps also pass 17 rolling phases with zero Common volume;
the incorrect 0.05 rad wheel phase produces 283.6789686037032 mm3
(`cnc-herringbone-pair1-1211.log`). This checks the product surfaces separately
from the earlier research prototype, including the corrected tangent land.
Full self-interference checks of two adjacent sectors pass for both 20 and
40 teeth, with 82 faces per checked region. The whole-gear versus repeated
two-sector volume errors are 5.12e-10 and 4.94e-9 respectively
(`cnc-herringbone-adjacent1-1211.log`, 202.083/188.325 s). These periodic checks
cover the replicated interface, but are not a completed global full-gear
self-interference run or proof of arbitrary tool-holder accessibility.

## Product lifecycle and remaining acceptance gates

- Persist the machining choice, required tool/path definition and groove
  dimensions inside the already approved new native gear definition. Preserve
  old v9 gears and their references through the agreed converter.
- Derive draft wires from the same analytic tool/path law without OCCT.
  Opening, Cancel, unchanged OK and ordinary selection must remain calculation
  free. A changed OK owns one material calculation and one Undo transaction.
- For a groove, retain the shaft core and both tooth halves in one Body; require
  positive remaining face widths and verify the actual tool's runout volume.
- Preserve semantic face/edge roles independently of adaptive pole counts.
  Exercise width/tool/path/groove changes, both helix signs, placed frames,
  impossible drafts, Undo/Redo, save/reopen and cold regeneration.
- Check exact cutter-contact equations independently, global intrusion, minimum
  thickness, singularity/undercut, solid validity and mesh across a tooth period.
  A no-intersection check alone does not establish correct transmission or contact.
- Measure full command interaction and material creation separately. Local
  mathematical accuracy cannot substitute for usable application performance.
- Review every new label/error in cs/en/de/fr/ru and verify language changes.

No shared container-placement change is required or authorized by this work.

## Native lifecycle and measured physical-analysis improvement

The eight application draft cases (12/20/40/60 teeth, both hands) pass actual
blank/root bounds, native machining persistence, one-child ownership, groove
switching without orphan Sketches, XY width witnesses and Family locks. They
invoke no OCCT calculation and take 52.3–64.7 ms per complete fixture
(`cnc-herringbone-drafts1-1211.log`). Native creation and changed machining pass
placed frames, unchanged OK without a transaction, Undo/Redo, cached save/reopen,
cold regeneration with stable references, and the two-step unresolved-definition
contract (`cnc-herringbone-native2-1211.log`, 67.695 s for the complete fixture).

Profiling the width-10 mm kernel fixture separates the 2.9 s cutter-envelope
construction from approximately 34 s of physical integration in a 47.5 s
complete calculation. The existing span-aware integrator was serial even though
each temporary exact surface domain is independent. It now evaluates at most
four domains concurrently and accumulates their results in the unchanged order.
The original integrators, 1e-12 tolerance, moment origins, analytical/repeated-solid
fallbacks and source geometry remain unchanged; small domain sets stay serial.

Three direct serial/parallel comparisons pass exact floating-point equality for
volume, tensor mass, all centroid coordinates and all nine inertia components.
The serialized source BRep is unchanged. The short placed, wide centred and
additionally rotated/translated fixtures take 22.575/64.772/27.393 s serial and
6.439/22.346/7.408 s parallel (`spline-span-properties1-1211.log`). These are
physical-analysis timings during other verification work, not complete command
speedup promises. Application and existing physical-property regressions are
recorded separately. This calculation-only change introduces no user-visible
text and needs no new localization keys.

The final application fixtures also pass both continuous and grooved modes,
including actual controls, shared placement, Cancel, unchanged/changed OK,
Undo/Redo, native Save, regeneration, failed confirmation and five languages
(`cnc-herringbone-ui2-1211`, `herringbone-groove-ui2-1211`). Continuous opening,
creation and changed OK take 187 ms, 16.016 s and 16.007 s; the corresponding
groove values are 183 ms, 12.111 s and 6.475 s. Both screenshots were inspected.
The executable SHA-256 is
`d99afafb9dee9c72976db5ac95f1eeacc743c146aa9e591156e6d9f1f6c88df5`.
Existing Body/Save physical properties, Loft, modeled threads and ordinary
spur/helical/internal gears pass their relevant regression matrices on the
integrated code. These results do not extend the finite manufacturing/contact
checks into certification of arbitrary cutter holders, setups or input pairs.
