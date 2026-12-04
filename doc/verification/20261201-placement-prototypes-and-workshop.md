# Placement, directory prototypes and workshop deduction work

## Approved scope and protected data

The user explicitly requested a shared, associative segment-midpoint attachment
on 2026-12-01. It uses the existing owner, semantic key and occurrence path;
there is no new placement field or alternative placement solver.

The user separately approved persisted workshop calculation mode and 90-degree
deduction, plus the parameters needed for the planned additional gear families.
That approval preserves native extensions and requires start-template, affected
factory-asset, regeneration, reopening and Undo/Redo verification. It does not
authorize replacing the protected production-project originals.

Before changing the bending record, the protected ZE0176 project was copied to
a private local backup. All 172 files matched their source SHA-256 digests;
the native inventory is seven Parts, one Assembly and two Drawings. The private
manifest is retained under `build/verification/production-format-backup.json`.
Production verification must operate on copies. No original has been converted.

## Mirror and Plane Properties

The supplied Mirror file calculated successfully with its saved packets and
with an empty calculation cache. Tree validation incorrectly omitted a valid
native Plane from the cached reference availability set. Diagnostics now use
the native datum definitions, retaining suppression, history ordering and
occurrence identity checks.

Compact saved boundary packets are not necessarily complete rollback solids.
The supplied pre-Plane packet contained only two Hole fragments (312 triangle
indices). Materializing the actual input gives 2,952 indices. The fix requires
the native solid to be available before treating a material boundary as complete.

The hidden Windows GUI check on an isolated copy passed: Plane Properties shows
the complete 2,952-index input; Cancel restores the 2,988-index final scene;
reopening the warm boundary and unchanged OK do not calculate another solid.
The test waits for deferred dialog destruction before checking restoration.

## Associative midpoint

The key encodes the original semantic edge key, not its displayed tessellation.
Only finite, nondegenerate authored straight segments are admitted. The endpoint
average is independent of parameter weights and direction. Ambiguous supports
with the same key are rejected even when their centers happen to agree.

Native tests cover Sketch and solid sources, Point, Extrusion and Mirror dependents,
Body transforms, repeated translations/rotations and length changes, reference loss and repair,
save/reopen, Undo/Redo, misleading display points and occurrence identity.
The hidden GUI test confirms actual mouse cycling and selection for a solid edge
and a Sketch segment, saved identity, reopening, unchanged OK and Cancel. A
midpoint coincident with the pending origin is confirmed before origin dragging.
Midpoints are offered during shared placement entry, not ordinary selection.
The direct Mirror GUI case also passes shared reference entry, actual mouse
cycling/clicking, exact midpoint placement without solid calculation, OK,
Undo/Redo and saved reopening. The ten-case native matrix includes Mirror plane
incidence and retained orientation after repeated source edits. Plane incidence
is checked geometrically; an arbitrary point on the plane need not equal its
container origin.

## Directory prototypes and metadata templates

The FileManager uses independent `DirectoryPrototypes` and `MetadataPrototypes`
paths. Directory creation stages a complete copy before publishing a new folder;
it rejects collisions, source recursion and symbolic links. Copied directory
metadata receives new directory IDs. Existing native files are copied unchanged.

Metadata loading modifies the Properties draft. Parameter definitions merge by
ID, retain existing order and per-file values, and append missing definitions.
Cancel leaves the directory unchanged. The focused UI contract passed prototype
creation, file-byte equality, identity renewal, collision/self-copy rejection,
draft loading, Cancel, merge confirmation and five-language template labels.
The broader FileManager suite also passed source detection, overview, parameters,
independent tabs and localized theme changes.

## Openable command examples

Eight native Parts accompany localized HTML under
`www/0300-documentation/work-examples/02-COMMANDS`. They demonstrate one-sided,
symmetric and two-sided extrusion; constant and variable fillets; unequal
chamfer; a curved Sweep; and a three-section Blend. They retain editable history.

All eight pass native solid validity, positive volume, saved and cold reopening,
an actual parameter edit, regeneration and Undo/Redo. Previews are rendered by
the CAD viewer without showing a window. The existing fan remains in `01-FAN`.
The FileManager GUI test opened all ten examples and checked both example guides
in all five languages.
The public/runtime website manifest includes all eight new models and preview
images. Website validation passed 826 HTML pages, 17,606 local references,
five-language coverage and exact runtime/public file inventory.

## Direct workshop deduction

The embedded bending-tool snapshot now stores `allowance_method` and
`deduction90_mm`. Catalogue version 2 requires both fields. K-factor mode keeps
its established radius and K checks. Deduction mode keeps the shop value when
the modeled radius changes and accepts only its calibrated 90-degree angle.

For positive deduction BD90 and outer leg dimensions A and B:

`L = A + B - BD90`, `BA = 2(Ri + t) - BD90`.

