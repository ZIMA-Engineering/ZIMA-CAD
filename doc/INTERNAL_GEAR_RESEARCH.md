# Generated internal cylindrical gears

## Scope and implementation status

The December 2026 extension uses a pinion cutter to generate a straight internal
gear. It shares the existing module, pressure angle, profile shift, tooth count,
two axial widths, placement and blank/cut/Pattern history. Additional persisted
inputs describe the cutter tooth count, cutter profile shift and rim thickness.
The gear record is version 2. External gears retain their rack-generated roots.

Windows analytic profiles, sampled pairs, whole-solid/native operations and
hidden GUI checks pass. This document does not declare release acceptance.
Internal helical gears are not implemented. Unsupported or singular generating
branches report an unresolved draft through the ordinary confirmation mechanism.

## Sources and conventions

[KHK, Brian Dengel, Internal ring gears: design and considerations, December 2019](https://khkgears.us/media/beqhhrye/gear-solutions_khk_internal-ring-gears-design-and-considerations.pdf)
distinguishes involute, trochoid and trimming interference and gives corrected
internal-pair operating geometry. Its rounded example with module 3, 16/24 teeth
and ring shift 0.516 is a numeric comparison, not the definition of our solver.
The printed angle and involute differ slightly after rounding; tests document
that difference instead of changing the exact defining equation to match it.

[NASA CR-202465, A Basis for Solid Modeling of Gear Teeth with Application in Design and Manufacture](https://ntrs.nasa.gov/citations/19970004949)
describes the envelope condition for moving cutters. The implementation below
derives its internal rolling transform and rounded-tip envelope explicitly.
It does not use a finite sequence of cutter Boolean cuts as its profile definition.

All angles below are radians. The ring and cutter rotate in the same direction.
The normal module equals the transverse module for this straight-tooth stage.
Positive tooth thinning increases the generated tooth space. The modeled root
is determined by the specified cutter and operating center, not by reflecting
an external rack root or adding an unrelated circular fillet.

## Exact generating equations

Let ring/cutter tooth counts be Z/z, reference radii R/r, pressure angle alpha,
profile shifts X/x and generating center distance a. With inv(u) = tan(u) - u:

```
inv(alpha_w) = inv(alpha) + 2 (X - x) tan(alpha) / (Z - z)
a = (R - r) cos(alpha) / cos(alpha_w)
q = Z / z
```

In ring coordinates the moving cutter point u follows
`P(theta) = Rot(-theta) ([a,0] + Rot(q theta) u)`.
The generating envelope is the zero normal-relative-velocity branch.

The cutter flank in its local frame is
`Rot(b) rb [cos(u) + u sin(u), -sin(u) + u cos(u)]`, where
`b = pi/(2z) + 2 x tan(alpha)/z + thinning/(2r) + inv(alpha)`.
The cutter addendum radius is `ra = r + m (depth + x)` and its tip corner radius
is `rho = m radius_coefficient`. Its flank/corner tangent parameter is
`u_join = (rho + sqrt((ra-rho)^2-rb^2))/rb`.
The corner center c is the tangent flank point plus rho times its inward unit
normal. It is checked against the opposite cutter flank.

For `k=q-1`, the corner center trajectory is
`T(theta) = Rot(-theta) [a,0] + Rot(k theta) c`.
The generated root uses its outward circular offset
`T - i rho T'/|T'|`, with complex i denoting a quarter-turn rotation.
The implementation evaluates the exact speed through
`|T'|^2 = (a-k|c|)^2 + 2ak|c| (1-cos(q theta+arg(c)))`.
This avoids cancellation from separately squaring nearly equal velocity terms.
Singular intervals are subdivided or rejected, never hidden by a denominator clamp.

The root starts at `theta=-arg(c)/q` and joins the involute at
`theta=(u_join-alpha_w-b)/q`. The generated flank can be written as

```
Rot(-(u-alpha_w-b)/q-alpha_w) [Rb, a sin(alpha_w)+rb u]
```

where Rb is the ring base radius. The ring tip radius is
`R - m (1-X-tip_shortening)`; the root radius is `a+ra`.
The outside radius is the root radius plus the authored rim thickness.
The section implementation maps these coordinates into the established +Y
tooth-space convention, then places the reference-circle flank point on +X.

## Approximation and verification

The two analytic branches are approximated with cubic Hermite segments. Fourth
derivatives are enclosed using the existing outward-rounded interval Taylor jets.
The accepted segment error is bounded by `max|f''''| h^4 / 384`, with the shared
profile budget `min(0.001 mm, 0.0005 m) / 4`. Display tessellation is independent.
Semantic root/flank identities remain stable when adaptive pole counts change.

The standalone native test covers 22 profiles: several modules, ring/cutter
counts, positive and negative corrections, tip rounding and tooth thinning.
It independently checks pitch-space width, tangent joins, inverse cutter
membership and measured cubic errors against the derivative bounds.

Four sampled analytic mating cases cover 24/60 and 30/60 pairs with ring shifts
0 and 0.4. They use explicit ring tip shortening 0.1m and a pinion rack corner
coefficient 0.25. Contact ratios range from 1.67725 to 1.85763. An unshortened
20/60 case deliberately detects root interference. These are finite checks,
not evidence that arbitrary pinions fit a given ring or that strength is verified.

Whole-solid checks compare BRep volume against an independent Green integral of
the exact cavity, verify one closed valid solid and test signed widths, parameter
edits, native persistence, cold regeneration and Undo/Redo. Three such native
cases passed in 72.90 s combined under concurrent build/test load. That is a
test-suite observation, not an interactive latency guarantee.

A complete 30/60 OCCT pair passed 17 relative positions with zero measured common
volume. It uses the explicit 0.1m ring tip shortening, pinion rack corner 0.25
and 0.04 mm tooth thinning recorded in the test. Construction and intersections
took 79.94 s under concurrent load. The analytic negative case above remains
necessary: this finite successful pair does not prove arbitrary cutter/pinion
combinations compatible.

The offscreen GUI passed creation, fixed-center calculation, actual shared
reference entry and whole-Origin selection, preview without a solid calculation,
Cancel, unchanged OK without recalculation, rim editing, Undo/Redo, regeneration
and native persistence. A cutter with as many teeth as the ring exercises the
failed-confirmation contract: the first OK keeps the draft private, the second
unchanged OK saves an unresolved definition without recalculation, and Undo
restores the valid model. All five language catalogues and internal field labels
passed the translation contract. The existing external straight, compound and
helical native suites also passed (86.60, 28.41 and 137.46 s under concurrent load).

## Subsequent gear families

Straight bevel generation must distinguish a spherical involute from an octoidal
profile generated by a straight-sided crown cutter. They must not be claimed to
be interchangeable. See [Fuentes-Aznar and Gonzalez-Perez, 2016](https://doi.org/10.1016/j.mechmachtheory.2016.09.003).
The paper compares their geometry and contact behavior. NASA
[CR-185200](https://ntrs.nasa.gov/citations/19900016855) describes crown-cutter
simulation, but its finite cutting demonstration is not an accuracy guarantee
for a CAD surface implementation.

Worm wheels require the envelope of their actual mating worm/hob, including
hand, lead, module convention, axial offset and throat geometry. A crossed
helical pair alone does not implement a throated worm wheel. Hypoid pairs require
explicit offset axes and a defined generating system with contact verification;
a twisted cone does not satisfy those conditions. These stages remain pending.
