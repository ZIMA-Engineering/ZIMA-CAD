# Assembly FEM material-domain meshing foundation

This verifies the native meshing and mechanical connectivity extension. It is
not acceptance of the complete Assembly FEM command, source selection UI or
native Assembly study persistence; those remain to be integrated.

The existing Gmsh 4.15.2 mesher now has an explicit Assembly entry point. Its
ordered inputs are already placed, calculated material Bodies with exact native
reference bindings. It imports each original solid separately into a private
Gmsh session, fragments volumes and condition regions together, and retains the
input-to-output ownership map. A fragment owned by different original solids is
an overlap error. Neither CAD source geometry nor placements are recalculated.

The conforming intermediate mesh is partitioned into independent degrees of
freedom for each original solid. This includes separate solids within one
authored Boolean Body. Only an explicit Body pair joins nodes on its common
two-dimensional interface. A point or edge contact cannot establish that bond.
All T10 interface midside nodes must agree; there is no nearest-coordinate
matching or relaxation of numerical precision. Every requested bond must find
a common surface. Unrequested coincident interfaces remain independent.

Condition references must belong to their selected Body domains. Placed points
and planar regions search only those native Bodies. Each remapped surface region
retains its selected owning tetrahedron for pressure orientation. Internal
partitions in one original solid have no implicit material-side normal; an
authored planar normal remains supported by the ordinary solver contract.

## Native checks

- `fem_mesh_domains_tests.cpp`: T4/T10 independent and bonded domains,
  interface pressure ownership, point/curve connectivity, exterior orientation
  and volume, deterministic topology, unchanged inputs, multiple solids in one
  Body, invalid assignments and point/edge-only bond rejection.
- `fem_assembly_mesh_tests.cpp`: actual native solids and generated T4/T10 meshes;
  two 2 mm bars with E = 1,000 / 2,000 MPa and zero Poisson ratio under 10 MPa
  axial traction. Nodal displacement matches the piecewise analytic solution
  within 2e-7 mm, stress within 2e-4 MPa and reaction within 1e-5 N. Both selected
  pressure sides at the interface match their independent analytic solution.
  Tests also cover partial face bonds, embedded interface points, incorrect
  Body targets, overlap rejection, corner-only contact and disconnected solids
  in one compound Body. Removing the bond reports unrestrained rigid motion.
  Source archives and CAD calculation counts remain unchanged.
- The unchanged released shaft, pressure and thermal fixtures pass against the
  recompiled current mesher and solver. This includes projected curved regions,
  cylindrical seams, consistent pressure loads and 432 thermal/mechanical
  superposition configurations.
- All five merged localization catalogs pass key, value and placeholder checks:
  6,140 keys and coverage of 5,664 production translation calls. Both new errors
  have real translations in cs/en/de/fr/ru. No new dialog is exposed yet.

Focused MSVC Release builds use the accepted 1202 SDK/static dependencies and
new objects in `build/fem-assembly-1212`. Relevant logs are
`domain-check.log`, `assembly-mesh-check.log`, `mesh-integration-regression.log`
and `localization.json`. These checks do not replace the required full current
application build, GUI checks or Linux execution. Release 1202 is unchanged.

Occurrence resolution, source Part material lookup, nested/repeated occurrence
selection, Assembly study persistence/conversion, Undo/Redo and the actual
Assembly GUI lifecycle remain required for the final feature and its release.
