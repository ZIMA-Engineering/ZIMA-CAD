# Batch rename and sketch truss checks, 2026-12-19

## File Manager

Check two or more native files in the same directory and use Rename on a
checked row. The eligible extensions are `.prtz`, `.asmz`, `.drwz` and
`.toolz`. The preview includes same-stem companion Drawings for the selected
models. Choose a search folder that includes every relevant Assembly and Drawing.

Each rule reads a non-overlapping interval of the original stem. The first
character is position 1, and positions count Unicode code points. For
`ZE0026-0100-0001` and `ZE0026-0100-0002`, select positions 8 and 9 and
replace `01` with `02`. Both names now contain `0200` and preserve their
individual suffixes. Numeric rules use either the old number plus an offset
or `first + ordinal * step`, padded to the original width. The ordinal starts
at zero in preview order and is shared by files with the same stem.

Check links scans the chosen directory recursively and also checks open native
documents. Closed documents elsewhere, non-native files, numbered archives,
`0000-index` and `.zima-revisions` lie outside the project scan. Renaming
does not edit File Manager INI records. A changed dependent file outside the
writable scope blocks the operation. The optional folder snapshot is enabled
by default and runs only on confirmation.

The transaction checks paths, identities, open revisions, file sizes and
modification times before publication. Keep the directory free of concurrent
writers. The batch uses same-volume hard links to publish staged documents
without replacing occupied paths. If rollback cannot restore all originals,
retain the reported recovery directories. The transaction does not provide
crash recovery across multiple files.

The isolated Windows test `zima_cpp_file_rename_command_tests` exercises
positional edits, numbering, swaps, stale inputs, duplicate identities,
protected links, companion Drawings, archived bytes and references in closed
and open Assemblies, Drawing views and BOM rows. It also checks open edits
and Undo/Redo history. No production documents are used.

## Sketch truss

The FEM Tree group opens a temporary, linear, pin-jointed axial study.
Expand the source occurrences and check one or more Sketches. The study
reads straight, non-construction segments, excluding centerlines. It transforms
the authored points through the Sketch, Body and occurrence frames. Coordinates
are in mm. Part and Assembly length units must agree. Each member keeps its
source occurrence, document, Sketch, segment and parameter interval.

An endpoint on a member forms a joint. Interior crossings can be joined or
kept separate. The 3D distance tolerance is `1e-6 mm`. Overlaps and ambiguous
joins are rejected. The solve uses axial stiffness `EA/L`, with E in MPa,
area in mm² and force in N. The editable defaults of 210000 MPa and 100 mm²
are examples. Check them before calculating. Specify all three restraint
directions, including the plane normal for planar models. The solver checks
the free pivots and force residual. Positive axial force indicates tension.

The Windows test `zima_cpp_sketch_truss_tests` checks a 1000 mm span with a
500 mm rise, two Sketches, a 1000 N downward apex force, E of 200000 MPa
and area of 100 mm². The vertical reactions are 500 N each. The tie carries
500 N and both inclined members carry −500√2 N. The horizontal roller
displacement is 0.025 mm and the apex displacement is −(0.0125 + 0.025√2) mm.
The test also covers skew lines, optional crossings, a T-junction, overlap,
a mechanism, a translated Body and repeated and nested Part occurrences.

The initial implementation discarded the study on close. The subsequent
[native input persistence change](20261219-sketch-truss-persistence.md)
retains confirmed inputs. Closing still discards calculated results.
Curved members, independent 3D curves and beam bending remain out of scope.

## Remaining verification

Windows checks cover native tests, compilation of the affected desktop
translation units and static translation coverage for all seven catalogs.
The complete application link, graphical checks and Linux build are pending.
On an isolated project, check selection and rule editing, Cancel, the dated
snapshot, confirmation via OK and reopening the renamed files. For the truss, check
the occurrence list, reset, table edits, force colors and projections. Repeat
with a different UI language and verify both dialogs stay inside the main window.
