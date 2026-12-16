# Two four-piece cam profiles

Open either Assembly in a build supporting Assembly format 48. Keep each
Assembly together with both Part files in its own folder.

| Assembly | Cam profile | Translating follower |
| --- | --- | --- |
| [Roller.asmz](roller/Roller.asmz) | R20 and R10 ends joined by two tangent R40 arcs | Roller with a 5 mm radius |
| [Flat.asmz](flat/Flat.asmz) | R20 and R10 ends joined by two tangent lines | Flat face perpendicular to Y |

1. Select the mechanism in the Assembly Tree. Open **Point on path**.
2. Check **Follower type**. In the first example the point is the roller
   centre. In the second it is a point on the contact face. The path source
   is the rotating Part. All four edges in its extrusion Sketch participate.
3. Close the dialog without changing the definition. Choose **Prepare motion**
   and **Start motor**. The cam rotates around Z at 90 degrees per second.
   The follower travels in Y. Pause to inspect the changing contact.
4. At half a revolution the lift is 5 mm. After four seconds the original
   pose is restored. **Construction position** resets the motion.

## Adapting the example

Use one closed, planar chain in the cam Part. Select a member of that chain.
A separate Assembly Sketch can instead move with the selected carrier.
Place the follower on a linear guide in contact at the construction position.
A roller needs its actual centre and a positive radius, expressed in the
current length unit. Place the centre in the profile plane. For a flat
follower, the reference point can differ from the instantaneous contact
point. The solver models the supporting plane; ensure the face is wide enough.

These examples demonstrate prescribed external contact. They do not model
roller spin, inertia, springs, loss of contact due to speed, friction or
collision clearance. The [eccentric cam](../eccentric-cam/README.md) shows
the point follower alternative.
