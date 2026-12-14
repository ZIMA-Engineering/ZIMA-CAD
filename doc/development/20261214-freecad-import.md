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
The adapter does not reconstruct sketches, design history, appearances,
constraints, links, multi-body projects or assembly containers. Recompute
and save in FreeCAD first if the saved shape is stale or absent.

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
