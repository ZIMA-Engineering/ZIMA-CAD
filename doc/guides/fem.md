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

Open [Warren-12m.prtz](../../examples/fem/Warren-12m.prtz). Under **FEM** in the tree, double-click **Truss 1** and choose **Calculate**.

**New member FEM** adds an independent study. In the view or tree, click an item to select it and double-click to edit it. Edit the joint type on a node and the support, force or moment on its symbol. Straight members start with pinned joints. Double-click a section outline to edit only that member.

![Warren bridge in the 3D view with supports, applied forces and axial forces](images/en/wire-fem.png)

Click a member to read its axial force and average axial stress σ = N/A. A plus sign means tension, a minus sign means compression and 0 means negligible axial force. Click a node to read displacement and reaction.

The 13 nodes and 23 members carry five downward loads of 10 kN each. Click nodes 1 and 13 to check that each vertical reaction is 25 kN. The axial stress excludes bending.

Use **Show deformation** and **Original shape** to compare the two shapes. In **Deformation player**, set the scale to 1 for actual displacements. Playback interpolates a static result. The forces stay at the calculated load.

Pick the chord or diagonal in the 3D view to select its entire sketch. Switch to Body to select all sketches in a body. Confirm with **OK**. Choose **Nodal support** or **Force** and click a node. Click a member to set its properties with **Member section**. To apply a moment, enable **3D frame with rigid joints** when creating the study.

Under **Nodal support**, choose **Pinned support** at node 1. At node 13 choose **Roller support** and set **Sliding direction** to X. This frees X and all rotations while restraining Y and Z. Choose **Custom restraints** for other combinations.

![Roller at node 13 with free movement along X](images/en/warren-truss.png)

Enter restraints, forces in N, E in MPa and area A in mm². Restrain Z at all nodes for an XY truss. Use the actual restraints for a spatial model. Pin-jointed members carry axial force only. Confirm with **OK** and save the document to keep the inputs and symbol visibility. Calculate again after reopening.

### Assign a library section

Choose **Assign section** in a Part or Assembly. Click several members in the 3D view. Click again to remove a member. Use **Choose profile…** to open a Part from the engineering tables. ZIMA-CAD reads the first sketch of the first body. Use a single closed area bounded by lines, arcs or circles. Holes are supported.

The turquoise outlines sit at the member midpoints with their centroids on the axes. Enter the angle or use ±90°. For a frame, enter the torsion constant J from the section table in mm⁴. Area and principal moments of inertia come from the sketch. E and G remain unchanged. **OK** saves the outlines and angles with the study. Double-click an outline to rotate it later. **Show sections** switches the outlines on or off. Editing the area or the moments of inertia manually detaches that profile.

### Curved members

Select a circular arc in the sketch. ZIMA-CAD enables the rigid 3D frame and divides the arc into short straight elements for analysis. Each span between connected joints remains selectable as one member. The section follows the tangent. Rotate it at mid-arc. When you select a solved arc, N and N/A refer to its midpoint. These values can vary along the curve and exclude bending stress. Use this approximation for slender members with a large bend radius relative to the section depth.

<a id="frame"></a>

## Apply a moment at one node

On a copy of the bridge, open **Study settings…** and enable **3D frame with rigid joints**. Keep the existing sketches. Resetting the study clears the loads, supports and sections. Choose **Clamped support** at node 1. Select **Moment**, click node 3 and enter 100000 in Mz for 100 N·m about global Z. Reverse the sign to reverse the moment.

![Moment at node 3 and rotational restraints at node 1](images/en/frame-moments.png)

In **Member section**, check E, A, G, Iy, Iz, torsion constant J and section angle. The defaults assume a solid square and ν = 0.3. Changing A alone leaves the other properties unchanged.

Choose **Calculate**. Click a node for rotations θ in radians and reaction moments RM in global axes. Click a member for end moments M1 and M2 in its local axes. Save the Part or Assembly to keep the inputs.
