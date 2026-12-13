# Drawings

## Before you start

Prepare a source Part or Assembly. A Drawing (`.drwz`) stores its source link,
sheets, views and annotations.

## Start files and view defaults

In **Global Settings > Drawing**, choose a start drawing (`.drwz`) with your sheets, frame and title block. **Browse**, **Create new** and **Open for editing** select or edit the template. Create/Open also saves the settings. A start drawing contains no model sources or views.

Choose the initial Front, Back, Left, Right, Top, Bottom or Isometric view, its display style and tangent edges (thick, thin or hidden). These defaults appear in the placement preview. With **Open properties after placing a view** disabled, a placement click creates the view directly. Escape cancels. Projected views inherit their parent’s settings.

![Start files and view defaults](images/dialogs/en/drawing-settings.png)

## Steps

1. Choose **File > New**, select **Drawing** in the dialog and enter a name. Confirm **OK** and select the source model, or use **Drawing** in the open source’s Tree header.
2. Review the sheet format, frame and title block. **Format** changes the active
   sheet; the bottom **+** adds another sheet.
3. Choose **Insert View** and place the view. If Properties opens, review orientation, scale and display settings, then confirm **OK**.
4. Add required dimensions and text. **Show / hide dimensions…** exposes supported source
   dimensions, axes and auxiliary geometry in a selected view.
5. Save the Drawing, then use the appropriate export for PDF, current-sheet DXF
   or a sheet/region image.

## What to check

Verify scale, annotation references and readable text before export. Sheet X
increases to the left from the bottom-right Origin; this is intentional.
Changing the format preserves that anchoring convention.

View Properties also edits existing views. Cancel discards pending changes.
Use **Regenerate** to update from current source data. A missing reference becomes
unresolved instead of silently attaching to another edge.

See [Drawing workflow](../USER_MANUAL.md#basic-drawing-workflow) and
[Drawings](../DRAWINGS.md).

## Sheet format

Select A3 in the format list. In a factory Drawing, portrait A4 (210 × 297 mm) changes to landscape A3 (420 × 297 mm). The frame updates and the title block stays anchored on the right. If a custom frame lacks a unique matching variant, choose a suitable frame first.
