# Assembly FEM

Run **Solid FEM** in an Assembly. Confirm the sources and bonds, then assign restraints and loads to the intended Bodies. Mesh with T4 or T10 and run a linear static analysis. After editing a source, explicitly regenerate the Assembly and repeat the calculation.

## Selection scope

Choose a whole Part occurrence or a single resulting Body for the next pick. Select the intended occurrence in the Tree or View.

## Sources and material

Inspect each row with the eye. A whole Part includes hidden, unsuppressed resulting Bodies. Consumed Boolean inputs are counted only through the result. The Part supplies the material.

## Load transfer

Add a bonded connection and pick two Bodies sharing a surface. Placement or edge contact alone cannot transfer load.

## A spatial truss from sketches

Choose **Member FEM** on the **FEM** group. In the 3D view, pick each part occurrence. Switch to Body or Sketch and click a line to refine the selection. Confirm with **OK**. Assign supports and loads directly to the resulting nodes. ZC uses their positions in the Assembly. Choose whether intersecting members share a node. Members that cross only in projection stay separate. Confirm and save the Assembly. See the [bridge example](fem.md#warren).

For bending and torsion, enable **3D frame with rigid joints**. Enter [nodal moments](fem.md#frame) in the global axes of the Assembly.

## Resistance seam weld

Draw one continuous, unbranched path of lines and circular arcs in an Assembly Sketch in the contact plane. Choose **Weld…** and **3D weld**, then select **Resistance seam weld**. Pick both touching sheet faces and choose the Sketch in **Seam path**.

Enter the full width. For 4 mm, allow 2 mm on either side and around the ends. Keep the strip clear of holes and sheet edges. Confirm with **OK**. Include both sheets and the weld in **Solid FEM**. Only the strip transfers load. The weld adds no mass. After a Sketch edit, regenerate and remesh.

![Resistance seam weld](images/en/seam.png)

## Ends of a continuous weld

Select both joint faces. You can pick a particular Part copy in an Assembly pattern. Keep **Full length** selected and enable **Weld limits** for a straight run. Click the start or end field and pick a face, a straight edge or a vertex. Leave a field empty to keep the original end.

A plane trims the deposit at its own angle. Clear the trim checkbox for that end to cut perpendicular to the weld instead. A vertex projects onto the weld axis. A straight edge uses its closest point to the axis. Choose a vertex if the edge is parallel.

Use **Add segment** to include the opposite side of a rib. For a double bevel, keep the same straight land and pick the opposite bevel. Regenerate after moving a support. Only the joint faces transfer load.

![Ends of a continuous weld](images/en/weld-limits.png)
