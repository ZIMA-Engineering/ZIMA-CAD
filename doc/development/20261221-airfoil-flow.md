# Planar airfoil study

The CFD workspace is next to FEM in a standalone Part or Assembly. **Create 2D study** opens a temporary analysis. It accepts the built-in NACA 0012 example, an available document Sketch or a straight section through a calculated material Body in a Part. Select a Sketch in the Tree to preselect it. **Save equation** writes the example for the Sketch equation editor. **Export loads** writes a CSV for the current case. Closing the study leaves the model and its history unchanged. There is no new persisted study format.

## Source and calculation

Use one closed contour without holes. Place the nose on the left and the sharp trailing edge on the right, with the chord along local +X. Each side must be single valued in X. The adapter uses the native extrusion boundaries for Sketches and an OCCT plane intersection on the calculated shape for sections. It follows shared vertices, evaluates the curves in the section frame and brackets the intersections at cosine-spaced chord stations. The screen mesh and camera never define the profile. A folded, blunt or multi-element profile is outside this model. Sampling the parameter intervals to bracket intersections does not certify arbitrary spline topology.

The example uses a 1,000 mm chord and the [closed trailing edge variant of the four-digit NACA polynomial](https://moodle2.units.it/pluginfile.php/304597/mod_resource/content/1/Esercitazione_xfoil_minDRAG.pdf#page=3). Setting x/c = t² produces both halves with t from −1 to 1.

The steady, incompressible potential-flow solver uses a [linear vortex panel method](https://www.engapplets.vt.edu/fluids/vpm/vpminfo.html). The unknowns are the nodal sheet strengths. Midpoint no-penetration equations and the trailing-edge Kutta condition close the system. Two unit free streams share a factorization so angle changes can reuse the geometry. Speed changes scale the dimensional velocities and pressures. The panel count is 96 per side. The UI limits incidence to ±15° and rejects cases with a computed surface speed above 100 m/s. These limits do not establish physical validity. Separation, stall, skin friction, reliable drag and finite-wing effects are outside the calculation. Playback illustrates steady streamlines.

## Surface loads

Gauge pressure is Δp = ½ρU²(1 − (Vt/U)²), with ρ = 1.225 kg/m³. The CSV runs counterclockwise from the upper trailing edge to the nose and back along the lower surface. Coordinates are in millimetres relative to the leading edge. Positive pressure acts inward and negative pressure represents suction. For a panel increment (dx, dy) **in metres**, its force per metre of span is Δp(−dy, dx). Mz per metre is x·Fy − y·Fx at the panel midpoint in metres, positive counterclockwise. Pressure is exported in Pa and MPa.

## Transfer to an existing solid FEM mesh

In a standalone Part in millimetres, activate a linear static FEM Body, set up
its material and supports, and generate the volume mesh. Select **CFD → FEM**
on the FEM sidebar. The study preselects the Body's section when available.
The same target is available from the CFD workspace via **CFD → FEM** and
**Use existing FEM mesh**. Select the matching Sketch or straight section,
set the incidence and speed and confirm with **OK**. The regular statics
solver receives the extra nodal force vector on that mesh. It retains the
existing supports, material and other loads. The FEM sidebar shows **+ CFD**.
Hover over the command to inspect speed and incidence. **Remove CFD pressure**
clears this load and its result while keeping the mesh.

The pressure is a snapshot tied to one in-memory mesh. Repeating the transfer
replaces that snapshot. Cancel leaves it intact. Replacing the mesh or reopening
the Part requires another transfer. A document, source or mesh change during
entry prevents committing the pending load. There are no new document fields.

This path supports straight solid wings with a constant section and planar
ends perpendicular to the span. It repeats a two-dimensional pressure profile
along the actual span. No tip pressure, spanwise flow, taper, twist, internal
cavities, assembly transfer or thermal coupling is represented. The built-in
example cannot load an unrelated mesh.

### Transfer calculation

- Resolve the source frame and recover the original leading edge before
  converting forces into Part axes. Identify exterior faces from T4 or T10
  volume connectivity. Exclude both end caps. Match lateral nodes to the
  sampled pressure contour with an allowance of 0.015% of chord for panel
  approximation and check orientation and full coverage of each strip.
- Develop each face using its corners in contour distance and span. Split
  at CFD panel boundaries, retaining the parent barycentric coordinates.
  Integrate signed strip forces using the three-point triangle rule and
  linear or quadratic face shape functions. For T10 this is a linear
  development of the face with quadratic nodal force interpolation.
- Differences between the pressure contour and the actual FE interpolation
  generate a small moment residual. Apply an equal-and-opposite system of
  in-plane forces on that face to recover the pressure moment. Check the
  total force and all three moments about the section leading edge before
  publishing anything. The tolerance is 1e-8 times the sum of panel force
  magnitudes (at least 1 N), scaled for moments by chord plus span (at least
  1 m). Coarse meshes still require a structural convergence study.

## Transfer to a temporary cantilever

Select **CFD → FEM**, set the distance from the fixed root to the free tip, check E and ν and choose **Solve FEM**. The temporary, homogeneous, solid cantilever has a constant section. Local (0, 0, 0) is the leading edge at the root, +X points to the trailing edge, +Y points up in the section and +Z runs along the span. The distance is an independent input in mm, even for a section taken from a CAD solid. The model repeats the same pressure profile along the span. It excludes tip flow, structural feedback into CFD, shell cavities, ribs, spars, weight and other independent loads.

A Part Sketch or section initially uses the Part's isotropic elastic constants when both are available in range. The example, Assembly layouts and Parts without usable constants display editable example values of 70,000 MPa and 0.33. Manual changes apply to this calculation alone. Changing profile resets the material choice. A profile, speed, angle, material, span or mesh change invalidates displacement, stress and export together. Changing the field display or switching back to the CFD plot retains a valid solution. The worker supports cancellation. Closing the window discards the calculation. The transfer does not alter a CAD Body, edit an existing FEM study or persist a new condition type.

The grid follows the *calculation panels*. Each span station shares single nose and trailing vertices. Columns start at the mean line and have up to half the selected layer count on each side, scaled by the local thickness. Adjacent columns are triangulated symmetrically. Splitting each extruded triangular prism into three T4 elements with consistent side diagonals produces the volume mesh. The two mesh values indicate the span divisions and maximum number of layers through the thickness. The panel count is independent of these settings.

Each strip uses an ordinary FEM surface pressure condition on its exterior triangles. Pressure magnitude in MPa is |Δp| × 10⁻⁶ and the reversal flag represents suction. The solver obtains the material side from the adjacent tetrahedron. Neither end cap receives pressure. All root displacements are fixed. For span b in metres, Fx and Fy are the integrated section forces multiplied by b. The moment about the root leading edge is (−b Fy / 2, b Fx / 2, b ΣMz). The calculation checks all three force and moment components against the root reactions before displaying results. The absolute force tolerance is 10⁻⁶ times the sum of strip force magnitudes. The moment tolerance uses the same scale multiplied by the larger of span and chord in metres.

The graph shows signed Y displacement in µm at the leading and trailing edges versus z in mm. Maximum displacement is the magnitude over all nodes. The stress is unsmoothed element von Mises stress. Compare mesh levels before interpreting results. Slender linear tetrahedra can overestimate stiffness and local peaks at a sharp edge or clamp are mesh dependent. **Export VTU** writes the undeformed grid in mm with displacement in mm, equivalent nodal loads and reactions in N, and element stress in MPa. For each panel strip, the exported consistent nodal load gives each triangle vertex one third of that triangle's force. In ParaView, use Warp By Vector with displacement_mm and inspect the scale factor.

## Windows verification

- `zima_airfoil_tests` checks the native equation, profile orientation, velocity scaling, reflection, invalid inputs, pressure integration and equivalent nodal loads. At 20 m/s and a 1 m chord, lift at −5°, 0° and +5° was −146.996, approximately 0 and +146.996 N/m. At +5° the section axes gave Fx = −12.2564 N/m, Fy = 146.485 N/m and Mz = 38.4018 N·m/m. The zero-angle chordwise residual of 0.270 N/m illustrates discretization error.
- At +5°, 48, 96 and 192 panels per side gave NACA 0012 lift coefficients of 0.596881, 0.599983 and 0.601507. An independent symmetric Joukowski contour gave 0.591458, 0.594474 and 0.595948 against the analytic value 0.597399. This checks convergence within the inviscid model. No experimental validation is implied.
- `zima_airfoil_ui_contract` recreates the native Sketch, extrudes and reopens the Part, compares section and Sketch pressure at quarter chord, opens an Assembly layout with valid and invalid profiles, checks CSV values, playback and return to Modeling. It covers light and dark themes and cs, en, de, fr, it, pl and ru. Use `ZIMA_AIRFOIL_CAPTURE` for local output. The section pressure differed from the Sketch by about 0.0000014 Pa in this fixture.

### Wing FEM verification

- The Windows Release build ran the native test zima_airfoil_fem_tests. It checks signed tetrahedron volumes against the integrated section, force and moment equilibrium, the fixed root, symmetry, pressure reversal, speed and stiffness scaling, camber, invalid inputs and mesh refinement. For the 1 m chord at +5°, 20 m/s and 500 mm span with E = 70 GPa and ν = 0.33, the maximum displacement was 0.230 µm on the 16 × 4 grid and 0.264 µm on the 24 × 6 grid. This difference is significant. The check establishes conservative transfer, not mesh convergence.
- The GUI fixture uses E = 72.5 GPa and ν = 0.32 from the reopened Part. It checks cancellation, display-only switching, all seven input invalidations and the two themes in seven languages. A Czech 16 × 4 solve including the graph and UI event flush took 2.32 s in this run. The test also opens a second native Part with the same vertical thickness distribution and parabolic mean line y/c = 0.08(x/c)(1 − x/c), giving 2% camber. At 0° it produced 34.099 N lift over 500 mm against approximately zero for the symmetric profile. This example does not model a NACA 2412.
- An independent meshio / NumPy check read both VTU outputs (6,103 nodes, 25,152 T4 elements, 6,144 loaded skin triangles). All volumes were positive. The relative nodal equilibrium residual from the displacement gradients and isotropic stress was below 1.1 × 10⁻⁸. The maximum absolute difference in von Mises stress was below 10⁻¹⁰ MPa. At +5° the symmetric example gave 73.498 N lift and 19.201 N·m about the root leading edge along Z. These are engineering software regression checks. They do not validate aerodynamic or structural accuracy for a real wing.

### Existing mesh verification on Windows

- A rotated, translated diamond wing with an off-centre cut exercised
  nonmatching panels, pressure scaling, T4 and T10 shape functions, three
  incidences (−5°, 0°, +5°), an additional 17 N point force and fixed-root
  reactions. The largest force and moment residuals were below 4e-8 N and
  1.1e-8 N·m. The tests reject a displaced profile node, a missing tetrahedron,
  an out-of-span cut and invalid nodal loads.
- The GUI test reopens the NACA 0012 Part, activates its FEM Body in the
  Tree and generates the mesh before opening CFD. The 500 mm span at
  20 m/s and +5° produced (−6.12822, 73.2425, 0) N and 19.2009 N·m
  about the span axis at the leading edge for both T4 (624 nodes) and
  T10 (3,672 nodes), each with 1,848 tetrahedra. In one Windows Release
  run the transfer, solve and display took 84 ms and 526 ms respectively.
  The fixture also tests section and Sketch entry, refusal of the unlinked
  example, replacement, repeated transfer, Cancel, removal and seven catalogs.
  Matching resultants do not establish displacement or stress convergence.

## Finite-wing calculation in the flow library

The first spanwise calculation is available in
`zima/flow/finite_wing.hpp`. It is independent of the uniform 2D pressure
transfer above. The dialog does not yet expose it. It models a symmetric
unswept, untwisted rectangular or elliptic planform, using a single section
and the full tip-to-tip span. This is a linear lifting-line approximation
for attached flow on wings of moderate to high aspect ratio. It does not
resolve a 3D fluid volume, profile drag, stall, propellers or the distribution
of pressure on a 3D skin.

The two circulation responses at ±1° recover the coefficients of the sine
and cosine terms of the section lift law. The slope at zero lift and the
zero-lift angle drive an odd-harmonic collocation system. The solver returns
the wing lift coefficient, induced drag coefficient, local lift in N/m and
induced angle in radians. The induced angle at a tip is the analytical
limit for the retained series. Reference conventions follow the
[İzmir University of Economics AE 301 lecture notes, pages 493–496](https://ae.ieu.edu.tr/documents/ae_301.pdf#page=493).

The Windows tests check the elliptic solution, integrated lift and induced
drag against direct quadrature, symmetry, angle reversal, quadratic speed
scaling and convergence of the rectangular solution from 24 to 48 modes.
With a 1 m chord, 8 m span, NACA 0012 section, incidence of +5°, density of
1.225 kg/m³ and speed of 20 m/s the rectangular example gives 892.60 N
lift and 17.15 N induced drag. Local lift decreases from 126.27 N/m at the
centre to 49.40 N/m at 3.9 m and zero at the tip. These are numerical
regression examples for the stated model, without experimental validation.
