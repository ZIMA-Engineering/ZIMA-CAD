# STEP import and export

Other supported imports: [IGES and DXF into Parts and Assemblies](IGES_DXF_IMPORT.md).

Projecting spline edges into sketches: [exact geometry and separate references](SKETCH_EXACT_PROJECTION.md).

## Settings before STEP / IGES import

After file selection, Part and Assembly open the shared internal Import Settings
window. It shows the file name, size and format, and the STEP schema when available
in the initial header. Reading this information does not convert geometry and reads
at most the first 64 KiB of the file.

For STEP files, the desktop import dialog starts at 1 mm of display mesh
deflection. If the selected Part or Assembly start template specifies a larger
value, the dialog keeps it. IGES uses the template value directly. The open
document's accuracy stays unchanged. You can enter a smaller value such as
0.1 mm for a finer mesh without changing exact geometry or dimensions.
The OCCT angular criterion also limits the triangle count.

OK starts import with the selected value. Cancel performs no calculation or file
writes. The value is stored in imported containers in the native Part and also
applies during regeneration. It changes neither config, target-document accuracy,
nor previous imports. All newly imported Parts in a STEP Assembly receive the
value. DXF retains its existing import workflow.

### Reading the import status

The active import tab shows the current phase and total elapsed time. Reading
the file and transferring shapes in OCCT have no part count. Geometry capture
counts each unique source Part once. Subsequent Part import counts Bodies,
including repeated placements. Assembly import reports processed definitions
and then the number of native files written to the staging area. A processed
definition can still have a geometry error. Review the final report for skipped
Parts. Each counter applies only to its own phase.

### Display-accuracy sanity check

For a STEP cylinder Ø200 × 200 mm, deflections of 0.1, 1 and 5 mm produced 396,
124 and 100 display triangles respectively. The exact calculated volume did not
change. This checks the setting on a simple model; it is not a large-Assembly
import timing measurement.

## Import into a Part

**File → Import → STEP** places each leaf Part / occurrence from STEP into a
separate **Body**, containing a normal imported-STEP container. Repeated occurrences
create additional Bodies at their positions. Existing Part Bodies remain intact;
import does not automatically Boolean-unite them. Newly imported Bodies appear
first, in source occurrence order, before all existing Part history steps. Existing
Bodies retain their relative order. The complete import remains one Undo step.

Positions from the complete source hierarchy are converted into Part coordinates.
Names and physical dimensions are preserved: for example, 1 inch becomes 25.4 mm.
ZIMA-CAD uses millimetres internally. Display tessellation uses the import accuracy
selected above.

The container stores frozen B-Rep and source topology identities. Saving, reopening
and regenerating therefore do not require the original STEP file.

## Import into an Assembly

Import keeps the current tab and active editing occurrence. Imported Part and
subassembly sources remain available in memory and in their native files, but
do not create document tabs automatically. Explicitly opening an imported source
reveals its tab. This also applies when importing into an activated subassembly:
the top-level Assembly stays displayed. The tab policy is runtime UI state and
does not change the persistent Assembly hierarchy.

The 2026-09-17 Windows import and component-properties GUI contracts verify
background source registration, unchanged tab count and displayed Assembly
during import into an activated subassembly, and exactly one new tab when an
imported source is explicitly opened. See `build/origin-depth-import-tabs-tests.log`.

Import creates one inserted STEP Assembly, preserving its subassembly hierarchy,
individual Parts and local placements. Each unique source Part has one `.prtz`
file and each unique subassembly source one `.asmz` file. Repeated occurrences
share their source. Each imported Part contains a Body with a STEP container.

Files are created directly in the working directory, including when the target
Assembly is saved elsewhere. Names use the import filename stem followed by
`_part-N.prtz` or `_assembly-N.asmz`; collisions receive a numeric suffix.
Existing files are preserved and no automatic subdirectory is created. An explicit
CLI `output_directory` still reserves the requested new directory. Files without
an original hierarchy produce a flat Assembly. A standalone STEP Part is also
inserted through a root STEP Assembly.

One source STEP product remains one Part even when it contains both a solid and
separate surfaces, such as auxiliary screw-thread surfaces. Geometric items within
one product do not create an artificial subassembly. Real subassemblies are
identified by product relationships in the original STEP, not by the number of
solids or surfaces. This grouping also applies to Part import. It takes effect on
new imports; previously saved Assemblies are not automatically rebuilt.

## Export

**File → Export → STEP** uses the document's current calculated state. A Part
exports visible result Bodies separately. Bodies consumed by Booleans are not
exported again. An Assembly preserves subassemblies, Parts, repeated definitions,
names and placements. Hidden and suppressed components are omitted. Export writes
millimetre units and changes neither the model nor its history.

