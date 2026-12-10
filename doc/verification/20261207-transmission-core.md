# Spatial transmission core

Status: native mathematical core implemented; Assembly persistence, source-mate
adoption, reference selection and GUI integration are not yet delivered by this
checkpoint. No native file format or start template changes in this checkpoint.
Existing planar mechanism authoring and manual control remain the installed UI.

## Contract

An explicit spatial revolute bearing permits one angle, and an explicit prismatic
guide permits one axial displacement while retaining its construction orientation.
The prepared support graph is a forest rooted in explicitly grounded bodies.
Every moving body has one parent joint. This directly evaluated subproblem does
not solve closed spatial support loops, arbitrary contact or free rigid bodies.
Disconnected coordinates and loops are rejected rather than silently fixed.

Constant angular ratios couple unwrapped coordinates relative to their retained
construction phases. A screw relation couples a rotary bearing to a linear guide:
`z - z0 = handedness * lead * axis_sign * (theta - theta0) / (2*pi)`.
Both supports must be coaxial on one rigid carrier (or separate grounded supports).
The selected axis directions supply `axis_sign`; right/left handedness is explicit.
Lead is positive axial advance per revolution, including thread start count.
A scalar relation never supplies the bearing/guide constraints implicitly.

Preparation resolves graph order and coordinate rates once. Motion checks every
coordinate limit and every coupling equation, evaluates proper rigid transforms,
and publishes all poses atomically. Angles retain their winding count. Invalid,
out-of-limit or numerically unrepresentable input retains the prior accepted
state. Reset and returning to the construction input restore the exact original
transforms; gesture cancellation restores an opaque accepted-state checkpoint.
Source geometry, CAD references and display tessellation do not belong to this
calculation. The later Assembly adapter must supply exact authored supports and
invalidate preparation when its actual inputs change.

## Verification

`zima_cpp_transmission_mechanism_tests` independently checks 32 combinations of
both handedness choices, both directions of each selected axis, two spatial
frames and angular/linear drive selection. More than 20,000 forward/reverse poses
cross multiple complete turns. An independent point-rotation oracle checks three
body markers, the fixed pivot, bearing axis, guide position and guide orientation.
Additional cases cover coupled limits, invalid input, exact reset/cancel, foreign
checkpoints, separate grounded support frames, multiple lead values, moving
carriers, reversed graph traversal, reordered joints and consistent ratio cycles.
Conflicting cycles, free coordinates, unsupported support loops, noncoaxial screw
axes, invalid phases, zero/negative leads and silent grounding are rejected.

The existing planar core regression retains 17,292 four-bar poses, both offset
slider-crank branches, moving prismatic frames, passive stops and failure recovery.
The measurement reports only the new screw equation/transform core and explicitly
excludes source resolution, scene preparation, picking, GPU publication and GUI
latency. A global allocation counter checks no allocations during 20,000 moves.
No end-to-end speed claim or comparison against another implementation is made.

Initial Windows run: 20,544 screw poses, maximum independent position difference
`6.39488e-14 mm`; 20,000 timed inputs with zero allocations, median `0.1 us`,
95th percentile `0.2 us`. Planar maximum four-bar oracle error was
`1.21243e-9 mm`. Logs: `build/verification/transmission-core-1207-a.log` and
`transmission-planar-regression-1207-a.log`. The final `-b` build and both `-b`
test logs passed, including added phase-precision rejection, four lead values and
exact construction-return checks. The final screw median and 95th percentile
were both `0.2 us`, with zero measured allocations and unchanged oracle errors.
These are small synthetic fixtures. Linux verification remains pending.

Localization review: no user-visible strings or controls were added. Native
exception diagnostics must be mapped to shared localized UI messages by the
future Assembly adapter, rather than exposed directly in an application dialog.
