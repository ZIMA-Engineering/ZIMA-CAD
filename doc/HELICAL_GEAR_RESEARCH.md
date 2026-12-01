# External helical gear continuation

Date: 2026-12-01

Status: production integration passed [Windows native/GUI acceptance](verification/20261201-helical-native.md).
Signed Windows 2026120101 is published and [publicly verified](verification/20261201-windows-0101-public.md).
The earlier 2026113006 release remains external spur gearing. Complete helical wheels and the 14/15-tooth
fixed-center pairs now pass the finite research checks documented in the
[solid investigation](verification/20261201-helical-solid-research.md).

## Normal-system inputs and exact motion

Preserve the existing normal module `mn`, normal pressure angle `alpha_n`,
normal profile shift `xn`, generating-rack parameters and local XY datum.
For signed reference-cylinder helix angle `beta`:

```
mt = mn / cos(beta)
alpha_t = atan(tan(alpha_n) / cos(beta))
r = mn * z / (2 * cos(beta))
theta(h) = h * tan(beta) / r
S(u,h) = (R(theta(h)) * C(u), h)
```

Here `C(u)` is the transverse tooth-space profile at XY and `h` is signed axial
distance. Both axial widths use this one motion law. Opposite sides of XY must
not independently reverse handedness. A positive signed angle follows the
right-hand rotation convention about local +Z; verify the UI hand labels
against the resulting geometry. Profile shift changes tooth thickness and
radial tool position, not the reference diameter.

