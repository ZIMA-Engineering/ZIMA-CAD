# Mixed edge treatments on a channel and an inclined boss

The native tests generate both solids from coordinates. No customer files are
needed. The application uses the ZIMA tools. The tests use the OCCT edge
treatment builders as independent references.

## Channel with six selected edges

Extrude the open channel section in `verify_mixed_channel` by 60 mm. At
one end the two longitudinal concave edges meet convex edges of the rim.
Each individual edge worked, but the original mixed-sense rejection prevented
38 of the 63 nonempty subsets in the reported example.

For equal-distance orthogonal branches the signed sum of the outgoing
directions gives the normal to the common miter through the vertex. Clip the
tools before applying them to stock. The resulting caps participate in face
ancestry. Verify the four problematic pairs and the full selection in both
orders at 0.5 and 5 mm. Check the joint faces, solid validity, surface area
and volume. The reported example now accepts all 63 subsets at 5 mm.

## Inclined boss with a three-way fillet

Two additive strips on a base meet a subtractive edge inclined to the base
normal. A circular revolution about that edge cannot preserve the base
contact. A perpendicular end on its cutter can also leave a pocket under
the base. Terminate it on the shared plane.

For radius R the rolling center lies in the plane offset by R and on the
cylinder of radius 2R about the convex fillet axis. Project the rational
quadratic radial arc along the axis onto that plane. Connect the two
contacts with rational circular sections in the planes of the normals.
This gives a rational tensor product patch of degrees four and two.
Continue both sides with finite cylindrical strips to the regular tools.

`verify_inclined_boss` uses R = 7 mm, two positive 5 degree tilts, both
negative tilts and a single tilt, in both edge orders. Check contact loci,
radius, both surface derivatives, shared ancestry, area, volume and solid
validity. Use the same nonautomatic joint termination as a saved operation.

On Windows the full native Fillet and Chamfer suites passed. On separate
copies of the reported examples, changing size, Undo/Redo, regeneration,
save and reopen preserved the routes and produced repeatable results.
For the inclined example the remote end of a strip meets the outside edge
of the stock. ZIMA retains its stock termination there. The complete solid
differs from OCCT by about 1.056 cubic millimetres and 0.329 square
millimetres. This comparison therefore does not assert identical topology
or whole-solid equality for that example. The synthetic boss isolates the
junction from the outside wall.
