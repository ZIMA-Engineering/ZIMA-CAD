# Mechanisms and transmission follow-up

## Status and ordering

The user closed this batch on 2026-12-09 after adding Screw and Cam. Complete
Windows 2026120904 acceptance and delivery first. This document records the next
implementation scope; it is not evidence that these new commands are finished.
The urgent nested-subassembly reference fix was published in 2026120903.

Windows 2026120904 acceptance and local delivery are now complete; see the
[public record](../verification/20261209-windows-0904-public.md). The basic motor
and symbol are implemented in the subsequent development source using the
existing native drive fields. Its [finite Windows verification](../verification/20261209-mechanism-motor.md)
passed 50 motor cases and the existing Assembly/Mechanisms matrix. The engineering
tables now contain Transmissions, relocated Gears and V/flat pulley reference
pages; see their [finite verification](../verification/20261209-transmission-tables.md).
The V-belt pulley generator is implemented and locally verified with its
versioned Part reader, factory conversion and start-template GUI checks;
see [its finite acceptance record](20261209-v-pulley-command.md).
The remaining transmission, trajectory, cam, other gear generators and real
thread work is pending. The next command uses exact pitch-circle references;
its [integration plan](20261209-transmission-reference-command.md) is not yet
an implemented authoring workflow.

## Requested behavior

| Area | Requested result |
| --- | --- |
| Motor | A basic rotary or linear drive attached to an existing movable joint, with a visible, screen-constant symbol and ordinary Properties. |
| Transmission | Pick input and output pitch circles in the View. Resolve exact axes, native gear definitions, ratio and rotation direction. Validate native tooth compatibility and axis arrangement. |
| Belts | Flat, V-belt and toothed-belt transmission choices, using effective/pitch dimensions and the appropriate direction/profile checks. Initial kinematics assumes no slip; do not imply a strength or belt-tension calculation. |
| Screw | Select the two components and their screw axis; infer native thread lead/hand where possible, otherwise accept explicit values. Couple rotation to translation. Solid thread geometry is not required for this mate. |
| Cam | A cam/follower contact mate using exact authored geometry, an explicit contact side and a continuous solution branch. Detailed follower choices remain to be designed against the available solver. |
| Robot path | Constrain the authored tool endpoint to a trajectory, with continuous joint solving and a separately defined tool orientation. |
| Trajectory | Create a mechanism-owned planar Sketch or spatial 3D Curve using existing editors. Keep it under the mechanism, normally white, independently visible, and absent from Drawing views. |
| Part Mechanics | Add a V-belt pulley generator; integrate the existing hypoid research where verified and add herringbone gearing. Preserve exact authored parameters and references. |
| Real threads | Optional, default-off solid thread geometry in Hole and Thread. Preserve the existing fast representation when disabled. Verify internal/external geometry, entry/end conditions and calculation cost. |
| Engineering tables | Create a top-level Transmissions category, move Gearing from Shafts and Grooves, and add suitable pulley/belt material. Preserve links. Keep technical sources in development verification records rather than visible end-user tables. |

Research uses available manufacturer technical material, with independent checks
of dimensions and equations. Do not copy entire third-party catalogues into the
factory library. UI and library navigation require cs/en/de/fr/ru localization.

## Existing implementation to reuse

Read-only inspection at `b826d0ffbf897253eec2a464c84d36676c685909` found:

- `PlanarMechanismDefinition` already persists `driven_joint_id`, `drive_speed`,
  joints and RotationRatio/Screw couplings. The existing definition dialog exposes
  coupling joint selectors. The new picking workflow must reuse their equations.
- `TransmissionMechanism` already supports exact constant-ratio couplings, screw
  lead and handedness, independent inputs and point/frame inverse kinematics.
  Its documented supported topology is a forest of grounded bearings/guides;
  this does not establish support for arbitrary closed spatial contacts.
- `MechanismMotionController` prepares and publishes transient poses. Its current
  timer checks source validity; it is not a motor playback implementation.
  Basic motor authoring can use the existing persisted drive fields.
- `hypoid_gear_geometry.hpp`, its native tests and `HYPOID_GEAR_RESEARCH.md` exist.
  The ordinary gear command currently offers External, Internal, Bevel, Worm
  and WormWheel, without Hypoid or Herringbone options.
- Hole/Thread store pitch, handedness and lengths, but no real-thread switch.
  Existing coupling records have no persistent pitch-circle source references,
  belt profile, trajectory ownership or cam contact definition.

## Approved native persistence scope

