# Parametric equation curves and continuity

This Windows review updates the [original equation fitter](20261221-sketch-equations-and-wankel.md).
The GUI, command host and Part and Assembly Sketches share the fitter.

## Method

The previous interpolant did not automatically satisfy a second derivative
constraint. Trying to remove another knot from its C1 joins with a 2.5e-9 mm
handle discrepancy budget would accept all seven joins on the circle, 64
of 127 on the 32-period sine, and none of 15 on the cam. Forcing the
remaining joins without refitting would change the curve.

The new evaluator compiles the numeric expressions after the normal
Relations validation. Each scratch register carries a value, a first
derivative and a second derivative with respect to the input. The original
document evaluator still handles program control flow and unit conversions.
Each fit owns its registers. The numeric evaluator accepts a list of scalar
outputs. A third coordinate can use the same differentiation rules.
Mixed partials and time-dependent mechanism solves are outside this change.

For a signed parameter range b − a, normalized derivatives are scaled by
b − a and its square. A degree-nine span of normalized width h fixes its
first three poles at P, P + hD/9, P + 2hD/9 + h²A/72, where D and A
are the first and second normalized derivatives. The reverse end uses
−h. Four interior poles use a precomputed QR least-squares transform
at 14 Chebyshev roots. Translation to the first point reduces cancellation.
The fit checks 23 disjoint sample positions at 4e-9 mm. A trigonometric
phase-rate guard and 27 additional nonuniform samples on the final
B-spline help detect undersampling. A miss refines the failing span.
Depth 18 and 2,048 final poles are hard limits.

Each join uses one-sided derivatives from the equation. At an abs, min
or max switch, the derivative and then second derivative determine the
one-sided branch. Confirmed non-midpoint branch candidates can be split
directly. Smooth joins remove two knot copies, C1 joins remove one,
and a true corner retains multiplicity nine. The inverse insertion weights
use the two neighboring interval widths. Reinsert the knots to verify
the original spans, checking position and derivatives separately. Allow
for rounding amplified by 1/h and 1/h² when differentiating stored poles.
Clamped closed ends share a point and match only compatible derivatives.
A stationary parameter value retains its zero tangent.

The error tests sample the function. They cannot prove an interval-wide
bound for arbitrary user programs. Singular derivatives, unresolved
switches and exhausted budgets can reject a curve. Inspect the expression
and interval before retrying. No lower-accuracy fallback is used for edits.
Sketch record 37 is unchanged. The reader validates the stored representation
against the matching fitter and retains the original knots, points and IDs.
Editing an old equation recalculates the partition. No edit occurs on open.

## Regression measurements

Windows Release build, OCCT 8.0.1. Each row compares the previous and
new fits on 12,008 independent parameter samples. Times are medians of
five calls including preparation of the formula. Timings cover the
fitter only and vary with background activity. Continuity columns count
interior C0/C1/C2 knots. The number of spans is one plus the sum of those
counts. Δκ is the largest absolute signed curvature jump at a regular
join, including the seam of a closed curve. A corner has no unique
curvature. All lengths are in millimetres.

| Example | Spans | Poles | C0/C1/C2 | Max error (mm) | Max Δκ (1/mm) | Fit (µs) |
| --- | --- | --- | --- | --- | --- | --- |
| circle | 8 → 8 | 66 → 59 | 0/7/0 → 0/0/7 | 2.10392e-11 → 1.71215e-11 | 1.43358e-14 → 3.46945e-17 | 1132.4 → 192.5 |
| ellipse | 8 → 8 | 66 → 59 | 0/7/0 → 0/0/7 | 3.49871e-11 → 2.65167e-11 | 1.34781e-12 → 1.21431e-17 | 993.1 → 215.4 |
| involute | 2 → 2 | 18 → 17 | 0/1/0 → 0/0/1 | 2.41519e-11 → 1.9468e-11 | 3.5779e-11 → 3.1225e-17 | 348.6 → 80 |
| cycloid | 4 → 8 | 37 → 59 | 3/0/0 → 0/0/7 | 1.89879e-09 → 5.7409e-12 | 3.5522e-09 → 5.55112e-17 | 511.6 → 231.2 |
| wankel | 16 → 16 | 130 → 115 | 0/15/0 → 0/0/15 | 2.77128e-10 → 2.45147e-10 | 3.03569e-10 → 5.29091e-17 | 2664.6 → 757 |
| sine | 4 → 4 | 34 → 31 | 0/3/0 → 0/0/3 | 2.86319e-10 → 2.08869e-10 | 6.9304e-08 → 3.69945e-16 | 379.7 → 77.8 |
| fast | 128 → 128 | 1026 → 899 | 0/127/0 → 0/0/127 | 2.86319e-10 → 2.08872e-10 | 6.11742e-09 → 3.41061e-13 | 12576.2 → 2377.4 |
| cam | 16 → 16 | 130 → 115 | 0/15/0 → 0/0/15 | 5.73302e-10 → 5.76421e-10 | 3.53621e-09 → 1.07553e-16 | 2816 → 538.5 |
| super | 32 → 32 | 258 → 227 | 0/31/0 → 0/0/31 | 2.25732e-09 → 3.38803e-09 | 5.24147e-07 → 9.99201e-16 | 6660.2 → 2189.9 |
| corner | 2 → 2 | 19 → 19 | 1/0/0 → 1/0/0 | 7.22243e-15 → 1.25607e-15 | 0 → 0 | 177.6 → 39.3 |
| C1 | 2 → 2 | 18 → 18 | 0/1/0 → 0/1/0 | 7.46166e-15 → 9.93014e-16 | 4 → 4 | 186.1 → 54.6 |
| reverse | 4 → 7 | 36 → 52 | 2/1/0 → 0/0/6 | 3.39641e-09 → 1.68191e-09 | 1.66131e-06 → 1.77636e-15 | 890.9 → 322 |
| unequal | 11 → 12 | 92 → 87 | 2/8/0 → 0/0/11 | 2.73707e-09 → 2.44634e-09 | 2.42194e-10 → 2.42861e-17 | 1189 → 210.2 |

## Coverage and limits

The equation checks independently differentiate the final B-spline, exercise
a reversed range, unequal intervals, a closed corner, a stationary cusp,
a non-dyadic corner, a rectified sinusoid and a second-derivative jump.
They reject a pole, a discontinuity, a singular endpoint and a frequency
outside the pole budget. The legacy fixture uses the previous evaluator
to construct the complete old record. The Wankel example also exercises a
stored model. An unconstrained equation now refreshes installed offsets
when no constraint solve runs.

The native tests cover repeated equation edits, unchanged input, invalid
edits, identity and closure, Undo, Redo, round trips, extrusion, Thin,
target planes, revolution, repeated offset edits, Sweep and two-section
SweepBlend. The dialog tests open and edit equations, load and save all
thirteen library examples, and exercise the separate fit-point controls.
Formula poles remain derived. The existing interpolation tests cover
distance, X and Y dimensions in both orders, driven and driving cases,
lock states, repeated changes and drags. No new point-drag or trim
command was added. This run did not exhaust arbitrary composite
singularities, all external-reference and trim combinations, every
possible equation or other platforms.

The reproducible test entry points are `zima_cpp_sketch_spline_command_tests`,
`zima_cpp_sweep2d_contract_tests`, `zima_cpp_exact_spline_contract_tests`,
`zima_cpp_exact_spline_dialog_tests`, `zima_cpp_wankel_example` and the
airfoil, mesh and FEM tests.
