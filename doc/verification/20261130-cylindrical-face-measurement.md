# Cylindrical face radius and diameter inspection

The user reported that Measurement showed only area on a sheet Bend face.
The inspector derived a diameter for exact circular edges, but never consumed
the analytic cylindrical support already persisted with a face reference.

The shared measurement resolver now derives diameter from the radius of the
selected exact cylindrical support. The inspector displays both radius and
diameter for circles/arcs and cylindrical faces. A trimmed cylindrical face
does not need a complete circular boundary. No radius is inferred from display
triangles, and unsupported surfaces do not receive a cylinder diameter.

The selected owner, semantic face key and occurrence remain unchanged. The
result is inspection data, derived again when a saved measurement is opened;
no native format or shared placement contract changes. Existing face-area
integration remains demand driven. Inspection adds no body calculation or
Undo transaction. The new radius label is translated in cs/en/de/fr/ru.

## Verification

The new cylindrical-face assertion failed on the previous implementation with
`Exact cylindrical face diameter missing after reopen`. The focused matrix
also covers an actual 90-degree sheet Bend with a 40 mm width, 3 mm thickness,
Ri = 4 mm and Ro = 7 mm, its analytic areas, repeated inspection, native
save/reopen and saved-reference Undo/Redo. A sparse display triangle verifies
that radius comes from the exact support; planar, conical, toroidal, spherical
and unclassified faces must not be mislabeled as cylinders.

GUI verification uses actual View candidate cycling and confirmation for
both Bend sides, mm/in units, all five languages and unchanged document state.
The existing full Measurement inspector matrix remains a separate check.
The rebuilt Windows GUI passed all five language runs (2.08-2.77 seconds
each) and the existing full inspector matrix (6.14 seconds). Czech captures
were visually inspected: Ri 4 mm / diameter 8 mm and Ro 7 mm / diameter
14 mm, with the corresponding exact areas. The focused native contract passed
in 0.27 seconds, demand-driven face integration in 0.27 seconds, catalog
validation in 18.86 seconds and Drawing picker equivalence in 1.44 seconds.

The Drawing measurement-picker regression initially assumed visible-only
edges while inheriting the changed default `HiddenEdges` style. Its occlusion
fixtures now explicitly select `VisibleEdges`, preserving the existing
occlusion assertions. No Drawing picking implementation was changed.

The first sheet fixture assertion required bitwise equality with integer radii;
it was corrected to use the existing explicit geometric tolerance, while still
requiring exactly two distinct cylindrical supports and the expected radii.
The New Document harness initially omitted its required `build` directory;
that harness setup was corrected before testing the template path fix.

Native Windows checks pass. Packaged execution is a separate release gate.
Linux execution is not claimed.