No native format is changed by this note or by Windows 2026120904. The user
explicitly approved the following scope on 2026-12-09, including compatibility
from version 9, affected factory assets/start templates and protected-project
verification on isolated copies. The user additionally required an internal
converter for every format change; this is now recorded explicitly in AGENTS.md.

1. Extend Part definitions only for the new pulley/gear parameters and optional
   solid threads. Existing models default to their present representation and
   retain authored dimensions, identities, reference sides and geometry.
2. Extend Assembly mechanism definitions for exact transmission source references,
   belt parameters, mechanism-owned trajectories and point/path or cam contacts.
   Reuse existing motor and screw fields wherever sufficient. Never store required
   definitions in sidecars or derive reference identity from display triangles.
3. Assign explicit newer native versions and retain readers/read-time conversion
   for the published version 9 baseline and every later released format. Current
   baseline: Part outer/payload 59/82, Assembly 42/56, Drawing outer 22. Preserve
   immutable baseline bytes; older applications need not understand new features.
   Every version transition ships with an internal conversion step, including
   explicit defaults for additive fields. Opening converts in memory without
   overwriting the original; explicit Save/Save As writes the current format.
4. Inventory the affected tracked factory assets, embedded documents and start
   templates; use the native implementation to regenerate, save and reopen the
   affected assets. Verify all 1,705 currently published factory documents, plus
   new assets. Create new Part/Assembly documents from the updated templates in
   the real GUI and check active context and command availability.
5. Include the protected `ZE0176-TOYOTA-G92K1X` project in the agreement. A fresh
   read-only filename inventory found seven `.prtz`, one `.asmz`, two `.drwz` and
   one legacy `.prt`, including recovery copies. Before any conversion work,
   revalidate a recoverable full-project backup and inventory dependencies. Test
   on isolated copies only; do not replace originals. Previously documented
   unsupported pre-version-9 files remain explicitly outside the compatibility
   promise; report them rather than claim they were successfully migrated.

The agreement is for the listed feature data, factory assets and isolated-copy
verification. It does not authorize changing protected shared container placement
or rewriting user projects. A newly discovered broader requirement needs its own
explanation before implementation.

## Implementation and verification sequence

Start with the basic motor and symbol using existing drive persistence. Then
extend the existing coupling workflow for exact pitch-circle picking and Screw,
followed by belt/gear compatibility. Develop trajectory and cam mathematics in
isolated native tests before exposing their commands. Integrate Part generators
and actual threads through existing history/placement/calculation paths.

For each command, opening, reference entry and preview consume current authored
data. Changed OK commits once; unchanged OK and Cancel do not calculate geometry
or add Undo. Prepare reusable kinematic data once and invalidate it when its
actual inputs change. Preserve camera state, component ownership and exact
occurrence paths. Report measured complete interaction cost separately from
mathematical kernel timings.

Verify equations independently across repeated movement, both handedness/contact
sides, complete turns, limits, changed geometry, missing/replaced references,
save/reopen and Undo/Redo. Test actual View picking, independent inspection,
middle-button confirmation, Light/Dark themes and all five languages. Apply the
full relevant Sketcher manipulation matrix when reusing its trajectory editor.
Windows and Linux share the implementation; Linux execution remains a separate
host verification requirement.

## Preliminary motor and motion-program notes (2026-12-10)

The user explicitly described these as preliminary notes while testing Windows
2026121001. They are design inputs for a later iteration, not completed features
or a request to change the already signed release. Multiple orientation methods
are acceptable; the detailed interaction and execution model remain open.

- Motor Properties should use the existing shared reference-entry field, armed
  when opened, so the user can select the target in the View. Joint/motor marks
  must remain visible during this selection. The present dialog removes the
  motion controller and its marks, and offers only a driven-joint combo box.
  The current native definition contains one explicit drive per mechanism;
  independently configured drives for several robot axes need further design.
- Consider desired speed separately from maximum speed, acceleration and
  deceleration limits. Include jerk limits when smooth acceleration transitions
  are required. Rotational and translational coordinates need their own units.
  Unknown capabilities must remain unspecified, not silently become zero or
  an invented manufacturer rating.
- Consider continuous and peak torque (or linear force), the speed-dependent
  capability curve, permitted peak duration and duty cycle. Identify whether
  values describe the motor shaft or the driven output, including reduction
  ratio and efficiency where applicable. These are capabilities; required
  torque depends on inertia, gravity, friction and external loads. Current
  constant-speed playback does not perform that dynamic verification.
- A future Attach manipulation point to path command should reference an
  authored Point and exact native curve. Preserve reference/occurrence identity,
  selected direction and solution branch. Display tessellation must never
  define the path. Retain the last valid pose at an unreachable state.
