# Assembly

## Before you start

Prepare native Parts or subassemblies, then create an Assembly (`.asmz`).
Each inserted occurrence has its own identity and placement.

Activate the filename for document tools or **Assembly** for modeling. Double-click a branch or right-click and choose **Activate**. **Simulations** groups **Mechanisms**, FEM, CFD and **Analysis**.

To drive an elbow, expose the angle TURN in the Part and BEND in the subassembly using **Component inputs** in Relations. Connect BEND to TURN and the parent ANGLE to BEND. Change ANGLE from 90° to 45° and choose **Regenerate**. Check the shared sources before saving each one. Family variants are excluded.

## Steps

1. Use **Insert component** to add a Part or nested Assembly. Review its occurrence in
   the Tree.
2. Open the occurrence's **Properties**. Arm a component reference field,
   select its geometry, then select the corresponding owning-Assembly reference.
3. Choose the offered mate and value. Add independent references until the
   intended translational and rotational freedoms remain.
4. Inspect the placement and confirm **OK**. **Cancel** discards pending changes and restores the prior placements, including dependent components.
5. Right-click a component and choose **Activate** to edit it in place. A green check beside **Active** marks the editing context. **Open** shows the source in a separate tab. Choose **Active** again or **Return to assembly** to go back.

In reference fields, aim near a visible edge or point to pick it before its face. You can also pick an axis through material. Right-click cycles the candidates, left-click confirms.

## Trim and reuse frame members

1. Save the assembly, choose **Frame structure** and select a sketch. Choose a section and click **Assign to all**. Select a member to enter its angle in degrees under **Profile rotation**.
2. For a post meeting an arch at a T joint, select the node. In the post row choose **Trim by section** and set the **Weld gap**. If the arch is a bent tube, the cut follows its outer surface. At a corner where the straight member meets the end of the arch at an angle, you can choose **Mitre**. Both section widths determine the cutting plane.

For a V joint, draw the continuous rail as a single segment. End both braces at the same point inside the segment, approaching from the same side. ZC trims both braces to the rail and cuts a mitre between them based on their widths.

In the overview click **Find matches**. Review the proposed pairs and click **Use matches**. The label `02 ← 01` marks a second occurrence of Part 01 at position 02.

![Rectangular frame with four positions and two distinct Parts](images/en/frame-copies.png)

For a **Mirror** or **Pattern**, activate the source field and click the frame row in the Tree. The whole frame occupies one row. After changing a sketch, review new members in Frame Properties and confirm with **OK**. Both copies follow the new membership automatically. Pick a member instead to copy it alone. Dissolving the frame keeps the current members as separate sources. **Undo** restores the link to the frame.

To put a hole on the opposite side, select the copy and change **Copy orientation**. Inspect both ends. The copy keeps the cuts of the shared Part, which can leave a gap or an overlap. To restore the cuts designed for that position, set **Assigned part** to **Independent**.

After dissolving the frame, edit ordinary dimensions at the selected occurrence. The changes affect all occurrences of the same Part. Opening **Properties** for a feature with an external assembly reference takes you to the occurrence where that reference was created.

## Driving a spherical four-bar

Keep [Spherical-4R.asmz](../../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz) and its eight Parts in one folder. Open the Assembly, choose **Mechanisms** and activate **Spherical 4R** in the Tree. Choose **Evaluate constraints** and **Start motor**. The crank turns once in six seconds while the rocker swings back and forth.

The four revolute axes must meet at one point. Ground the base and use one drive. A singular or unreachable command keeps the last valid pose. The example demonstrates kinematics and does not check contact between solids.

## Closing a planar four-bar linkage

Ground the frame Part. Connect the crank and rocker to separate pivots on the frame. In the coupler's Properties, align its first bore with the crank pin. Select the second bore and the rocker pin for the last coaxial mate. The axes must be parallel and the rocker free to turn. When two positions are possible, switch between them in the preview. OK saves both placements together. Cancel restores both. If the pins are out of reach, adjust the crank angle or check the pivot spacing.

## Sphere or cylinder against a plane

Select a spherical or cylindrical face on one component and a planar face or datum plane on the
other. The row offers **Tangent** automatically. Either the curved support or the plane
may belong to the moving component. Use the side toggle to choose which side of
the plane touches the curved support; the two eye controls inspect the references
independently. Confirm with **OK**.

A sphere retains five degrees of freedom. A cylinder retains four: its axis
stays parallel to the plane at a distance equal to its radius. Tangency does not
couple rotation to translation as rolling without slip would. It has no distance offset or
limits. Contact is defined against the supporting plane; it does not check the
trimmed face boundary or collisions with other geometry.

![Cylinder tangent to a plane: four remaining degrees of freedom.](images/dialogs/en/tangent-cylinder.png)

Cylinder tangent to a plane: four remaining degrees of freedom.

![Sphere tangent to a plane: five remaining degrees of freedom.](images/dialogs/en/tangent-sphere.png)

Sphere tangent to a plane: five remaining degrees of freedom.

## What to check

Only the immediate owning Assembly positions a component. Activate a subassembly
before editing its internal placements. The top-level scene stays visible as
context, and external geometry is read-only reference material.

Current calculated Part geometry appears in its occurrences. **Regenerate**
explicitly solves mates and Assembly-owned operations; switching tabs does not.
New material features are authored in Parts, not at Assembly level.

See [Assembly workflow](../USER_MANUAL.md#basic-assembly-workflow) and
[Assembly references](../ASSEMBLY_REFERENCES.md).

[Assembly FEM](assembly-fem.md)

## Route and pipe flow

Save the assembly. In **Route**, select a sketch and a 3D curve. Use lines and circular bends in one plane for a connected run. Choose a round tube such as CHS 42.4 × 2.5. Set minimum and maximum lengths for straight pieces or inherit them from the profile. Include existing fittings by their ports. Check the physical opening at each tee.

In **Simulations → CFD → Pipe network (1D)**, choose the route and liquid. For a horizontal tee with three 200 mm legs, set the inlet total pressure to 250 Pa and both outlets to **Open to atmosphere**. Click **Calculate**. The inlet flow of 4.392 m³/h divides equally. Positive values indicate inflow. The separate pipe in the image has no flow.

![Flow and pressure at the five ends](images/en/pipe-network.png)

Use constant density only, including for low-speed air. A fitting can supply `FLOW_ZETA` or, for liquids, `FLOW_KV`. For straight tubes, tick the FEM option before **OK** to copy mean static pressure to each inner wall. Add supports and connections in FEM. Repeat the transfer after flow changes.

## Pattern along a screw

For eight quarter flights including the original, align Z with the shaft. In a circular **Pattern**, clear **Full circle** and set 90° and **Axial step** 75 mm for a 300 mm pitch. In a linear pattern along Z, set 75 mm spacing and **Rotation per step** 90°.
