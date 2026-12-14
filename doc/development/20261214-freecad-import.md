# FreeCAD saved solid import

The C++ reader accepts a bounded subset of the
[FreeCAD FCStd format](https://github.com/FreeCAD/FreeCAD-documentation/blob/main/wiki/File_Format_FCStd.md).
Use **File → Import**, double-click a visible FCStd entry in Files or run
`import.fcstd path [mesh_deflection_mm] [output_directory]`. A Part receives
one imported Body. An Assembly receives one new native Part occurrence.
The source is needed only during transfer.

## Selection and coordinates

Read schema 4 Document.xml and require one unambiguous visible PartDesign
Body or Part shape. The saved Body includes the result of its visible Tip.
Exclude the Body's Group members to avoid counting the Tip and intermediate
states twice. Require a saved Shape property with an OCCT text B-Rep stream.
Use its locations, in millimetres, exactly once. Keep references tied to
the selected object's name and the numbered records of that specific
stream. Treat them as snapshot identities. An independently resaved FCStd
may renumber its records.

Require a valid bounded solid. Preserve the existing native document schema,
including its normal frozen shape, display deflection and topology bindings.
The archive is read in memory, without extracting files to disk, executing
embedded code or opening external references. The reader limits the input
archive to 128 MiB, the directory to 16,384 entries, Document.xml to 16 MiB
and the selected B-Rep to 64 MiB. It checks sizes and CRCs of both members.
Recompute and save in FreeCAD first if the saved shape is stale or absent.
Appearances, links, multi-body projects and assembly containers remain
outside the supported scope.

## Editable Part recovery

The [import options](../IMPORT_COMMANDS.md) allow an ordered PartDesign
Body with its Tip last. Up to 128 group records and a combined 64 MiB of
intermediate B-Reps can be inspected. Recovery builds a private native Body
and validates each operation against its saved snapshot. It compares exact
OCCT solids with a volume tolerance of 1e-7 mm³ plus 1e-8 relative, a centroid
tolerance of 1e-6 mm and no residual solid in either Boolean difference.
No candidate enters the target document before verification.

Supported operations include ordinary and symmetric Pads and Pockets,
through Pockets, axial Revolutions and Grooves, principal-plane mirrors and
full circular patterns. Recognized sketch records include line segments,
circles and circular arcs. Explicit incidence can give curves a shared
point. Supported constraints include orientation, equality, parallelism,
perpendicularity, tangency at a shared endpoint, line symmetry, distances,
angles, radius and diameter. Numeric driving dimensions are locked against
dragging and can be edited in the dimension editor. Reference dimensions
remain driven. Feature order, end conditions and orientation must agree
with the saved geometry.

Matching a projected vertex or straight edge requires a unique native
reference and agreement with the saved projection within 1e-7 mm. A source
subelement number is used only while reading its snapshot. A skipped
attachment retains the saved sketch pose and does not follow changes to
the original support. A skipped constraint does not drive subsequent edits.
The importer reports these omissions even if the final solid matches.

The PartDesign example below produced 10 native features, 7 sketches and
84 of 85 constraint records. Two datum attachments, their two sketch
supports and `Sketch005.Constraints[7]` (symmetry involving two projected
points) were omitted. The initial result was 531.732800243 mm³. Changing
the first sketch's horizontal dimension to 6.2, 6.1 and 6.0 mm, regenerating
and saving at each step, yielded 566.574033441, 549.048371431 and
531.732800243 mm³. Each value was read back from the reopened native file.
This Windows check also exercised import Undo and Redo. Per-constraint
mouse dragging, changes of unsupported attachment references and Linux
execution were not verified on this example.

## Windows verification

The [FreeCAD PartDesign example](https://github.com/FreeCAD/FreeCAD/blob/main/data/examples/PartDesignExample.FCStd)
was read from an isolated copy with Git blob ID
`e705fdc7cc0d6184abac7d919343769b7b260766`. The archive contains 28 objects
and 131 entries. Both Body and Groove002 are visible. Only Body.Shape.brp
was needed. The source solid measured independently with OCCT had volume
531.7328002413 mm³ and bounds (−3, −3.464101615138, −7) to (3, 3.464101615138,
16.5) mm. Part and Assembly CLI import, Undo, Redo, Regenerate, Save and
reopening without the FCStd reproduced that volume. The imported Part
retained 263 source topology identities. Tests also rejected missing and
truncated B-Rep data, a parent-relative member path and malformed XML.

The example exposed a general issue with composed subshape locations.
The native OCCT shape set recorded relative locations, while the reference
locators addressed their composition. For 26 of the 46 faces that composition
was absent. Registering each nonidentity bound location before writing its
address uses the existing OCCT location table and preserves geometry and
the document format. The synthetic box test combines a translated shell
and a translated solid to exercise the same case. After the fix the saved
example regenerated with the FCStd unavailable. A fresh STEP export measured
531.7327999512 mm³ on independent readback, with the same six bounds to
1e-8 mm. This check compares the stored solid against the exported shape.
It does not establish equivalence of the source feature tree.
