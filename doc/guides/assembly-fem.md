# Assembly FEM

Run **Create FEM** in an Assembly. Confirm the sources and bonds, then assign restraints and loads to the intended Bodies. Mesh with T4 or T10 and run a linear static analysis. After editing a source, explicitly regenerate the Assembly and repeat the calculation.

## Selection scope

Choose a whole Part occurrence or a single resulting Body for the next pick. Select the intended occurrence in the Tree or View.

## Sources and material

Inspect each row with the eye. A whole Part includes hidden, unsuppressed resulting Bodies. Consumed Boolean inputs are counted only through the result. The Part supplies the material.

## Load transfer

Add a bonded connection and pick two Bodies sharing a surface. Placement or edge contact alone cannot transfer load.

## A spatial truss from sketches

Choose **Truss or frame from sketches…** on the **FEM** group. Expand the Part occurrences and select their sketches. ZC uses their positions in the Assembly. Choose whether intersecting members share a node. Members that cross only in projection stay separate. Confirm and save the Assembly. See the [bridge example](fem.md#warren).

For bending and torsion, enable **3D frame with rigid joints**. Enter [nodal moments](fem.md#frame) in the global axes of the Assembly.
