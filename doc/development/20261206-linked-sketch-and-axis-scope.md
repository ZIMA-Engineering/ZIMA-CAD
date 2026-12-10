# Linked Sketch input and referenced Revolution axes

Status: approved interaction and native format changes for the current work.
The user explicitly authorized necessary Part/Assembly version changes and the
verified Windows GitHub package on 2026-12-06. This record defines the remaining
implementation and verification; it is not a claim that the UI is complete.

## Sketch identity and geometry

A linked profile identifies its exact source document, native file and Sketch.
An Assembly-context selection also retains source/dependent occurrence paths and
the owning context identity for dependency validation and inspection. The target
owns a distinct native Sketch identity and frame. Its local geometric definition
is retained inside the target native document, so opening the target alone does
not require an Assembly rebuild or an external cache directory.

Transfer the source's authored local coordinates, exact curves, semantic point
identities and supported constraints into the target frame. XY to XZ is a rigid
frame mapping, not a projection onto a plane in world space. Keep the existing
placement FRONT, rotation and plane controls. Source placement must not silently
replace the target placement. Native source data, including an open unsaved
document, remains authoritative for an explicit linked refresh.

The selected source is read-only. Source loss retains the last valid target frame
and profile for display/repair, marks the link unresolved and prevents a new
material calculation from incomplete inputs. Reject self-reference, forward local
history dependencies and direct/indirect document dependency cycles. A Part may
not depend on an owning Assembly merely because a Sketch is visible there.

## Pending editor lifecycle

- Empty input plus Sketch uses the existing owned-Sketch workflow.
- View entry accepts either an eligible support plane or a whole eligible Sketch.
  Reuse the shared reference cell, indicator and independent eye.
- A linked selection shows its source and a removable assignment. Clearing the
  assignment never deletes the source Sketch.
- Sketch on a linked input opens the agreed internal OK/Cancel confirmation to
  take an independent editable copy. Cancel retains the link. OK creates the
  private native draft, preserving local geometry, and enters Sketcher.
- Cancelling the owning feature restores the original link and definition.
  Feature OK commits once. Unchanged OK and reference inspection do not calculate
  material or create history. No permanent linked/copy mode switch is added.

The native `detached_profile_copy` foundation reuses ordinary external-reference
retirement, retaining projected native curves and stable local identities. It
does not solve constraints, tessellate geometry or change the source. Native
Part storage, explicit refresh, dependency-cycle validation, open-source authority
and the Part/Assembly feature dialogs are implemented in the working tree.
The target profile stays `ProfileSource::Internal`: the binding owns source
read-only semantics, while ordinary owned-Sketch placement remains authoritative.

Native verification in `build/verification/linked-sketch-gates-v6.log` passes the
transfer, linked-profile, actual GUI and existing feature-parameter gates
(19.42 s total).
Transfer covers 174 cases, including exact primitive/spline preservation across
all nine plane mappings, 324 dimension edits, 432 moving drags and 162 native
reopen/Undo/Redo cases. The linked-profile gate covers local dependency chains,
unsaved open sources, standalone native persistence, missing/suppressed source
retention, repair and cycle rejection. An additional 432 Arc dimension cases
cover all three target planes, both sides, nine dimension kinds, both selection
orders, driving/reference and locked/unlocked states. They include 648 value
edits and 3,888 moving drags with independent geometric equations and rejection
checks. These additional cases use Sketch JSON; native reopen is covered by the
original 162 document cases, not by every added matrix row.

`linked-sketch-gates-v7.log` passes native binding/copy identity (0.21 s), actual
GUI binding/detach (33.57 s) and the existing Loft workflow (33.32 s). The GUI
fixture covers Part and Assembly targets in flat and nested contexts, target
plane/offset/placement edits, reference inspection, internal detach confirmation,
owner Cancel restoration, native save and Undo/Redo. The detached Circle is
edited three times through its displayed radius dimension and its center is
dragged repeatedly with Undo/Redo. Unchanged OK preserves the native definition
and revision without material evaluation. Document copy remaps local dependency
identities and preserves foreign native source identities. Sources remain
unchanged. The Loft gate exposed a stale reference-cell column assumption;
General Surface now uses the shared active-field helper and the fixture clicks
the actual reference field.

