# Prescribed histories and the Wankel section

## Boundary of the calculation

The Mechanisms player previews a prescribed scalar in Graphs. Motion remains kinematic. A load does not drive the motion, alter document history or create a structural or thermal FEM study. The input is private to the player and motion source. Closing the player or changing the motion source discards it. Hiding the graphs preserves the input. No document format, dependency or placement contract changed.

The solver-independent `zima::analysis::LoadHistory` contains a quantity, an axis, ordered numeric pairs and an optional cycle. Supported input units are N, MPa, W and A. Time means simulation seconds. Drive angle uses the signed, unwrapped coordinate of the actuated revolute joint in degrees, including its initial position. A missing angular source has no value. Playback speed scales the clock only.

Enter `x=value` pairs separated by semicolons. Decimal points and decimal commas work. A single pair specifies a constant. Multiple points require strictly increasing positions and define linear segments. Values beyond a finite interval hold their nearest endpoint. Repeat requires equal end values and uses the entire interval, also for negative angles. The chart keeps time on its horizontal axis. Each quantity and axis has a separate draft.

Graph construction uses the existing 501 kinematic samples and includes crossings of input knots within each linearly interpolated interval. A 50,000-point limit prevents unbounded display work. The cursor reads the actual current drive coordinate. For nonuniform programs, interpolation between samples approximates the angle history and can miss reversals within one interval. No additional solid evaluation or pose changes are needed to change the load.

## Example chamber

The example is offered on a compatible spatial drive with a grounded shaft bearing, a parallel journal 15 mm away and a resolved relative rotor rate of −2/3. It uses the two published Wankel examples' fixed section parameters. The drive check does not infer a solid's dimensions, clearance or port geometry.

The rotor has apex radius R = 105 mm, eccentricity e = 15 mm, width b = 80 mm and flank rise h = 21 mm. The ideal wall is the parametric epitrochoid of the housing sketch. The selected flank spans the first two tips. At shaft angle θ in radians, its outward normal angle is θ/3 + π/3. The sample pressure difference is uniform on that flank relative to equal pressure on the other two. The default illustrative pulse repeats every 1080°.

For chord L = √3 R, the signed inward force is F = Δp L b in newtons, with Δp in MPa. The resultant acts through the eccentric centre. Its contribution to shaft torque is F e sin(φ) / 1000 in N·m where φ = 2θ/3 − π/3. The cutaway arrow indicates direction only.

With flank radius r = (L²/4 + h²)/(2h) and arc angle γ = 2 asin(L/(2r)), integration of the wall and circular flank gives the following section area in mm².

```text
A = (R² + 3e²) π/3 − R² sin(2π/3)/2 − r² (γ − sin γ)/2 − 3 e L cos(φ)/2
V = A b / 1000  [cm³]
```

Virtual work gives the independent identity M = Δp dV/dθ for these units. The displayed value is one chamber's ideal pressure contribution. Combustion, friction, leakage, inertia, bearing loads, gear contact and net brake torque are outside this calculation.

## Verification on Windows

- Both distributed Wankel assemblies passed their native tests. At 0.1 MPa the projected force is 1454.92268 N. The torque vanishes at 90° and reaches 21.82384 N·m at 225°. Virtual work and cancellation at equal pressure on all flanks were checked every 5° from −360° to 1080°. A separate boundary integral with 8192 edges on each of the wall and flank agreed within 0.0001 cm³ every 45°.
- Native histories covered interpolation, endpoint hold, negative and shifted cycles, absent angles, invalid order, discontinuous repeats and non-finite data. The spatial motion, transmission pitch geometry, native pitch circle and translation contracts passed.
- The player test used a byte-identical isolated copy of the geared work example. All seven languages passed. The test switched the live theme from light to dark to light, edited loads, checked a 10 µs peak and decimal comma, rejected invalid input, sought by mouse from a nonzero starting angle and compared all four chamber readouts. It checked the original plot again after leaving the example. The revision, serialized model, camera and mesh upload count stayed unchanged during playback. For seven language runs the measured selection and paint of the chamber plot took 7–9 ms after kinematic sampling on this workstation.
- Motion program, leaf axle playback, video export and 50 signed motor regression cases passed. The GUI coverage of the chamber example used the geared assembly. Linux compilation and GUI checks remain open.
