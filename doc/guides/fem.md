# FEM

## Before you start

Prepare a calculated solid Body in a Part and assign suitable material
properties. Choose an analysis that matches the supported physical model.

## Steps

1. Deactivate the current Body to reach the Part root and choose **Solid FEM**. Select the source Body and analysis in **FEM Body properties**, then confirm **OK**.
2. Define its conditions: mechanical restraints, forces or pressure for a
   mechanical case; supported thermal conditions for heat conduction.
3. Explicitly generate the volume mesh. Review mesh diagnostics before solving.
4. Run the appropriate analysis button in the FEM panel: **Linear statics**, **Steady-state thermal analysis**, **Thermal-mechanical analysis**.
5. Select displacement, stress or temperature results as applicable. Inspect
   extrema and placed measurement points; compare results after mesh refinement.

## What to check

Mechanical analysis is small-displacement isotropic linear-elastic statics.
Thermal analysis is steady-state. Optional thermal expansion is one-way
small-strain coupling; combined mode also includes force and pressure.

Deformation magnification changes the display, not the calculated displacement.
Animation illustrates a static case, not dynamics. Contact, plasticity,
transient heating and temperature-dependent properties are outside this scope.

Edit definitions through Properties and recalculate when inputs change.
Native saving retains the supported FEM definitions and measurement references.
A successful mesh or solver run alone does not demonstrate engineering accuracy.

See [FEM capabilities and limits](../FEM_STATUS.md).

[Assembly FEM](assembly-fem.md)

<a id="warren"></a>

## A truss bridge from two sketches

Open [Warren-12m.prtz](../../examples/fem/Warren-12m.prtz). Right-click the **FEM** group in the tree and choose **Member FEM**. The chord and diagonal sketches are selected. Click **Calculate**.

![Warren bridge in the 3D view with supports, applied forces and axial forces](images/en/wire-fem.png)

Use **Edit in tables…** to review all nodes and members together. Calculate again in that window to see the table results.

![Solved Warren bridge with two supports and five downward loads](images/en/warren-truss.png)

The XY view shows 13 joints and 23 members. Five downward loads act at 10 kN each. Scroll the node table to the right to find Ry. Each support reacts with 25,000 N. Blue members carry tension and orange members carry compression.

Pick the chord or diagonal in the 3D view to select its entire sketch. Switch to Body to select all sketches in a body. Confirm with **OK**. Choose **Nodal support** or **Force** and click a node. Click a member to set its properties with **Member section**. To apply a moment, enable **3D frame with rigid joints** when creating the study.

Enter restraints, forces in N, E in MPa and area A in mm². Restrain Z at all nodes for an XY truss. Use the actual restraints for a spatial model. Pin-jointed members carry axial force only. Confirm with **OK** and save the document to keep the inputs and symbol visibility. Calculate again after reopening.

<a id="frame"></a>

## Apply a moment at one node

**Edit in tables…** — On a copy of the bridge, enable **3D frame with rigid joints**. This changes every joint to a rigid connection. In **Nodal moments**, lock θx, θy and θz at node 1. At node 3, enter `100000` in Mz for a moment of 100 N·m about global Z. Use a negative value to reverse it. Mx, My and Mz use N·mm.

![Moment at node 3 and rotational restraints at node 1](images/en/frame-moments.png)

Check E and A under **Members and forces**. In **Sections and end moments**, enter G, Iy, Iz, the torsion constant J and the section angle. The initial example assumes a solid square and ν = 0.3. Changing A later leaves these values unchanged.

Click **Calculate frame**. Scroll right for rotations θ in radians and reaction moments RM in global axes. M1 and M2 use local member axes. **OK** and Save keep the inputs in the Part or Assembly. Calculate again after opening.
