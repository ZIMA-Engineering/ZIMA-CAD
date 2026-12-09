# Transmission reference authoring

Status: implementation plan following the V-pulley acceptance. The existing
RotationRatio/Screw equations and motor are implemented; the pitch-circle
authoring workflow described here is not yet implemented or verified.

## Existing boundaries

`MechanismDefinitionDialog` owns private definitions and commits through the
existing Assembly operation. `MechanismPartSources` supplies immutable current
Part sessions, including open unsaved sources and evaluated Family members.
`spatial_motion.cpp` resolves the grounded joint forest and the positive direction
of each generalized coordinate before preparing `TransmissionMechanism`.
Source-generation changes invalidate prepared movement. Preserve these paths.

The common View picker already exposes exact authored construction edges.
`MateReferenceKind` does not contain an Edge kind. A transmission must therefore
own a typed pitch-reference record containing the occurrence path, native owner
ID and semantic edge key. Do not extend or reinterpret the protected general
container-placement reference contract to accommodate this command.

Gear reference key: `centerline:from:gear:pitch-circle`. Its exact rational circle
and rotation axis come from the native gear frame. V-pulley groove circles use
`centerline:from:v-pulley:groove:N` and the authored pulley axis. Display samples
are neither radii nor mathematical circle definitions. Resolve the persisted
identity against current native parameters and its current Body/occurrence frame.

## Command lifecycle

Reuse the internal Properties window and shared reference cells: two independent
inputs, green active arrow, separate inspection eyes and ordinary OK/Cancel.
Use the common candidate cycle, filtering eligible authored pitch references;
click must confirm exactly the hovered occurrence/reference. Keep bearing/guide
selection explicit when more than one existing joint could own the coordinate.
Do not silently create bearings, move components or release construction mates.

Opening, changing the active input, inspection and parameter preview require no
material calculation. Cache resolved data only within the command and its actual
source generations. Unchanged OK and Cancel create no Undo record. Changed OK
commits one mechanism-definition change. Preview and definition confirmation
do not start playback or fit the camera.

Resolve the saved source references again during explicit motion preparation.
An unavailable source or incompatible edited pair must reject preparation while
retaining its definition and last valid displayed poses. A saved numerical ratio
must not conceal a failed source resolution. Movement continues to use prepared
equations without file access, material calculation or per-frame allocation.

## Geometry checks

Initially distinguish exact kinematic compatibility from full tooth-contact or
strength validation. Reuse the native gear parameters and existing equations in
`gear_pair.hpp`, [helical research](../HELICAL_GEAR_RESEARCH.md) and
[spur research](../SPUR_GEAR_RESEARCH.md). The reference circles of shifted gears
are not generally their working pitch circles: comparing their diameter sum
directly with the centre distance would reject valid shifted pairs.

For parallel external gears, check compatible normal module/pressure angle,
equal helix magnitude, opposite physical hands, parallel axes and positive axial
face overlap. For an internal pair, distinguish the ring and pinion and use the
difference of working radii. Existing internal generation is spur-only. Resolve
native tooth thickness/profile shift and operating angle; zero-backlash nominal
centre distance alone does not certify contact or absence of interference.
Reject unsupported tooth families explicitly rather than infer compatibility
from two circular outlines.

Compute the signed coordinate ratio after resolving both joint directions and
the rigid carrier: external parallel gearing reverses physical rotation;
internal gearing preserves it. Flipping either authored support must change the
coordinate sign consistently without changing physical motion. Use tooth counts
for gear ratios, retaining unwrapped angles and construction phase. Different
moving carriers require a carrier-relative equation; the current two-coordinate
constant-ratio record must not silently model a planetary differential.

For belts, use effective/datum diameters for V-belts and pitch diameters/tooth
counts for synchronous belts. Flat, V and toothed belts retain explicit types;
matching V profiles or synchronous pitch/tooth profiles must be checked when
native metadata exists. Open/crossed arrangement controls physical direction.
Unknown imported wheel geometry requires an explicit user-authored specification;
it must not be reported as a verified native gear/belt match. The initial
kinematics is a no-slip relation, not belt tension, strength or elastic slip.

## Persistence and acceptance

Add the transmission's typed reference/validation definition to Assembly native
data under the approved format scope. Preserve the existing explicit joint IDs,
coupling IDs and manually authored RotationRatio/Screw records. The version-56
Assembly payload needs an explicit conversion initializing the absent optional
definition; keep immutable released fixtures and the current Part converter.
Regenerate affected templates and native assets, then exercise actual New
Assembly, dependency loading, native readback and existing mechanism movement.

Test selection order, both axis directions, repeated instances, transformed
Bodies/Assemblies, source parameter edits, missing/replaced references, changed
Family members, source invalidation, Undo/Redo and save/reopen. Check independent
angular equations through several turns, reverse motion and limits. Compare
physical marker positions as well as coordinate signs. Verify incompatible
module/angle/hand/profile/axis/spacing cases with unchanged documents and poses.
Measure complete command opening, reference entry and movement separately from
pure algebra. Cover all five UI languages and report Linux execution separately.
