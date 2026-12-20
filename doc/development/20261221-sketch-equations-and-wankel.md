# Sketch equations, spline controls and Wankel examples

Windows development verification on 2026-12-21 used the shared C++ code, Qt 6.11 and OCCT 8.0.1. Linux CAD and packaged releases were outside this run.

## Geometry and persistence

A curve stores both coordinate expressions, the parameter interval and the named scalar assignments. The evaluator is the same relation program used in documents. It takes scalar angles in radians. The Sketcher builds a degree-nine B-spline in model coordinates from Chebyshev extrema, checks 23 independent interior samples per span and subdivides if the discrepancy exceeds 4e-9. A compatible pair of spans can lose a repeated knot when the reconstructed join is within 2.5e-9 of its shared endpoint. This allows evaluating normals at smooth joins. The checks are numerical and do not provide a uniform bound for arbitrary discontinuous or rapidly oscillating expressions. The evaluator rejects nonfinite values, a zero parameter interval and fits exceeding its depth or pole limits.

Editing a curve preserves its identity and endpoint incidence. A change between open and closed topology is rejected. Formula poles are derived. An interpolating spline instead uses ordinary fit points, with an optional local Bézier handle vector keyed by point identity. Missing vectors retain the existing automatic tangent. An ordinary point constrained onto a curve does not become a control point merely by touching the curve.

Part and Assembly use nested Sketch version 37 when any spline needs an equation or a manual tangent. Each spline row then includes both fields. Sketch version 36 reads into empty overrides and remains the output for ordinary sketches. No external files are required. The DXF editor exports a standard spline with the computed geometry. Its DXF file does not keep the ZC formula.

## Verification matrix

| Area | Checks and observations |
| --- | --- |
| Equation and history | Compared 2,004 parameter positions with the analytic housing at radii 105 and 110 mm. Error below 1e-8 mm. Checked shared seam identity, rejection of invalid input and damaged saved data, edits, Undo, Redo and native round trips in Part and Assembly. |
| Interpolation | Open and closed curves, first, interior and last fit points, more than one manual handle direction, restoration of automatic mode, repeated point moves and persistence. Checked the resulting cubic control vectors independently. |
| Fit point dimensions | Distance and signed X and Y in both orders. Driving and reference modes, applicable lock states, rejection of a locked reference, repeated value changes and drags, fully fixed rejection and serialization. |
| Profiles | 80 mm solid extrusion compared to the analytic integral, a 2 mm Thin section and both forms limited by an inclined datum at three heights. Checked volume scaling against the corresponding straight extrusion. |
| User interface | Numeric and mouse handle changes, preview, invalid input, Cancel, B-spline properties and translations. The development executable passed the start-template, spline tangent and DXF GUI checks. DXF included Undo, Redo, save and reopen. |
| Existing behavior | Serialization, exact spline contracts and dialogs, contour drag, trim fragments and contacts, external midpoint, DXF spline import, dimension command, closed spline extrusion, solid state spline documents, planar treatment and spline loop sweep passed. The broader contour suite covers 910 cases. |

The focused handle matrix uses native fit points. The existing external support and trimming suites exercise their own fixtures. They do not establish every combination of manual handles with external tangency, both contact sides, dependent trim edits or each mouse selection sequence in the full workspace. Up To coverage here is for planar targets. The localization contract and the work examples File Manager UI ran with all seven installed languages.

## Compatibility evidence

* Checked the v9 baseline inventory and sampled the tracked template paths in 39 release tags. All 17 distinct native fixtures passed opening, saving and reopening. Parts and Assemblies also passed Sketch creation, Undo, Redo and regeneration.
* Regenerated the start Part, Skeleton and Assembly templates in an isolated tree. Normalized contents were unchanged. The GUI exercised activation and command availability.
* Checked 3,997 repository-owned native assets in isolation. Two path length failures passed in a shorter directory. For 21 washer fixtures with a known cached axis sign difference, the preserved authored data regenerated identically before and after the rewrite. No factory document required an equation or a handle conversion. External manufacturer packages and user libraries were excluded.
* The protected project was unavailable at its original path. Verified the recoverable archive against its manifest, including all 172 files. Its ten older native documents predate v9 and were rejected. Separately verified the available v9 Assembly, Skeleton and referenced Part on copies with open, regenerate, save and reopen. No originals were converted or replaced.

## Wankel mechanisms

The basic example uses a housing, eccentric shaft and rotor. The geared example adds a stationary pinion and a native internal gear on the rotor. Keep the two examples in separate directories. The housing equation does not automatically resize the other documents.

The centre follows a circle of radius 15 mm. With shaft angle θ, the rotor angle is θ/3. Its three tips are 105 mm from its centre. Relative to the moving shaft the rotor joint therefore turns by −2θ/3. This also follows from the internal gear relation for 40 and 60 teeth. The pitch radius difference at module 1.5 mm is 15 mm. The small off-axis holes distinguish the rotating shaft from the fixed pinion.

The two Wankel CTests load the distributed documents. They verify 1,117 shaft positions from −36° to 1,080°, with all three tips compared against the analytic wall and saved Sketch within 1e-7 mm. The flank test samples 88,401 interior locations. The geared test also checks the fixed pinion, shaft witness point and regenerated solid validity. Intersections of the two gear solids gave zero common volume at 13 sample positions spanning one pitch. A half-tooth phase error caused interference as required. This is a prescribed kinematic model. It does not solve contact forces, sealing, combustion or output torque.

The example generator accepts an empty destination path that does not yet exist. Use `zima_cpp_wankel_example_tests <path> [--geared] --write`. Without `--write` it only verifies existing files. Both ZIPs were compared byte for byte with their individual source documents. The offline publishing tests passed. Website generation matched all 3,714 outputs and the hash manifest with the tracked valve example metadata. A pre-existing local edit to that unrelated metadata remains untouched.
