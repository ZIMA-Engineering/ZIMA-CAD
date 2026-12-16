# Eccentric cam with a point follower

Keep the three native documents together. Open [Eccentric.asmz](Eccentric.asmz)
in a ZIMA-CAD development build that supports Assembly format 47.

1. In Mechanisms select **Eccentric cam - 10 mm** in the Tree.
2. Open **Point on path** to inspect the point **Tip** on **Follower**.
   The path is the circle in the Assembly Sketch **Cam path**.
   **Path moves with** is set to **Cam**. Close the inspector without changing it.
3. Choose **Prepare motion** and **Start motor**. The disk rotates about Z.
   The point travels vertically along Y. Pause the motor to inspect contact.
   Reset returns to the construction pose.

One revolution takes four seconds at 90 degrees per second. The profile is a
25 mm circle with its centre 5 mm below the axis at the start. At angle `a`,
the upper intersection with the vertical guide has height
`-5 cos(a) + sqrt(625 - 25 sin(a)^2)` mm. Height ranges from 20 to 30 mm.

The point is attached directly to the follower Part. The Assembly Sketch and
the disk's extrusion profile have the same initial geometry but are independent.
Editing the Assembly Sketch alone changes the guide without reshaping the disk.
To drive from the disk profile instead, choose **Cam** as the path source and
select the original profile. Keep the point on the path in the construction pose.

This is a kinematic point constraint. It does not simulate friction, separation,
a finite-radius roller or a flat contact patch. The green curve shows the
constrained path during motion. The example uses densities of 7,850 and
2,700 kg/m³ for the disk and follower respectively.