- A motion-program window should sequence requested point poses and individual
  drives, with timing and waits. Candidate steps include point/path motion,
  axis motion, motor start/stop and wait. Coordinated axes share one trajectory
  time; incompatible simultaneous commands for the same degree of freedom need
  explicit handling. The program supplies path, orientation and timing; native
  kinematics solves joint positions and verifies drive limits. Time scaling can
  address feasible speed/acceleration limits, but cannot repair unreachable
  geometry or every load/singularity problem.
- Consider a later Find efficient motion between two points task/command. Its
  endpoints also need orientation conditions, collision geometry/clearance and
  drive constraints. Define the objective explicitly (for example execution
  time); shortest geometric distance is not generally minimum travel time.
  Preserve exact geometry and verify every proposed solution. Do not claim a
  global time optimum from a heuristic search. The user identified this as a
  deeper future task, not part of the current release.

### Orientation alternatives to investigate

A position path supplies three position coordinates, not a complete tool pose.
Use the manipulation point's attached frame to express tool orientation.
The same program step should be able to select among:

1. A fixed orientation in a specified reference frame.
2. Authored orientation keyframes with continuous rotation interpolation and
   explicit handling of intended complete turns.
3. A second guide path, paired with the position path, plus roll about the tool
   axis or another orientation reference. For paired points `P(s)` and `Q(s)`,
   the direction is `(Q(s)-P(s))/|Q(s)-P(s)|`. This determines two rotational
   freedoms; it leaves rotation about that direction unresolved. Correspondence
   between the two curves must be authored explicitly: equal raw curve
   parameters or independent nearest-point projection are not sufficient.

If a tangent-following option is offered, it likewise needs roll/up-reference
semantics. Coincident guide points, a parallel up-reference, inflections, closed
seams and reversals require defined behavior instead of arbitrary flips.
These are mathematical checks on the proposal, not acceptance evidence.

### Research and next verification boundary

PTC distinguishes prescribed position/velocity/acceleration profiles from
force-driven dynamic analysis: [servo motors](https://support.ptc.com/help/creo/creo_pma/r13/usascii/simulate/mech_des/motor_servo_top.html)
and [force motors](https://support.ptc.com/help/creo/creo_pma/r13/usascii/simulate/mech_des/motor_force_top.html).
Kollmorgen documents separate acceleration, deceleration and jerk controls in
[motion profiles](https://webhelp.kollmorgen.com/kas4.05/Content/3.UnderstandKAS/S-curve-Trapezoidal-Acceleration-Deceleration.htm)
and the load/inertia/transmission inputs needed for
[servo sizing](https://www.kollmorgen.com/sites/default/files/Sizing%20and%20Selecting%20Servos%20WP_Final_0.pdf).
These sources inform the proposal; their product-specific conventions are not
automatically ZIMA contracts.

Before extending persistence beyond the approved trajectory/contact scope,
agree the concrete per-drive capabilities/program data, internal conversion,
factory/start-template updates and protected-project copy checks. The View field
can reuse existing drive persistence. Future verification must cover actual
picking and independent inspection, Cancel/no-op OK, repeated selection,
source loss, nested ownership, Undo/Redo and save/reopen. Trajectory verification
must independently check positions, orientations, branch continuity, timing and
limits; torque claims additionally require validated dynamic equations and load
data. No application text changed in this documentation-only discussion.

## Appearance ideas discussed on 2026-12-09

The user approved carbon weave and raised teardrop/checker-plate bitmap surfaces.
They are now implemented in the development source, with finite Windows
[verification](../verification/20261209-industrial-textures.md). Both are visual
color maps, without generating relief geometry. The teardrop factory swatch
preserves the current target color and finish; carbon supplies a dark satin
weave. Their physical repeat sizes are editable in the existing millimetre
controls. This small appearance addition does not replace the ongoing
transmission work and is not included in the already published 2026120904.

Implementation review found that `SurfaceImage` currently stores RGB,
and both the View shader and CPU renderer multiply the sampled RGB by the base
color. Physical repeat sizes in millimetres already exist. A neutral white
background with grayscale detail retains the selected base color without
extending persistence. The loader prepares that RGB map by compositing the
factory PNG over white; the original factory alpha is retained. It only modulates
color; it does not produce
lighting-dependent relief. True alpha overlays or normal/height maps would be
separate implementation work, including matching View/render behavior and the
required conversion plan if persisted data changes. No such format extension
has been made or requested by this appearance discussion.
