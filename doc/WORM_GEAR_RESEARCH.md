# Cylindrical worm and conjugate worm wheel

## Scope and sources

This records the shared implementation and its Windows verification. The
commands are in the working tree; publication remains part of final delivery.
The initial family is the axial straight-profile (ZA/Archimedean) cylindrical
worm with a conjugately generated wheel. A crossed helical gear is not an
acceptable substitute for the wheel's enveloping surface.

The explicit generating transformation is based on Houser and Su,
[Definition and Inspection of Profile and Lead of a Worm Wheel,
Gear Technology, November/December 1999, pp. 17–24](https://ik.imagekit.io/agmamedia/gt/issues/1199x/gt1199.pdf#page=19),
especially the translating-worm construction on printed pp. 18–19.
[Litvin, Theory of Gearing, NASA RP-1212](https://ntrs.nasa.gov/citations/19900010277)
provides the general envelope and singularity framework. Equations below state
our own axes and the right-angle case explicitly; signs must be verified by
independent spatial velocity and contact tests before product integration.

## Axes and generating surface

Let the axial module be `m`, worm start count `s`, wheel tooth count `Z`, worm
reference radius `r1`, and wheel reference radius `r2=m*Z/2`. The signed screw
parameter is `p=hand*m*s/2`, with lead `2*pi*p`. Nominal center distance is
`E=r1+r2`. The wheel axis is world Z. The worm axis is world negative Y, with
its center at `(E,0,0)`.

An axial cutter profile `(r(u),z(u))` generates the worm surface

```text
q = (r*cos(theta), r*sin(theta), z+p*theta)
n = (p*r'*sin(theta)-r*z'*cos(theta),
     -p*r'*cos(theta)-r*z'*sin(theta), r*r')
```

The normal is `q_u cross q_theta`; it is not normalized. The profile includes
the straight flanks and the circular tool-tip corners. Its tip cylinder
generates the wheel root. Cutter addendum and actual worm addendum must remain
separate so that tip/root clearance is not lost.

Replace worm rotation `phi` by translation `-p*phi` along its local Z axis.
The wheel rotation ratio is `k=p/r2` (signed). At a contact point, the translated
axial coordinate `t=z+p*theta-p*phi` satisfies

```text
t*n_x + (r2-E-q_x)*n_z = 0
t = (E+q_x-r2)*n_z/n_x
phi = (z+p*theta-t)/p
wheel(u,theta) = Rz(-k*phi) * (E+q_x, -t, q_y)
```

This chart requires nonzero `n_x`; singularities cannot be hidden by clipping
the denominator. A separate chart or an explicitly rejected definition is
required where that condition fails. Surface-envelope singularities and
opposite-flank intersections also need independent checks.

For a planar wheel section at axial coordinate `w`, the near-contact branch is
`sin(theta)=w/r`, `cos(theta)=-sqrt(1-(w/r)^2)`. Thus `theta=pi-asin(w/r)` and
the generated profile lies exactly in wheel Z=`w`. This gives a useful chart
for native sections and surface construction; the samples themselves are not
the mathematical definition.

## Required implementation evidence

- Check the spatial normal-velocity equation independently of the explicit
  formula and verify the actual pair at several rotation phases.
- Keep the worm reference circle/cylinder and the wheel throat reference circle
  in the correct frames. Both must remain usable exact placement references.
- Bound both parameters of the wheel surface. Merely lofting a few sampled
  sections without an error bound is insufficient.
- Include cutter corners, wheel root, undercut/singular-branch rejection,
  backlash, handedness and finite face-width limits.
- Reuse ordinary blank, tooth-space and Pattern history where possible;
  persist the authored parameters in native documents and verify edit,
  regeneration, save/reopen, Undo/Redo and shared GUI placement.

An initial independent prototype checked 18,468 surface points at modules
0.1, 2 and 10 mm, one/two/four starts, 30/40/60 wheel teeth, both hands,
both flanks and three face positions. The actual rotating-worm normal velocity
residual was below 2.4e-14 in the chosen unit-speed convention. Finite-difference
normals of the generated wheel agree with transformed cutter normals (absolute
cosine error below 5.4e-15), and every point retains its exact axial section.
This verifies the local envelope equations. The C++ regression also checks the
worm's transverse section against its independently authored axial line/circle
profile. The largest relative-normal-velocity residual is 2.19e-14 and the
finite-difference normal cosine error is 5.33e-15 in the current Windows run.

## Bounded native surface construction

The wheel uses tensor cubic Hermite patches. Nested interval Taylor jets bound
derivatives in both parameters through order four. With endpoint interpolation
operators `Hu` and `Hv`, the error decomposition is
`F-Hu Hv F=(F-Hu F)+Hu(F-Hv F)`. The endpoint value weights sum to one and the
absolute endpoint derivative weights sum to at most `hu/4`. Consequently a
componentwise bound is

```text
hu^4/384 * sup|F_uuuu|
+ hv^4/384 * (sup|F_vvvv| + hu/4 * sup|F_uvvvv|).
```

The implementation takes the tighter of the two interpolation orders. It
subdivides the larger contribution and shares the same axial knot partition
between all branches/flanks, preserving coincident boundary curves. Singular
intervals subdivide; singularities are never hidden by denominator clipping.
As with the existing profile interval arithmetic, conservative libm guards are
used; this is not a formal correctly-rounded transcendental proof on all hosts.

Six bounded-surface cases cover modules 0.1, 2 and 10 mm, one/two/three starts
and both hands at axial limits `-2m..2m`. Each patch is compared against the
analytic envelope at sixteen interior points and adjoining branch control
curves must agree. Maximum measured error is 9.06e-5 mm, below each computed
derivative bound. The largest measured/bound ratio is 0.952. The grids contain
1,320–7,560 patches over both flanks; complete preparation and comparisons took
5.7–35.3 seconds on the shared Windows host. Native product integration should
avoid repeating interval preparation and bounds during solid construction.

A separate OCCT experiment constructs a 40-tooth module-2 wheel from six
bounded spline surfaces per tooth-space, with planar end caps and an exact
torus-throat blank. The space sews with zero free/multiple edges and the complete
wheel is one valid solid (volume 40,472.1 mm3). This does not yet establish native
command, ancestry/persistence or pair-contact acceptance.

The worm should use its complete closed transverse profile and bounded screw
motion. An exploratory many-turn subtraction from a cylinder returned empty or
unchanged Boolean results despite individually valid inputs. That route is not
accepted. Direct full-profile screw construction avoids that unnecessary Boolean
and retains the authored root/flank/tip boundaries; pair and dependent Boolean
checks remain required before exposing a command.

The first complete experimental pair now passed nine positions through one
worm revolution: module 2 mm, one right-hand start, 40 wheel teeth, diameter
quotient 10, 8 mm wheel width and 12 mm worm length. The direct full-profile
worm is a valid solid of volume 3,808.15 mm3. The Boolean intersection reports
zero common volume in every checked position; maximum surface separation is
7.21e-7 mm. A deliberately incorrect worm phase produces 83.1481 mm3 overlap.
The second experimental pair passed nine phases with two left-hand starts;
common volume remained zero and maximum separation was 3.77e-6 mm
(`build/verification/gears/worm-pair-left-two.log`). These checks establish
contact for two finite experimental pairs and a meaningful collision negative
control for the right-hand pair. Native authored ancestry,
downstream operations, document/GUI acceptance and complete-operation timing
remain required; the mathematical profile matrix alone does not cover them.

## Native worm and command verification

The Worm command now owns its real closed transverse Sketch and a direct
full-profile screw operation. It retains source point/curve ancestry, exposes
the exact pitch circle and stores axial module, start count, diameter quotient,
hand, pressure angle and cutter parameters in the current native gear definition.
It does not create an unused tooth-space cutter or circular Pattern.

Six Windows native cases cover one, two and four starts in both hands, a rotated
and translated Body frame, three successive module changes, native reopening,
cold regeneration and Undo/Redo. Each result is one valid solid. Face identities
remain unchanged and volume follows independently expected module-squared
scaling at fixed axial width within 2e-6 relative error. Draft preview performs
no body calculation. The native cases took 2.25–4.24 seconds each on the shared
workstation (`build/verification/gears/worm-native-tightened.log`).

An initial run exceeded that volume check with the previous approximation
budget. The test was retained; the new worm profile budget was tightened to
`min(1e-5, 1e-5 * module)` mm and the screw surface budget to
`min(5e-6, 5e-6 * module)` mm. Existing helical-gear budgets were unchanged.

The offscreen application test passed creation, whole-Origin attachment,
start/hand/lead entry, transient preview, save and edit reopening, unchanged OK,
Cancel, parameter edits, Undo/Redo and explicit regeneration. It also checked
the first private failed confirmation and unchanged second confirmation without
another calculation (`build/verification/gears/worm-ui.out.log`). The user's
running application remained open. Native Linux was not executed.

## Native wheel integration and verification

The common interval/Taylor arithmetic and analytic worm envelope now live in
`kernel_api`, with named imports for existing document callers. This keeps one
mathematical implementation and allows explicit kernel calculation to construct
the bounded wheel surfaces without making document inspection or serialization
perform surface subdivision. Internal, bevel and worm mathematics tests passed
after extraction (119.20 s total on Windows).

The wheel implementation uses an ordinary authored XZ arc profile and
full Revolution for the throat blank, a native mid-plane cutter Sketch, the
analytic ZA envelope cutter and the ordinary circular Pattern. Six named surface
branches retain provenance independently of approximation subdivisions. All
kernel-law parameters and the frame participate in history fingerprints. The
preview evaluates the same analytic law directly and clips its tooth tips to
the exact throat circle at each displayed axial station.

The native wheel matrix passed a right-hand single-start and left-hand two-start
pair in translated/rotated Body frames. Nine phases of each pair have zero common
volume; maximum separation is 1.46e-7 mm. Incorrect phasing produces 83.1485 and
93.8024 mm3 overlap. Three successive module edits (2.2, 1.9, 2.1 mm) preserve
face identity, authored history, Undo/Redo, native reopening and cold results.
Volume follows the independently expected cubic scale within 1.14e-10 relative
error. The complete matrix took 1,222.41 seconds on the shared Windows workstation
(`build/verification/gears/wheel-native-persistence-fixed.log`). This includes
Boolean pair checks and repeated cold calculation, not just command creation.

Two defects found during verification were fixed without weakening the checks:
the Revolution blank now owns a separate native construction axis sharing the
boundary endpoints, and the gear Pattern clears an unused provisional Feature
definition before persistence. The pure definition matrix passed all four module
values. Three blank profiles at modules 0.1, 2 and 10 mm also matched an independent
analytic throat-volume integral within 1e-8 relative error.

The hidden application test passed creation, whole-Origin placement, starts/hand/
lead entry, zero-calculation preview, reopening, unchanged OK, Cancel, diameter
quotient edits, Undo/Redo, regeneration and the two-step failed confirmation
contract (181.37 s, `build/verification/gears/wheel-ui.log`). Native Point
attachments to original and patterned flank edges/faces passed the three module
edits, exact contact equations, Undo/Redo, cached reopening and cold regeneration
(335.68 s, `build/verification/gears/wheel-tooth-point.log`). These are verified
Windows cases; no Linux or released-package result is implied.
