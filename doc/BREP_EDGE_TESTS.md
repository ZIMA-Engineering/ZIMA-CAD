# Mandatory edge treatment tests

Run the following command from a configured build directory after building the five test targets.

```sh
ctest -L mandatory -R '^zima_cpp_(brep_edge|occt_planar_edge_(fillet|chamfer)|edge_treatment_command|planar_spline_treatment)_tests$' --no-tests=error --output-on-failure
```

The Windows packager builds the five executables from the release commit and runs each exact test name separately. A missing test or a failure stops assembly of the candidate ZIP. The same CTest labels apply to the shared Windows and Linux code.

## Independent geometry checks

[brep_edge_tests.cpp](../cpp/tests/brep_edge_tests.cpp) builds nine local fixtures corresponding to the [published cases](https://github.com/bmander/brep-bench/tree/de34cc6098679581f1d69359e6539bd7223085d9/cases) discussed in [MitCAD issue 576](https://github.com/mitcad/Mitcad/issues/576). The test requires no network, external data, or other CAD installation. It calls the ZIMA constructions directly without an automatic switch to the OCCT blend algorithm. OCCT still provides topology, Boolean operations, validity checks and integration.

Each case runs in both selection orders. Check one valid solid, nonempty treatment face ancestry per input edge, signed volume and surface area. Both integral quantities must be finite and within a relative tolerance of 10⁻⁶. For prisms of depth h, integrate section area A and boundary length P using V = hA and S = 2A + hP. The reference values come from the following sections in millimetres.

| Case | Reference geometry |
| --- | --- |
| Fillet, L block | Add a 7 × 7 square minus a quarter disk of radius 7 to an L of area 51. Replace two sides by a quarter circle. Depth 10. |
| Fillet consuming a tiny face | A 10 × 10 section loses a unit square minus a unit quarter disk. The 0.0001 corner break lies entirely inside the removed region. Depth 5. |
| Fillet, half round | A 4 × 4 square with a semicircle of radius 2 on top. Depth 10. |
| Fillet, hole waist | Remove the bore with radial profile ρ(z) = 4 − √(1 − (z − 1)²) from a 20 × 20 × 2 plate. |
| Fillet, boss S curve | On a 40 × 40 × 4 plate, ρ(z) = 7 − √(4 − (z − 6)²) from z = 4 to 6 and 3 + √(4 − (z − 6)²) from 6 to 8. |
| Fillet, shallow ridge | Replace the apex of an 8-wide roof with pitch α = 0.5° by a radius 180 arc. Each cutback is 180 tan α. The arc turns through 2α. Depth 6. |
| Chamfer, block ridge | Add a triangle of base 4 and height 2 to a 4 × 4 square. Depth 10. |
| Chamfer, L block | Add a right triangle of legs 7 to a section of area 51. Replace both legs by the hypotenuse. Depth 10. |
| Chamfer, octahedron | Axis intercepts ±10, twelve setbacks √6. The result has eight triangles, twelve strips and six square caps. V = 2752/3 and S = 64√3 + 192√2 + 96. Each source edge owns its strip and both adjacent caps. |

For a surface of revolution use the disk integral π∫ρ² dz and the area integral 2π∫ρ ds along the meridian, then include all exposed planar faces. Both circular fixtures also check the loop orientation of each exported STEP toroidal face and remeasure the imported result. A round trip through one reader alone can hide a complementary region at a periodic seam.

## Non-right corners

[The planar fillet suite](../cpp/tests/occt_planar_edge_fillet_tests.cpp) checks both a triangular prism and its complementary pocket at 60° and 115° with R2. The prism axis must be normal to the two rays. For a planar angle θ the rolling centre lies at R/sin(θ/2) on the bisector and at height R. Existing perpendicular corners retain their box construction.

A separate four-branch case joins an inclined roof to a level roof over a re-entrant wall. For rises 40 and 25 over a run of 50 the test rounds all fourteen non-base edges at R5. It checks the sphere centre against the offset planes and the inner cylinder, all four incident owners, validity and selection-order invariance. This construction covers a specific arrangement of planar supports. General skew trihedra and arbitrary four-way nodes remain outside this check.

## Additional single-path regressions

The same gate now checks three polynomial blends on an inside and an
outside edge. For a 90 degree corner and unit midpoint radius the areas
between the sharp corner and the section are 9/20, 225/448 and 1225/2304
square millimeters for G2, G3 and G4. These follow from integrating X dY
in the Bernstein basis. The checks include normals at both rails, the
midpoint curvature radius and an independent interference test.

The command suite rounds a 100 × 80 × 50 mm extrusion with a 12 mm corner.
It follows 88 mm of line, a quarter-circle and 68 mm of line in one route.
For a section radius r the integrand of removed volume on the straight
runs is (1 − π/4) r². On the turn subtract (5/6 − π/4) r³/12 for the
first moment about the curvature axis. R7 to R1 and the reversed law
must give the corresponding volumes after editing and cold regeneration.
These are additional ZIMA checks outside the benchmark score.

## Windows verification scope

A separate local experiment used the same nine stocks, edge selections and sizes through the document command, followed by save, reopen, regeneration, Undo/Redo and STEP export. The independent mass reader from the pinned benchmark accepted all nine ZIMA exports. The mandatory test above is self-contained and does not run that external reader.

In a broader exploratory sample, 78 of 113 base recipes could be mapped to the command. ZIMA passed 40 of those 78 after the change, up from 37. Automatic passed 51, up from 48. The other 35 recipes were outside this adapter. Separately, a 150-case edge selection matrix retained all prior outcomes for ZIMA, Automatic and OCCT. These observations describe the local harness and its inputs only. They are not a complete benchmark ranking or Linux verification.