Remaining applicable coverage includes additional copied Circle/Ellipse/BSpline
edit variants, projected-profile detach and source update in the GUI. Local
source GUI input and profiles owned inside General Surface/Loft now pass the
six-context fixture described below. New prompts pass five-language checks.

## Referenced Revolution axes

After Sketch input, each side/branch set to Revolution gets an optional Axis row
immediately below Type. Empty uses the existing Sketch axis; assigned uses the
selected exact reference; clear restores the Sketch-axis path. Reuse shared
reference-entry controls and independent inspection, with no mode selector.

Accept a native Axis, a straight supporting edge, or the exact axis of a circular
arc, circle or cylinder. Circular support supplies its center and oriented plane
normal, not the midpoint on an arc or a fitted tessellation. Keep each side's
authored assignment independent; symmetric settings consume the established
effective-side behavior. Preserve angle direction, selected side, Up To limits,
preview and last valid data after reference loss.

The exact 3D support classifier passes 288 circular-curve cases spanning radius,
sweep, orientation, translation and traversal direction. Independent center,
normal and radial equations pass; elliptical, nonplanar and noncircular rational
curves are rejected. The classifier reuses homogeneous-polynomial certification,
never display samples. This is a mathematical gate, not an end-to-end speed claim.

Per-side native axis references, feature-local retained frames, shared reference
visitation, exact request/preview preparation and the shared UI Axis row pass
24 native frame cases, eight exact-volume cases and 12 actual View cases
(local/flat/nested, native Axis/circle, both sides). The GUI matrix includes
inspection, clear, Cancel, OK, save/reopen, Undo/Redo and unchanged OK. Entry and
Cancel have zero material calculations; unchanged OK also has no transaction.
The five-language/two-theme control matrix and existing Feature UI suite pass.
Evidence: `referenced-axis-gates-v1.log` and `referenced-axis-gates-v3.log`.
Twelve additional straight-edge/cylindrical/native-Axis source cases pass both
flip states and colliding semantic identities in distinct occurrences. Signed
axis assertions pass. Evidence: `linked-owned-gates-v1.log` (22.18 s total).

Linked source relocation passes Part/Assembly Undo/Redo states. Surface/Loft
owned profiles now use the same definition visitor for dependency validation,
refresh, relocation and transaction context. Their 12 native cases and six
actual GUI contexts pass: Surface/Loft, local/flat/nested sources, child Cancel,
child OK followed by owner Cancel, committed source profile, native persistence
and Undo/Redo. Entry and cancellation do no material calculation and sources
remain unchanged. This extends the owned-profile field itself without changing
the common placement solver or inheritance contract. The dependent translation,
external placement, linked-Sketch, owned-profile, Loft and General Surface gates
all pass (`linked-owned-dependent-gates-v1.log`, 131.92 s).

## Native conversion and release gates

