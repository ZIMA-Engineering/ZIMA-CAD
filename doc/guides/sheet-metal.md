# Sheet Metal

## Before you start

Activate an editable Part Body and select **Sheet Metal** using the workspace buttons. Use a calculated sheet model with authored Flats and Bends for the
following development workflow.

## Steps

1. Open **Sheet Metal Properties…**. Check the material thickness and K factor
   used by the Part; confirm the intended settings.
2. Inspect the folded model. Confirm bend directions and material sides before
   creating the developed state.
3. Choose **Unbend**. Keep all eligible regions, or enable **Select individual features** and select the required regions in the Tree or View.
4. Confirm **OK** and inspect the developed geometry. Save the Part, then use the Sheet Metal toolbar’s **DXF** command for its supported flat-pattern export.
5. Use **Bend Back** when the following history needs the folded state again.

## What to check

On a selected edge, choose **First end**, **Edge midpoint** or **Second end**. The
selected position stays cyan. An attached revolved sheet locks the sketch plane,
rotation direction and side swap. For a transition tab, select the circular rim.
Changing the width keeps the chosen end aligned. The saved offset is measured from the
arc midpoint. Check it after changing the parent arc.

For a sheet cut, use **Symmetric** for equal travel on both sides. Clear it to adjust
**Side 1** and **Side 2** separately. Choose no operation on the second side for a
one-sided cut.

Unbend and Bend Back are history operations; the preceding definitions remain
available. Reopen Properties for changes, or use Undo/Redo for committed actions.

Check developed dimensions against your manufacturing process. A default K
factor is not a material-specific calibration. **Sheet from Body** recognizes
supported tangent planar/cylindrical skins; arbitrary freeform conversion is
outside that recognition path.

See [Sheet Metal](../SHEET_METAL.md), [sheet states](../SHEET_STATE_DEVELOPMENT.md)
and [conversion and DXF](../SHEET_EXCHANGE.md).

## Flat variants for drawings

Right-click any **Unbend** in the Tree and choose **Create flat variant…**.
The ordinary Family Table opens with a new row and the selected Unbend enabled.
Review the name and confirm **OK**; **Cancel** discards the draft. Existing rows
are preserved. If the name is already used, a numeric suffix is proposed.

In **Global Settings → Sheet Metal**, set **Flat variant name suffix**.
The default `_flat` produces `bracket_flat` from `bracket.prtz`. Project
configuration overrides the global suffix. The resulting variant can be selected
as a Drawing source through the ordinary Family workflow.

The Unbend need not be last. Later operations keep their definitions and
suppression states and run normally. A later Bend Back can fold the result again;
broken dependencies remain calculation errors for the user to repair.

![Flat variant naming in Global Settings](images/en/sheet-flat-settings.png)

## Optional bending tables

In **Global Settings → Sheet Metal**, open **Edit bending tables…**. Select or
add a technological material group, add sheet thicknesses and enter the tools
verified by your workshop. These groups are independent of the Part's physical
material. Each row stores the die name, V opening, inner radius Ri, K factor,
accepted bend-angle range and optional manufacturer, punch and note. The outer
radius is Ri + sheet thickness. A die alone does not determine a universal K.
The supplied groups contain no invented tool calibrations.

Choose one default tool for each group/thickness. Enable the tables and select
a group in Global Settings to seed new Parts. **Sheet Metal Properties…** sets
the Part default; individual **Bend** and **Line Bend** Properties can select
another compatible tool. **Manual values** keeps the current numbers editable.
For **Sheet from Body**, only tools matching the source radius are offered;
choosing one changes K and the manufacturing note, while preserving that radius.

The editor's **OK** saves the catalogue; its **Cancel** discards the draft.
Assigned tool data is also embedded in the Part. Later catalogue edits do not
silently change existing models. In a Drawing, use **Show/Erase → Symbols** to
show the bend angle, Ri, die and V opening, including on an Unbend variant.
The table does not calculate press capacity, springback or machine collisions.

![Bending table editor with illustrative workshop data](images/en/bending-tools.png)
