# Parametric gear implementation scope

Date: 2026-11-30. This continues [the numerical research](SPUR_GEAR_RESEARCH.md).

Status, 2026-12-01: the external spur stage is implemented and shipped in signed
Windows 2026113006. [Public acceptance](verification/20261201-windows-3006-public.md)
completed the release prerequisite for the approved helical stage below.

## Confirmed interaction

- Start the gear section in the owning Body's local XY plane. Use its Z direction
  for the ordinary circular Pattern; create no additional construction Axis.
- The cylindrical blank has two independent widths from XY, in positive and
  negative Z. Either side may be zero; total material width must be positive.
- The tooth-space cut reaches both actual blank ends. Width changes update the
  blank and cut together. The transverse section remains at XY.
- Use the existing parameter/Relation infrastructure for gear inputs. Module,
  integer tooth count, pressure angle, shift and cutter parameters determine the
  section. Do not expose editable tooth control points or independent driving
  tooth-profile dimensions that can invalidate conjugate geometry.
- Only the two width dimensions are directly editable in the View. Diameter,
  pressure-angle and other derived annotations are read-only and available to
  Drawing Show/Erase. Include reference, base, tip and root diameters; do not
  assign one circular fillet radius to a generally trochoidal root.
- Tooth pitch is `pi*m`, reference diameter is `m*z`. No general curve-length
  dimension feature is required by this scope.
- Do not create a center-distance annotation or a dedicated gear-axis object.
  Center distance remains an input to pair calculation and validation.
- Offer the reference/pitch circle independently in Drawing Show/Erase as an
  axis with centerline styling. Its diameter dimension is a separate annotation.
- Creation and ordinary inspection preview the resulting tooth outline and
  width, without the blank circle or the cutter's exterior closing profile.
  Derive this wire from the same native root/flank curves without a solid cut.
- GUI testing is permitted again. The earlier no-window request is superseded.
- The reference-circle point on the first tooth flank lies on positive X in the
  existing XZ plane by default. Derive this phase from the actual tooth thickness,
  not from an uncorrected tooth-center assumption. Ordinary angular placement
  correction remains available for Assembly alignment. This is a reference-circle
  datum, not a claim that every corrected pair contacts at that point.

## Approved native scope

The user explicitly approved this scope on 2026-11-30, including the following
helical stage, start/factory verification and protected production-project checks
on recoverable copies only. Do not ask for the same approval again.

Reuse the existing mechanics compound lifecycle, exemplified by MechSpline:
one owning definition with ordinary authored children, private previews,
rollback, parameter publication and a single Undo transaction. For a gear the
children are the cylindrical blank, one tooth-space Feature and circular Pattern.
Preserve their editable history and source identities through regeneration.

The new native definition must persist gear parameters, generating-cutter
parameters, both widths, stable child bindings, generated native section curves,
retained root/flank branches and derived annotation identities within `.prtz`.
No required external geometry or sidecar. Reserve the agreed design scope for
the following helical stage: normal module/pressure angle, helix angle and hand,
with straight teeth represented by zero helix angle. Implement and verify the
spur stage first; do not publish unfinished helical behavior.

Reuse shared placement without changing its solver or interaction contract.
Use the Body's local default frame as requested; a new standalone Axis is not
needed. Use shared dialogs and five-language catalogs. The precise serialization
layout/version must be selected after tracing all affected document contracts.

## Verification before product completion

1. Retained root generation, undercut and profile error with independent checks.
2. One space, complete gear and pair contact/collision; nominal and changed
   tooth count/center distance, both loaded flank directions and nonzero backlash.
3. Positive-only, negative-only and two-sided widths, repeated width edits,
   generated-cut end alignment, stable history and reference identities.
4. Actual creation/editing GUI, previews and picking, read-only derived
   dimensions, both editable widths, unchanged/changed OK, Cancel, failed
   confirmation, Undo/Redo, save/reopen, Parameters/Relations and Drawing
   Show/Erase including vector export.
5. Regenerate affected native start templates and factory assets using the
   changed implementation. Verify new-document active context and commands in
   the GUI. Inventory affected assets before conversion; preserve custom data.
6. Include the protected ZE0176-TOYOTA-G92K1X project only through verified
   recoverable copies for document/operation checks. Do not convert or overwrite
   originals without a separate explicit request.

After the spur gates pass, build the local development executable for user
inspection, commit and push, then publish the verified signed Windows release.
Only afterward continue the same process for helical gears.
Do not describe the research experiment or a STEP preview as the finished
parametric CAD command. Report actual completion and remaining gates separately.