Keep current extensions and a single current native implementation. Version the
changed Part and Assembly payloads together with their containers; do not add
legacy runtime branches. Use the existing verified factory inventory/backup,
rewrite with the changed implementation, regenerate affected authored models,
and verify native data, references and geometry. Regenerate start templates and
check new-document activation/commands in the GUI. Protect independent user
projects, including the original Toyota files. Part container/payload versions
are now 58/81 and Assembly versions are 40/52. The product readers accept only
these current contracts. Drawing remains 22/14; embedded Part/Assembly snapshots
must be converted. The offline factory tool has completed staged conversion.
The SHA-256 inventory initially covered 1,702 native assets (1,546 Parts,
142 Drawings, two Assemblies, ten Symbols, one Frame and one Title block).
Review of New Document dependencies added three Part-based `.toolz` assets,
including both Tool start templates. The v2 inventory therefore contains 1,705
assets, with separate verified backups for the three additions. All current bytes
have verified recoverable backups; content-identical renamed stock documents
reuse the existing backup without another copy. All 1,705 final v2 conversions
pass native readback and are installed with original/staged/backup hash guards.
The 137 reference Drawings pass regeneration and native
Save As/reopen with 783 Drawing dimensions and 30 model dimensions, preserving
their identities and source hashes. The complete v4 staged New Document GUI
checks pass for metric/inch templates in all five languages, including the five
blank Drawing templates, native frame/title-block Families, first editable
context and command availability (111.99 s).
Twenty-three additional
repository fixtures/examples pass conversion in
`linked-format-repository-assets-v10`. One Twisted Sheet fixture has an explicit
joining-face owner/key repair with exact frame/material comparison and verified
backup. Cold workspace regeneration exposed an incorrect endpoint reassignment
in the first repair candidate. The accepted candidate retains the original
endpoint through the shared unchanged-edge alias helper and passes cold
regeneration (`linked-format-twist-repair-v3/proof.json`). Compact regeneration
then exposed obsolete joining-face metadata from a direct additive batch.
Demanded input boundaries now publish their real combined material, and full
and compact sheet packets retain the same exact unchanged-edge endpoint aliases.
The initial complete Twisted Sheet suite passed in 33.01 s, including chain,
both-side attachment, unfolding/folding and persistence. Installed-template
verification exposed excessive independent-tool recalculation in common-parent
branches. A subsequent cache/block fix passes common-parent reuse and cold-result
equivalence (29.17 s), but the profile-side Twisted Sheet fixture then rejects
its joining-face orientation. Shared coplanar Add unification and the existing
unchanged-edge endpoint alias helper now also run during direct-batch
publication. The v4 isolated fixture passes both selectable endpoints and native
persistence again (2.36 s process duration). All 14 wider native gates pass in
`required-boundary-tool-reuse-gates-v4.log` (128.09 s), including common-parent
warm/cold equivalence, the complete Twisted Sheet suite, Bend attachments,
separated/touching/overlapping branches and axis transport.

## Transferred-profile editing regression, 2026-12-07

`linked-transfer-diagnostics-v2.log` passes 186 base/projected cases (360 dimension
edits, 468 moving drags and 174 native reopen/Undo/Redo cases), 432 Arc cases
(648 edits, 3,888 moving drags), and 672 Circle/Ellipse/cubic-Spline cases
(1,008 edits, 4,176 moving drags and 504 native roundtrips). These are finite
matrices of target planes, signs, selection order and driving/reference/lock
states; not a claim of exhaustive Sketcher coverage.

The expanded matrix exposed a native coordinate-dimension defect: moving an
ellipse centre did not carry its native axis points, so curve validation rejected
the edit. Coordinate solving now reuses the established native point translation
closure and directional H/V incidence. Exact curve equations, fixed-point
rejection and unchanged external sources remain required. The full native
Sketcher contract passes in 59.51 s and the coordinate-frame matrix in 0.22 s.
Actual GUI coordinate editing/dragging now passes for Line, Circle, Arc, Ellipse
and elliptical-arc centres: three value edits and three moving drags per case,
with independent equations, Undo/Redo and final OK/native save/reopen (78.34 s).
The checker observes the private Sketch draft during Properties and only reads
the saved model after OK. This finite GUI matrix is axis-aligned XY; the native
transfer matrices cover the additional planes/orientations listed above.
Linked-profile GUI checks also pass in all four Part/Assembly flat/nested
contexts (39.24 s), including two unsaved source-radius edits and source
Undo/Redo without tab-switch regeneration. Evidence is
`linked-format-current-gui-gates-v2.log`. The command dimension gate passes with
installed current templates (2.42 s), as do CAM documents (0.14 s) and CAM Body
GUI checks (15.17 s). The rebuilt five-language translation contract passes
(20.56 s); the earlier stale test executable's format rejection is superseded.

Test local/cross-Part and flat/nested/repeated occurrences, different target
planes, source edits/loss/replacement, dependency cycles, detach/Cancel/OK,
Undo/Redo, save/reopen, both Revolution sides and exact axis equations. Review
all UI text in cs/en/de/fr/ru. Measure the complete input/Cancel/unchanged-OK
operations and confirm no material work. Windows verification does not imply
Linux runtime verification.
