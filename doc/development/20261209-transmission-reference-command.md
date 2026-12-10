# Transmission reference authoring

Status: integration plan following the V-pulley acceptance. The existing
RotationRatio/Screw equations and motor are implemented. The standalone
parallel-gear pitch calculation below is implemented and natively verified;
the pitch-circle authoring workflow is not yet implemented or verified.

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

## Independent pitch equations verified on Windows

The new header-only `zima_cpp_transmission_pitch_geometry_tests` target checks
the proposed tooth-thickness calculation against points on the existing exact
analytic generated flanks. It does not sample the display mesh or fitted cubics.
It adds verification only: no production algorithm, native format or UI changes.

For a normal-system gear, define `an`, `beta`, `mn`, `z`, normal shift `x` and
positive normal reference-circle thickness reduction `b`. All angles below are
radians, lengths millimetres, and `inv(a) = tan(a) - a`:

```text
r = mn*z/(2*cos(beta))
at = atan(tan(an)/cos(beta))
aR = acos(r*cos(at)/R)
external s(R) = R*[pi/z + 4*x*tan(an)/z
                  + 2*(inv(at)-inv(aR)) - b/(r*cos(beta))]
internal s(R) = R*[pi/z - 4*x*tan(an)/z
                  - 2*(inv(at)-inv(aR)) - b/(r*cos(beta))]
```

The internal generator currently supports `beta = 0` only. Internal shift widens
the tooth space, while external shift widens the tooth; thickness reduction
reduces material in both cases. Evaluate these equations only on a valid retained
involute. Real `acos` arguments alone do not establish that the generated flank
contains the requested radius.

For an external pair use `Z = z1+z2`; for an internal pair put the ring first and
use `Z = z_ring-z_pinion`. At centre distance `a`, working radii are `a*zi/Z`
and working circular pitch is `2*pi*a/Z`. The transverse backlash from separate
tooth arcs is `j = pitch-s1-s2`. Independently, the existing `fixed_center_pair`
returns the nominal zero-backlash first shift `x_required`:

```text
external j = +4*a*tan(an)/Z*(x_required-x1) + 2*a/(mn*Z)*(b1+b2)
internal j = -4*a*tan(an)/Z*(x_required-x1) + 2*a/(mn*Z)*(b1+b2)
```