The initial implementation used saved Assembly geometry snapshots and required
Assembly **Regenerate** to refresh source changes. Current source-display ownership
is defined in [Assembly geometry sharing](ASSEMBLY_GEOMETRY_SHARING.md): source Parts
own their current calculated geometry, while Assembly mate solving and owned
operations still require explicit regeneration. A document missing geometry required
for export reports the need to regenerate.

The STEP changes do not add nested-Assembly support to STL export.

## STEP face colours

Batch geometry capture builds the fallback table of coloured XCAF face labels
once per transferred document. Component labels, face ownership and explicit
overrides still resolve per definition. The table expires with that capture.
A new transfer, even from the same path, builds its own table.

A Windows Release check on the first 24 unique definitions of a 5,746-Part
assembly measured 174.9 s before and 8.2 s after this change for geometry
capture. Including file reading, OCCT transfer and structure inspection, the
sample took 219.0 s and 62.6 s respectively. These samples exclude downstream
Part evaluation, assembly construction, saving and display. The B-Rep, topology
identifiers, locators and body colours matched for all 24. Separate fixtures
check explicit face overrides, repeated placements and changed source colours.

A second pass avoids searching XCAF for a face when every coloured partner
of that underlying shape and the fallback locator agree on the output RGB.
Conflicts use the original label and placement resolution. With all 5,746
definitions, capture took 448.8 s with the shared table alone and 55.6 s
with this additional check. Including reading, transfer and inspection, these
runs took 499.4 s and 101.2 s. The per-definition checksums covered geometry,
topology, colours and rejection messages. All matched, including 59 rejected
shapes. This measurement ends before Part evaluation or writing any files.

## Periodic trims and rejected definitions

A STEP trim can cross the seam of a periodic B-spline. In the unwrapped
parameter domain, some of the required knots then belong to the next period.
For volume integration of U-periodic, non-V-periodic splines covering a seam,
ZC splits the integral at the original and translated knot lines. It keeps
the authored pcurves, the signed orientation, the common volume reference
point and the unclipped trim bounds. A slanted seam can make those bounds
slightly wider than a period.

The integration uses the divergence theorem and two equivalent boundary
integrals from Green's theorem. The 24- and 32-point Gauss rules in one
direction and a 16-point rule in the other must agree within a relative
tolerance of 1e-12. Unsupported or unconverged faces, and those exceeding
the trial budget of 16 million surface samples, use the existing OCCT
integrator. This budget does not time out an arbitrary OCCT call. Inertia,
surface properties, topology and display meshing keep their existing paths.

One measured face on Windows took 103.2 s with the original integrator and
2.0 s in the separate span test. Its signed contribution changed from
16,407,495.573 to 16,407,496.316 cubic millimetres. Higher orders and a
separate check with split trim intervals, a different integration origin in
UV and normals computed from the surface derivatives reproduced the new
contribution within 1e-12 relative. The contract test compares full and
partial cylindrical surfaces against analytic results, including reversed
orientation and overlapping UV bounds.

Assembly import reports a definition that fails shape validation when
reading its captured B-Rep just as it reports a failure at capture. It
registers only successfully evaluated definitions, so a failed definition
cannot point at the next Part. All occurrences of a rejected Part are
omitted. Cancellation and unrelated calculation errors still abort the
transaction. Explicitly permitting invalid STEP geometry retains diagnostic
shapes without certifying physical properties.

A Windows Release run on the 5,746-definition AP214 assembly above used a
1 mm display deflection. Through the workspace import job, calculation took
272.5 s, preparation finished at 273.7 s, writing at 387.6 s and publication
at 399.4 s. The job created 5,684 Parts and 975 Assemblies in a temporary
directory (381,595,846 bytes). It rejected 62 definitions affecting 97
occurrences, including three definitions rejected after capture. Undo and
Redo removed and restored the insertion. Reloading the saved owner resolved
all 5,684 Part and 975 Assembly sources. A separate diagnostic run allowing
invalid geometry built all 5,746 Parts and 975 Assemblies in memory in
263.0 s and flagged 62 Parts. That timing excludes preparation and disk
writes. Neither measurement includes the first interactive 3D frame.

## Verification

`zima_cpp_step_model_contract_tests` performs real STEP writes and reads through
OCCT. It checks two Part types, a repeated subassembly, rotations around all three
axes, global geometry bounds, volumes, separate Bodies on repeated import,
Assembly save/reopen, inch-based STEP, and Part regeneration after deleting the
original STEP file.

## Performance scope (2026-10-02)

IGES now reuses exact topology locators within one import operation. On the
measured large input, locator preparation fell from 21.2 s to 4.0 s; this is
not the time for the entire import. Full captured geometry/reference data matched
the original kernel. STEP projection reuse did not improve controlled timings
and was not retained. Large STEP/IGES edge-side calculations remain expensive.
See [the measured investigation](performance/20261002-step-iges-projection.md).
