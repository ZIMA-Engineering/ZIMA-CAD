# Extrusion, Revolution and Thin

## Before you start

Activate an editable Body in a Part. New material features belong to Parts,
including a Part activated inside an Assembly.

## Steps

1. Choose **Extrude** or **Revolve**. Set the placement references, base
   plane and any plane offset in Properties.
2. Open **Sketch** and draw the profile. For Revolution, define a green construction centreline as the axis. The selected axis is retained; otherwise the first eligible centreline is used.
3. Finish the Sketch. Set the extrusion length or revolution angle and inspect
   the direction shown by the preview.
4. Choose **Add** or **Subtract**. For walls, choose **Thin feature**, enter the thickness
   and select its side or symmetric distribution.
5. Confirm **OK** to calculate and commit. Use **Cancel** to discard the pending
   definition.

## What to check

A closed profile can create a solid; an open profile uses a supported thin-wall or surface result. **Up to…** requires a valid target reached by the operation.
**Through all** is available for subtraction. Check the selected material side.

Reopen **Properties** to edit. The View temporarily shows the input before the
feature. A single click selects; double-click exposes parameter dimensions.

See [Extrusion, Revolution and Thin](../USER_MANUAL.md#extrusion-revolution-and-thin).

## Stock length and Part dimensions

In Part **Relations**, type `L = ` and choose **Part measurements** then **Stock length including mitres**. For a 5 mm allowance in a millimetre model, use `L = model.stock_length + 5`. Edit the existing assignment if `L` is already defined. Click **OK** and regenerate.

Straight stock uses the finished solid’s extent along the extrusion direction including mitres. A circular bend uses the section centreline between the extreme cut angles. A quarter circle with a 1,000 mm radius and square ends develops to 1,570.796 mm. Add any process allowance for bending separately.

`model.box_x`, `model.box_y` and `model.box_z` give the bounding dimensions along the Part axes, useful for checking clearance. A common stock length is unavailable for multiple Bodies.

![Stock length and Part dimensions](images/en/length.png)
