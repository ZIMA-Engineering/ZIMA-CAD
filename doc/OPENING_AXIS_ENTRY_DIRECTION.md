# Initial Opening direction with an axis and entry face

## Reproduction and cause

The last Opening (`01a162f9d3f97923ba706bf86e145a24`) in the user's
`Projects/POKUS.prtz` enters at Z = -50. Its axis reference points along +Z,
as does the preceding Opening's axis at the opposite entry face, Z = 100.
Both saved placements rotate local +Y into world +Z. The referenced Opening's
Forward direction is local -Y, so both bores point along world -Z. That enters
the upper face and leaves the lower face. The lower entry face correctly
retains its outward normal -Z; its identity and normal are not the defect.

The investigation uses private copies under `build/partial-drill-investigation`.
The captured source SHA-256 is
`bcb42308e0e0ee7b196078921caae8e44bebeadd54a0b5ceb9b0c86fc9d3f375`.
No user-authored document is rewritten by this change.

## Narrow authoring policy

A newly picked axis aligns the Opening immediately, including when a
cylindrical face is explicitly switched to Axis. A standalone Opening drills
along local Z, so its draft assigns the driving axis to TOP. An entry face
uses the standard FRONT work plane and the bore follows local -Y. Picking a
cylindrical surface as a surface retains radial placement.

Automatic side selection waits until an axis and a planar entry reference are
available. It uses their resolved placement and the entry surface's
oriented material normal to suggest Forward or Reverse so the bore enters
the material. The existing direction parameter remains authoritative.

This initialization happens once. An explicit direction choice, settings pasted
from another Opening, and an existing Opening opened for editing retain their
authored direction. Whole-Origin entry and placement without an axis retain
their established behavior. An axis alone cannot define a material-entry side.

The common placement solver, definitions of FRONT and TOP, offsets, flips,
Origin axes, calculation directions and native format are unchanged. No historical model
is silently reinterpreted on regeneration. An existing outward Opening can
be corrected with its existing Reverse control.

The helper reads already calculated reference geometry. It does not call OCCT,
publish a base scene, create history or create an Undo transaction. The existing
preview and explicit OK calculation consume the chosen direction together.

## Verification

`zima_cpp_opening_axis_direction_ui_contract` exercises real reference-field
and View mouse picking at both cylinder ends, in axis/face and face/axis order.
It checks the inward preview ray, explicit reverse/restore, both axis flip
states, exact independently calculated bore/chamfer volume, unchanged document
during entry, creation, unchanged OK, Cancel, Undo/Redo and native save/reopen.
It also checks that an explicit direction entered before the references wins.
The original four mouse cases and eight axis-flip subcases are recorded in
`build/pre-release-opening-axis-recheck.log` (39.06 s).

On copies of ITEM 0.0.026.04 and 0.0.370.05 the local geometry check covered
all six bores, both actual material end faces, both pick orders and both axis
sources (48 placements). It checked the axis line and station within 1e-6 mm
and five successive side states per placement. The check matched face
identities against the final body to exclude coincident construction faces of
the zero-length extrusion side. Four representative cuts were recalculated,
saved and loaded.

On ITEM 0.0.026.34, a fresh calculation could produce a cut and still mark
the Opening red. The compact input boundary recorded a request for the
profile axis but retained only the generated endpoints when those were
requested. The final body still contained the axis. The compact boundary
now retains the exact requested profile axis from the operation prefix.
Tree diagnostics and regeneration still reject missing input references.
The check covered both bores, both ends and both axis sources. Each of the
eight cases recovered a placement marked invalid, passed Tree validation,
and retained its references after native save and reopen. An existing part
with incomplete cached input may need an explicit Regenerate.

The first probe incorrectly retained a Tree item pointer across a Tree rebuild;
the verification now reacquires the row for each edit, as the ordinary GUI does.
This correction is confined to the verification code.

The user case additionally verifies that changing only the last Opening's
direction in a private copy changes the previously empty outward cut into an
inward cut. Existing opposite-end and whole-Origin contracts remain separate
regression checks. Linux execution remains unverified on this Windows host.

Localization review: no new or changed user-visible strings. The existing
localized Forward/Reverse controls are reused.
