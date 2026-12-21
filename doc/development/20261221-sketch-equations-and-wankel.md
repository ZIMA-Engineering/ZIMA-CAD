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

## Gear selection and shared playback

The geared example now stores two native pitch references in its existing rotation coupling. The basic example retains a numeric ratio. No new document fields are required. The compact command resolves two immediate cylindrical gear occurrences, their coaxial bearings and the shared carrier in a prepared spatial mechanism. Both selection orders are supported. A fixed pinion reverses the relative rate on the carrier side. Reversing an axis independently changes the signed coordinate convention. Axes are checked within 1e-8 mm and 1e-10 angular tolerance. The solver derives the rate from the current gear geometry even when the cached ratio is deliberately wrong. Missing sources prevent preparation.

On Windows, the geared assembly was opened in an isolated folder and both parts were picked through the Tree. The captured dialog showed 40 and 60 teeth and a relative ratio of −2/3. In the Czech run, opening took 91 ms and unchanged confirmation took 49 ms including event dispatch. This measures a single run. Reopening the assembly after closing its tab returned it to Assembly. Explicit mechanism activation worked again. The test exercised 120 signed positions and real timer playback, pause, forward and backward seeking, stop, and video export. It checked the camera, mesh identity, GPU uploads, serialized assembly, revision and material calculation count. The control captures were repeated in all seven languages.

The player shares the FEM transport controls. It starts paused, uses the prepared mechanical solver and keeps speed, loop and preview state out of document history. A program rewinds by replaying from its authored starting pose. Continuous revolute drives use a common period of the coupled rates when found within 100 input turns. An unbounded nonperiodic drive defaults to a ten-second preview. An explicit drive limit takes priority. The existing encoder accepts 0.3 to 30 seconds per video after playback speed scaling.

The motor matrix covered 50 signed planar and spatial cases including sliders, screw drives, coupled limits and cancellation. The program and flexible leaf axle checks passed. The Assembly mode, pitch coupling, spherical four-bar, member FEM and solid FEM UI checks passed. Native gear matching also covered swapped input order, opposite axes, internal and external pairs, missing and duplicate bearings, misalignment and unrelated transmission types. These runs used Windows. Linux was not rerun.

The public recording is a separate user-supplied screen capture of the previous control layout. It starts at the example page, has no audio stream and runs for 74.43 seconds. Only the recording, poster and seven video pages were published. The updated local guide set passed the website and portable-copy checks for 3,731 outputs using the tracked valve example metadata.