The opposite internal sign is essential. The equations retain negative backlash
as a diagnostic of overlapping tooth thickness; they do not clamp it to zero.
The independent rounded example from
[KHK, Calculation of Gear Dimensions, table 4.7](https://khkgears.net/new/gear_knowledge/gear_technical_reference/calculation_gear_dimensions.html)
also passes: module 3, 16/24 teeth and centre distance 13.1683 give a ring shift
of 0.5000162539366683 and working angle 31.09385364570456 degrees, consistent with
the published rounded 0.5 and 31.0937. This checks pitch algebra, not the validity
of manufacturing that small ring with the current default cutter.

Windows Release verification on 2026-12-09 passed 108 external profiles, 36
internal profiles and 144 working-pair closure cases, with 576 comparisons and
maximum absolute discrepancy `8.526512829121202e-14 mm`. The matrix covers modules
0.5/2/7, positive/negative/zero shifts, both external helix hands, spur/internal
gears, different tooth counts, zero/positive thickness reductions and changed
centre distances. Three retained involute points per generated profile are
checked independently through their actual polar tooth-space boundaries.

An initial experimental rounded 20-tooth cutter was rejected because its corner
intersects the opposite flank. That rejection remains an explicit negative test;
the 36 valid ring fixtures use the established 30-tooth cutter. No failed profile
is counted as a valid thickness comparison.

The CMake target built successfully and CTest passed in 0.13 s total (0.09 s test).
These are finite algebra/geometry test timings, not application latency or a
speedup claim. Evidence: `build/verification/transmission-pitch-tests-1209-build.log`
and `build/verification/transmission-pitch-tests-1209.log`. The earlier standalone
probe is retained separately under `build/verification/transmission-pitch-research-1209*`.
Localization review found no product-visible strings; the five-language source
and catalogue validator passed with 5,568 source calls and 6,035 keys (evidence:
`build/verification/transmission-pitch-localization-1209.json`). Linux execution, complete
contact/interference, joint sign/carrier checks, persistence and the actual
reference-entry command remain unverified and pending implementation.

## Parallel-pair preparation added on 2026-12-10

`gear_pair_pitch.hpp::parallel_pair_pitch` now consumes both immutable native
gear parameter sets and the centre distance. It reuses `fixed_center_pair`
without changing that existing function or any modeling/placement behavior.
It returns working radii, working pressure angle, transverse backlash and the
signed second/first rate about the same positive spatial axis. Internal-ring
selection order is normalized for the calculation and restored for the returned
radii/rate. The caller still owns exact occurrence/Body frames, bearing directions,
shared-carrier validation and the continuous construction phase.

Typed diagnostics distinguish unsupported tooth families, invalid inputs,
incompatible normal module/pressure angle/helix, invalid ring/pinion ordering,
invalid centre distance and numerical range failure. Failure returns no partial
usable-looking radii or ratio. Success means that the pitch algebra was evaluated,
not that the complete wheels mesh: retained flank intervals, root/tip clearance,
continuous contact and axial mounting are intentionally not certified by this
helper. Negative backlash remains a negative value for the later compatibility
check; the calculation does not silently alter shifts or tooth thickness.

Module and pressure angle must match exactly as authored nominal values; external
helix angles must be exact opposites and the current internal mode must be spur.
This compares native parameter declarations, not measurements from a tessellated
circle. A measured/imported specification needs its own explicit authoring
decision rather than rounding two different declarations into an assumed match.
Neither source parameter set is modified. No file format, library asset, start
template, UI string or application binary changed in this step.

The rebuilt CMake target passed the prior analytic-flank checks plus both pair
selection orders, independent working radii/backlash/rate checks, source
immutability and 44 input/diagnostic cases. Total: 1,872 comparisons, maximum
absolute discrepancy `8.526512829121202e-14` (millimetres for length comparisons).
The validation cases include nonfinite inputs, unsupported families, nominal
module mismatch by one representable step, helix/pressure mismatches, two rings,
a pinion no smaller than its ring, the base-radius distance boundary and numeric
overflow. CTest passed in 0.17 s total (0.12 s test); this is not an end-to-end
command measurement. Evidence: `build/verification/transmission-pitch-1210-build.log`
and `build/verification/transmission-pitch-1210-tests.log`. Linux execution and
the integration gates listed above remain pending.
The source/catalog validation passed in all five languages with 5,568 source
calls and 6,035 keys (`build/verification/transmission-pitch-1210-localization.json`).

The user explicitly approved deleting only the two obsolete factory `config`
copies and `.git/objects/pack/tmp_pack_M5UMiw` on 2026-12-10. The execution policy
still rejected the directory-removal command before it ran, without a specific
reason. No approved target was deleted by that attempt. Manual cleanup was
requested. A later filesystem check confirmed both obsolete `config` copies
absent and approximately 3.9 GB free. The Git temporary pack still exists.
The user subsequently authorized further cleanup of obsolete ZC working outputs
if necessary; protected projects, private libraries and recovery/release evidence
remain outside that cleanup. Development has resumed.

## Native pitch-reference resolution added on 2026-12-10

`resolve_native_pitch_circle` now reads the authored gear pitch circle or one
explicit V-pulley groove from the current Part definition. It reuses the existing
exact rational-circle presentation generator and `place_body_mesh` transform;
no equations or contracts in shared container placement changed. Circle centres
and frames come from the exact authored curve and axis, never display samples.
The result retains feature, Body and semantic identity plus native parameters
and axial extents. It is an authored datum, not a certificate of valid material
or contact. Gear material remains the existing generated compound.

The pulley generator can prepare one specified groove while its default call
still presents all grooves. A removed or malformed groove key is rejected;
there is no nearest-groove substitution. The resolver rejects inactive history,
suppression, missing placements and unsupported derived/scaled/linked Bodies.
Visibility alone does not remove a reference. Preparation performs no file I/O,
material calculation, document edit or Undo transaction.

`resolve_occurrence_pitch_circle` additionally checks the full selected identity
against an immediate native Part occurrence, verifies its source document and
construction placement, and transforms the exact datum into Assembly coordinates.
Repeated occurrences retain separate paths while sharing the authoritative Part.
Nested sources are explicitly unsupported by this initial helper: it must never
truncate a nested path and use the outer occurrence as though it were that Part.
Mirrored occurrences and Assembly-owned material results also require separate
source-resolution work. The command still owns source-generation invalidation.
Neither helper is connected to the transmission dialog or playback yet.

Windows Release verification passed four native gear fixtures (external spur,
both helical hands and internal spur), 36 pulley selections across all four
profiles and groove counts 1/3/1000, transformed feature/Body frames, multiple
Bodies, repeated Assembly occurrences, source mismatch, hidden/suppressed/missing
sources, malformed paths/keys, changed diameter, Undo/Redo and native readback.
Successful resolutions assert unchanged serialized documents and zero added
body calculations. The selective pulley packet is compared with the full
presentation, including exact curves, identities and display points for the
1/3-groove fixtures; 1000-groove tests assert that only the selected circle is
prepared. The new native target passed in 0.24 s; these are finite native tests,
not complete UI timing or an exhaustive compatibility claim.

The same run passed the 216 nominal pulley geometry cases, existing 1,872 pitch
comparisons and 32 material pulley cases with downstream cuts, Family variants,
Drawing references and v9 conversion. All four CTest targets passed in 15.33 s.
Evidence: `build/verification/native-pitch-circle-1210-build.log`,
`native-pitch-circle-1210-tests.log` and `native-pitch-circle-1210-details.log` in
the same directory. The five-language catalogue/source check passed (6,035 keys,
5,568 calls); this step adds no user-visible strings. No native format, template,
factory asset or application binary changed. Actual mouse selection, full
transmission command/motion integration and Linux execution remain pending.
