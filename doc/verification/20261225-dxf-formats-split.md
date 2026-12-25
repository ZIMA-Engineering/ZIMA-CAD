# DXF sheet assets and Split

The editor resolves the selected sheet size and language in Paths/Formats/DXF. FRAME reads ZE-FRAME-A0 through A4. TITLE combines ZE-TITLE-XX and ZE-BOM-XX. Use ordinary DXF geometry and TEXT placeholders such as `{NAME}`. Retain the block base point, millimetres and field identifiers when customizing. The native drawing families remain independent. Missing DXF templates can fall back to those families. Existing inserts are stored in the destination drawing.

Split uses the selected geometry followed by the split point. For closed geometry, the first pick supplies the other boundary. Cancel discards input. Accepted geometry is replaced in a single edit.

## Windows verification

Ran the release editor with Qt offscreen, `--verify-startup` and `ZIMA_VERIFY_DXF_ONLY=1`. The suite covers reference selection and replacement, Cancel, endpoint rejection, snap, typed coordinates, line split, save/reopen, Undo/Redo, analytic curve tests and dense drawing interaction. Checked frame and split-dialog captures. Also ran with an isolated START_2D_mm.dxf, symbols, and only the editable DXF format files, including a modified contact line in the Czech title. No native drawing templates were present in that second test. The tests passed. The second test exercises import and insertion, without a pixel assertion on the edited contact line.

The translation verification suite passed for cs, en, de, fr, ru, pl and it. Linux and external DXF applications were not exercised.
