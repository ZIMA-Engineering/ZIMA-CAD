# Curved frame joints

## End treatment

A straight member meeting a circular member at a non-tangent terminal
corner can now share a weighted mitre. Select Mitre on either row of the
joint. The default keeps the arch continuous. Returning to the through
option restores a standard post cut. On the post row, Trim by section
selects the existing profile cutter, also available at interior T joints.
For a round arch this subtracts a solid revolution of the outer circle
expanded by the weld gap. The axial section in the two planar previews
shows the contact with the arch. The View shows the tube rims.

The mitre uses the near intersections of the straight member's two
offset lines with the corresponding concentric circles of the rolled
arch envelope. The line through those points determines a plane normal
to the frame plane. The two sides can have different normal clearances.
The planar envelope match does not imply matching wall contours around
the entire joint, particularly for tubes of different diameters.

The straight Part uses its ordinary plane limit. The curved Part revolves
a slightly longer blank and cuts each mitred end with a local subtractive
extrusion. Concentric arcs and a radial cap close the cutting sketch
outside the stock. This prevents a second intersection of the plane from
cutting the far end of a long bend. Degenerate intersections and blanks
that cannot accommodate the cut require manual attention.

The draft binds the choice to the two source ends. A resolved mitre
reopens from the saved end slopes and point identities. There is no
change to native file formats or factory assets. If an impossible corner
cannot produce either end plane, the saved slopes alone cannot distinguish
it from a standard through joint.

## Windows Release verification

- The layout test checks 24 combinations of inclination, contact side,
  direction and input order. It checks the intersections for unequal
  widths with 17 degree roll and independent 0.75 and 2.25 mm offsets.
- Native Part tests reload and evaluate round posts against a 500 mm
  radius arch. They compare volumes and sample the result against the
  torus equation with zero and 0.75 mm clearance, including reversed posts.
  Corner checks use 42.4 and 33.7 mm tubes, zero and 1.5 mm gaps and both
  directions. They verify the common plane and the remote radial end.
  Rectangular stock checks cover 0, 17 and 90 degree roll.
- The Windows GUI test used an isolated copy of the six-member roof
  skeleton with CHS 42.4 x 2.5. Both outer mitres and both inner section
  cuts used a 0.75 mm weld gap. It exercised both rows, switching back to
  the through arch, Part evaluation, save and reopen, explicit regeneration
  and Undo/Redo. Unchanged OK produced no new revision or body calculation.
- The frame GUI regression, translation and UI contracts passed. The dialog
  reuses existing translations. Linux was not tested.