The computational development radius is `BA / (pi/2)`; it is not asserted to be
a measured neutral layer. Nonpositive developed lengths are rejected. The
definition of outside dimensions follows the virtual sharp intersection,
consistent with [the manufacturer's explanation of bend deduction](https://blogs.solidworks.com/products/solidworks/understanding-bend-allowance-options-in-solidworks/).
The supplied workshop table remains the source of the numeric calibration.
Its unclear tenth row stays excluded.

Tool-label-only edits can reuse calculated geometry. Changing the deduction or
switching its mode invalidates that reuse. Model-definition strings and native
tool snapshots are authoritative; no external catalogue is required to reopen
a Part.

Windows native verification passed all 32 workshop rows at modeled Ri/t ratios
1, 2 and 4, using actual BRep Bend/Unbend lengths, cold native reopening and
Undo/Redo. Line Bend passed both fixed sides and repeated Ri values 2, 4, 8, 2 mm
at t=2 mm, changed deduction, invalid-angle and impossible-length rejection.
Its maximum independently recovered developed-length error was 0.000215508 mm
against a 0.001 mm test budget; the existing deformation setting remains 0.05 mm.
Creation Undo intentionally retains reserved dimension identifiers; the test
checks that documented identity contract as well as restored model definitions.

The offscreen GUI suite passed catalogue editing in five languages and both
themes. Bend and Line Bend retain the deduction during repeated radius edits,
disable inactive K controls, restore them in manual mode, and behave the same
when reopening an existing selection. These interactions calculate no solids.

All six start templates were rewritten and reopened with the current serializer.
They were byte-identical because none contains an affected tool or gear snapshot.
The actual offscreen New-document GUI created a Part and Assembly, verified the
first active Part Body and normal command availability, and saved/reopened them.
The relation-template and View dimension-picker contract passed.

The protected production project was backed up (172 files) and SHA-256 verified.
All seven Parts, one Assembly and two Drawings were checked on separate copies.
They fail the preexisting native version gate: Part INI version 50, Assembly 37,
Drawing 21, versus the already committed readers' 57/39/22. No geometry check was
therefore possible for that old project. Original and backup hashes were checked
again and remain unchanged. No version-number substitution or silent conversion
was performed. This is a material verification gap, not a passed production test.

All 15 mandatory sheet-branch gates passed on Windows. The 13 native gates took
1,891.66 s combined, including the boundary/skeleton matrix (1,739.62 s).
The two hidden GUI gates and their required fixtures took another 93.15 s.
Release and Linux execution are not yet claimed by this record. Additional gear
families remain separate implementation and verification work; see the
[internal-gear research](../INTERNAL_GEAR_RESEARCH.md).

## Additional approved scope: curve networks and perpendicular distance

On 2026-12-01 the user explicitly approved persisted interior Sketch/Curve3D
constraints in General Surface, shown in a second table alongside the perimeter.
The requested example is a smooth bowl whose interior is controlled by crossing
curves; their crossing is a regular surface point, not a collapsed Loft profile.
Curves need not be mutually perpendicular. Keep their exact authored geometry,
stable ownership, parent-local placement, editing, references and Undo/Redo.
The approval includes affected factory assets/start templates and verification
on protected production copies only. No original production file may be replaced.

The user also explicitly approved extending the shared container-placement
contract with perpendicular distance from its origin to an edge, segment or
axis, combined with ordinary surface/plane references. The agreed type label
is **Distance**, including the existing surface-offset mode (replace **Surface**
only in that placement type selector). Reference names continue to identify
the actual face/edge/axis. The user subsequently confirmed **On** in English
and **Na geometrii** in Czech for direct point/edge/curve incidence. Preserve the selected side through zero distance,
repeated edits, regeneration, native reopening and Undo/Redo. These additions
remain in progress; this section is authorization and scope, not verification.

The remaining gear families, earlier File Manager/bending/examples work and
the final commit, push and Windows GitHub release remain in scope. The user
reaffirmed the no-visible-windows restriction and authorized native-format
changes and cleanup of obsolete ZIMA-CAD artifacts, preserving working models,
required recoverable backups and private user data.

## Interior surface guides

The separate perimeter/guide tables are implemented with the shared reference
cells and ordinary owned Sketch/Curve3D editors. Windows offscreen GUI checks
passed creation, row identity during reordering, independent inspection, fixed
row heights during resizing, private draft changes, OK, Cancel, native guide
roles, unchanged OK without calculation, and the two-step failed-confirmation
contract (`surface-network-gui.log`, 10.77 s).

Sixteen native rectangle/ellipse/circle perimeter cases passed orthogonal and skew
crossing guides at depths of 5 and 15 mm. The independent final-surface check
measured a maximum guide position error of 0.000580782 mm (0.001 mm budget) and
maximum tangent dot error of 0.000937670 (1 mrad budget). Every surface is C1,
has one face, and retains only its original perimeter edges (four separate
boundaries or one closed circle/ellipse). Incompatible crossings and a guide
outside the trimmed face were rejected. Four mixed owned-Sketch/3D-Curve models
with separate boundaries, a closed circle, ellipse or rational spline passed
three depth edits, unchanged confirmation, Undo/Redo, save/reopen and cold
regeneration. The final network, existing boundary-surface, exact-surface and
exact-contact suites passed together in 56.45 s; see
`build/verification/network-contact-last-test.log`. The second hidden network
GUI run passed in 10.84 s. A ninth editable command example is a 100 x 80 mm
elliptical bowl, 15 mm deep, with two crossing quadratic guides.

Dependent mixed-Loft thin and shell contracts and the surface-shell source GUI
contract subsequently passed on Windows in 175.66 s (122.93, 48.84 and 3.86 s).
The recorded run is `build/verification/surface-dependent-gates.log`. This run
preceded the later planar-Pattern integration and does not verify that work.

A read-only inventory of 1,254 tracked native factory/website documents found
no authored General Surface rows requiring conversion. This does not replace
the required final start-template rewrite and New-document GUI check.

## Point references on gear teeth

The final native matrix passed spur, helical, internal and bevel gears, using
both original and patterned flank edges/faces. Every family passed modules
2.2, 1.9 and 2.1, exact contact equations, Undo/Redo, native reopening and cold
regeneration (`build/verification/tooth-point-all-families.log`). An early
raw-UV-gradient exit in the exact surface contact solver prevented a physical
tangent correction at an internal tooth's trim boundary. Removing that exit
keeps the existing accuracy and search budget, and restores a repeated fixed
point. Eighteen independent bounded elliptical-extrusion cases passed twelve
successive resolutions each, including both trim ends and signed offsets.

## Perpendicular distance: mathematical and control checks

The optional native reference record stores the signed radial side and exact
source identities. Existing ordinary references retain their previous equations.
A companion placement plane transports the side with the model; a free axis
retains its last radial bearing through zero without adding an orientation or
position constraint. The finite-curve foot must be perpendicular: an oblique
residual at a clamped endpoint is rejected. Exact NURBS and analytic axes define
the support, never display samples. Ambiguous source descendants are rejected.

The native matrix passed 240 plane/edge/axis cases covering six input orders,
five source rotations and four signed/zero offsets, plus a rational arc with
two planes. Twelve successive resolutions are bitwise fixed points, including
the indexed reference packet and JSON reopening. Missing sources retain the
last frame. The degree-one rational projection now converts geometric fraction
to the correct weighted curve parameter, checked independently at five points.

Another 160 successive radial drags passed exact distance, locked coordinate,
available movement, zero/sign changes and dimension-witness equations. Fully
constrained dragging retains its position. This combined matrix took 396.618 ms
on this Windows host and called the solid kernel zero times; it is an observed
test cost, not a comparison or speedup claim. The combined native/control run
took 1.22 s (`build/verification/perpendicular-controls.log`). Shared controls
passed all five languages and both themes, repeated signed edits, replacement,
independent inspection, resizing and the explicit On label for point references.
The twelve native history cases subsequently passed Point, Extrusion, Plane,
legacy Hole, Mirror and Opening, each with and without a Body. They include
three source edits, cold regeneration, missing-reference repair, Undo/Redo and
native reopening. Hole/Opening volume is checked against an independent
cylindrical subtraction, not merely a nonempty result
(`build/verification/perpendicular-history-worm-section.log`, 3.30 s).

The hidden application verification passed actual Point and Opening dialogs:
reference entry, signed distances, creation, native save/reopen, unchanged OK
without calculation, Cancel, changed OK and Undo/Redo. Removing every reference
reactivates the first empty row; a new reference can be entered immediately
without a position jump. The final output is in
`build/verification/perpendicular-app/out.log`; its error log is empty.

## FileManager settings follow-up

The rebuilt application passed the five-language browser/settings GUI gate
(6.08 s). It opens the actual FileManager settings page, checks both independent
prototype-directory and metadata-directory values and visibility, enters
different Unicode paths, and verifies that Cancel retains both saved values.
This supplements the existing settings serialization and prototype-creation
tests; this particular follow-up does not claim GUI OK persistence.
Evidence: `build/verification/pattern-exclusion/final-dialog-template-gates.log`.

## General Surface dependent-operation gates

The Windows dependent-operation run passed mixed Loft thin geometry (122.93 s),
mixed Loft Shell (48.84 s), and Surface Shell source GUI selection (3.86 s),
175.66 s total. The complete result is recorded in
`build/verification/surface-dependent-gates.log`. These checks supplement the
interior-guide native and dialog matrix; they are not Linux execution evidence.