The normal/transverse module, pressure-angle, diameter and lead relationships
are given in [KG Stock Gears, section 9.3](https://www.kggear.co.jp/en/wp-content/themes/bizvektor-global-edition/pdf/9.3_Calculation-for-the-Normal-standard-helical-gear_TechnicalData_KGSTOCKGEARS.pdf).
Parallel-axis external mates require compatible normal geometry, equal helix
angle magnitudes and opposite hands; see
[KHK helical gearing catalogue](https://khkgears.net/pdf/2025/helical-gears.pdf).
Crossed-axis screw gears are outside this first implementation stage.

The rounded normal rack tip becomes an ellipse in the transverse section.
The root is its generated envelope, not merely the trajectory of its center.
See [Fetvaci and Senturk, 2024](https://www.jstage.jst.go.jp/article/jamdsm/18/8/18_2024jamdsm0098/_article/-char/en).
The existing `gear_geometry::Profile` already includes the transverse elliptical
tip and root-envelope equations. Retain the independent cutter-membership
check when extending its helical verification matrix.

## Fixed-center pair calculation

For a compatible pair, use transverse base radii and working angle:

```
alpha_wt = acos((rb1 + rb2) / a)
xn1 + xn2 = (z1 + z2) * (inv(alpha_wt) - inv(alpha_t))
            / (2 * tan(alpha_n))
```

This follows from the spur involute tooth-thickness equation after substituting
`xt = xn*cos(beta)` and the normal/transverse angle relation. The radial shift
is unchanged because `xt*mt = xn*mn`. The spur shift/center-distance derivation
and its restrictions are documented in
[KG Stock Gears, section 1.8](https://www.kggear.co.jp/en/wp-content/themes/bizvektor-global-edition/pdf/1.8_Rack-shift-of-the-gear_TechnicalData_KGSTOCKGEARS.pdf).
This algebra alone does not establish acceptable top land, undercut clearance,
backlash or continuous contact. The completed pair must be verified over its
working overlap and full mesh cycle, including the fixed-center 14/15 example.

The normal-system calculation also matches the published example in
[SDP/SI Elements of Metric Gear Technology, Table 6-2](https://www.sdp-si.com/D815/D815-Technical-Section.pdf#page=55):
normal module 3 mm, 12/60 teeth, 30-degree helix, 20-degree normal pressure
angle and 125-mm center distance give a total normal profile shift of 0.09809
and transverse operating pressure angle of 23.1126 degrees (rounded source values).

## Why the existing generic Twist cannot simply be enabled

The ordinary Twist path currently rotates about the profile centroid unless an
explicit axis is supplied. A tooth-space profile is eccentric: its own centroid
is not the gear center. Its section expansion also uses fixed five-degree
stations before lofting. That station count does not itself certify a radial
surface-error bound for arbitrary gear size and width.

Keep the ordinary blank/cut/Pattern hierarchy and the protected placement
contract. The gear's generated cut needs the gear-Origin axis and a quantified
surface construction. Do not silently change existing Twist definitions or
replace their established smooth angular law.

## Production surface construction

`cpp/modules/kernel_occt/src/bounded_screw_surface.hpp` retains the section's
positive rational U weights and constructs polynomial Hermite motion in V.
For odd degree `d`, equal endpoint derivative multiplicities and angular span
`delta`, the rotational remainder is bounded by
`rho * (abs(delta)/2)^(d+1) / (d+1)!`. Axial translation is linear. Degrees
5 through 25 and the number of intervals are selected from that bound; every
tooth-space edge uses the same conservative radial bound and interval partition.
Only the two redundant knots needed for C2 continuity are removed. Removing
all higher derivative knots proved unnecessarily ill-conditioned at degree 25.
The reported bound includes an explicit numerical allowance and must fit the
requested tolerance before the surface is accepted.

Profile fitting and screw motion each receive one quarter of
`min(0.001 mm, 0.0005*mn)`. Native Boolean topology retains its explicit
tolerances; validity, independent volume and exact cap checks remain separate.
This is one accuracy policy, with no coarse/fine user mode. Display polylines
are disposable and never define the profile, screw surface or pitch datum.

The native gear still owns a cylinder, a generated tooth-space cut and an
ordinary circular Pattern. The cut is one continuous screw across both signed
widths, then bounded by the finite tip cylinder before the ordinary Cut/Pattern.
The gear's local Z axis controls motion and its XY plane controls phase. Generic
Twist and the shared container-placement solver are unchanged. Existing native
gear fields already persist helix angle and widths; no new native schema field
or required sidecar is introduced.

The pair helper changes only this gear's normal profile shift. Its mate assumes
the same normal module/pressure angle and the opposite helix angle. It does not
silently move a mate or certify arbitrary tooth-tip/root clearance, strength or
manufacturability. Internal, crossed-axis, bevel and worm gears remain outside
this command.

## Earlier cubic feasibility experiment

For a point at radius `rho`, the fourth derivative of planar rotation with
respect to angle has norm `rho`. Cubic Hermite interpolation over angular step
`delta` therefore has the vector error bound:

```
error <= rho * delta^4 / 384
delta_max = (384 * tolerance / radius_bound)^(1/4)
```

Axial translation is linear and can be represented exactly by the same cubic
parameter. For a profile with nonnegative rational weights, its control-pole
convex hull supplies a conservative radius bound. A tensor-product construction
can then retain the authored section's rational U weights and use polynomial
cubic V motion. This is a proposed surface route, not yet integrated topology.
The profile-fit, screw-motion, floating-point and topology tolerances must fit
within the single overall accuracy policy; they must not each consume the
entire budget independently.

[`gear_screw_research.cpp`](../cpp/research/gear_screw_research.cpp) checks the
cubic motion independently against trigonometric rotation on the already
bounded root and flank curves. Windows MSVC optimized run:

- 56 accepted profiles, zero rejected: 8/14/20/40 teeth; beta 0, +/-15, +/-25,
  +/-40 degrees; shift 0 and 0.5; normal module 2 mm.
- Six signed axial extents per profile: +/-3, +/-10 and +/-40 mm.
- 784 motion intervals and 1,132,540 sampled comparisons.
- Largest measured motion error: 0.000244547482027 mm, within the allocated
  0.00025 mm motion budget. Largest error/bound ratio: 0.999994033914.
- Experiment runtime: 79.64 ms. This includes profile construction and sampled
  checks, not OCCT solid construction, Boolean Pattern or GUI latency.

Evidence: `build/gear-view-20261201/screw-research.log`. Still required: rational
arc surface checks, exact end-section matching, face/edge identity, sewing and
solid validity, independent volume/section/contact checks, measured complete
operations, native persistence, Undo/Redo, UI/localization and both widths/hands.

Reproduce the standalone experiment from the repository root in an MSVC
developer shell (create the output directory first):

```text
cl /std:c++20 /EHsc /O2 /Icpp/modules/document_core/include cpp/research/gear_screw_research.cpp /Febuild/gear-screw.exe /Fobuild/gear-screw.obj
build/gear-screw.exe
```

The experiment is standard C++20 with no OCCT dependency; a Linux execution has
not been performed in this Windows session.
